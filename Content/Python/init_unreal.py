"""Poll project-local MCP requests on the editor game thread."""
import json
from pathlib import Path
import time
import unreal
from ashen_reload import ModuleSet


def execute(name, query):
    level = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    playing = level.is_in_play_in_editor()
    import ashen_commands
    if name in ashen_commands.COMMANDS:
        if playing and name not in ("pie_snapshot", "pie_lobby", "pie_round", "pie_login", "pie_round_fixture", "pie_action", "dirty_packages", "pie_respawn", "pie_asc_activate", "pie_asc_health", "pie_asc_stamina", "pie_asc_energy", "pie_asc_damage", "pie_asc_temp_state", "pie_hud", "pie_frame_stats", "pie_net_emulation", "pie_screenshot", "pie_record", "pie_test_capture"):
            raise RuntimeError("End PIE before editing")
        import ashen_editor
        return ashen_editor.execute(name, query)
    if name.startswith("bp_"):
        if playing:
            raise RuntimeError("End PIE before working with Blueprints")
        import ashen_blueprints
        return ashen_blueprints.execute(name, query)
    if name == "status":
        # GetEditorWorld rejects calls while playing. Verify the map again after stop.
        world = None if playing else unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        return {"map": world.get_path_name() if world else None, "playing": playing,
                "selected": [] if playing else [a.get_path_name() for a in actors.get_selected_level_actors()][:100]}
    if name == "play" and not playing:
        level.editor_request_begin_play()
        return "PIE start requested"
    if name == "stop" and playing:
        level.editor_request_end_play()
        return "PIE stop requested"
    if name == "players":
        worlds = {}
        for world in unreal.EditorLevelLibrary.get_pie_worlds(True):
            characters = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Character)
            worlds[world.get_path_name()] = [
                {"pawn": pawn.get_name(), "role": str(pawn.get_local_role()),
                 "local": pawn.is_locally_controlled(), "location": str(pawn.get_actor_location())}
                for pawn in characters[:100]]
        return worlds
    if name == "actors":
        results = []
        for actor in actors.get_all_level_actors():
            label = actor.get_actor_label()
            kind = actor.get_class().get_name()
            if query.casefold() in (label + " " + kind).casefold():
                results.append({"label": label, "class": kind, "path": actor.get_path_name()})
            if len(results) == 100:
                break
        return results
    if name == "select_actor" and not playing and query:
        for actor in actors.get_all_level_actors():
            if actor.get_path_name() == query:
                actors.set_selected_level_actors([actor])
                return actor.get_path_name()
        raise ValueError("Actor not loaded")
    raise ValueError("Unsupported operation or incompatible PIE state")


def start_bridge():
    modules = ModuleSet(lambda message: unreal.log("[AshenMCP] " + message), editor=True)
    queue = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())) / "AshenMCP" / "v1_1"
    queue.mkdir(parents=True, exist_ok=True)
    next_poll = 0.0

    def poll(delta):
        nonlocal next_poll
        if time.monotonic() < next_poll:
            return
        next_poll = time.monotonic() + 0.25
        try:
            request = next(queue.glob("*.req"), None)
            if request is None:
                return
            command = json.loads(request.read_bytes())
            request.unlink()
            if time.time() >= command["expires"]:
                return
            try:
                level = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
                if modules.active is None or not level.is_in_play_in_editor():
                    modules.refresh()
                result = {"data": execute(command["name"], command["query"])}
                if command["name"] == "status":
                    result["data"]["reload_error"] = modules.error
            except Exception as exc:
                result = {"error": str(exc)}
            temp = request.with_suffix(".writing")
            temp.write_text(json.dumps(result), encoding="utf-8")
            temp.replace(request.with_suffix(".out"))
        except FileNotFoundError:
            pass
        except Exception as exc:
            unreal.log_warning("[AshenMCP] " + str(exc))

    previous = getattr(unreal, "_ashen_poll_handle", None)
    if previous is not None:
        unreal.unregister_slate_post_tick_callback(previous)
    unreal._ashen_poll_handle = unreal.register_slate_post_tick_callback(poll)
    unreal.log("[AshenMCP] Editor queue ready")


if "-run=" not in unreal.SystemLibrary.get_command_line().lower():
    start_bridge()
