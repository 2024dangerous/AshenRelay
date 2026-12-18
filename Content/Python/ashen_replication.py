"""Exercise the fixed K2 test fixture inside a two-client, in-process PIE session."""
import time

import unreal

from ashen_blueprints import load_bp


FIXTURE = "/Game/AshenMCP_Test/BP_K2RelayProbe"


def current_map():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    return world.get_path_name() if world else None


def find_pair():
    worlds = unreal.EditorLevelLibrary.get_pie_worlds(True)
    if len(worlds) != 3:
        return None
    server = None
    clients = {}
    pawns = {}
    expected = None
    for world in worlds:
        characters = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Character)
        players = {p.player_state.player_id:p for p in characters if p.player_state}
        if len(players) != 2 or (expected is not None and players.keys() != expected):
            return None
        expected = players.keys()
        if all(p.get_local_role() == unreal.NetRole.ROLE_AUTHORITY and not p.is_locally_controlled()
               for p in players.values()):
            server, pawns = world, players
            continue
        local = [pid for pid, pawn in players.items() if pawn.is_locally_controlled()
                 and pawn.get_local_role() == unreal.NetRole.ROLE_AUTONOMOUS_PROXY]
        if len(local) != 1:
            return None
        clients[local[0]] = world
    if not server or clients.keys() != pawns.keys():
        return None
    owner_id, other_id = sorted(pawns)
    return (server, clients[owner_id], clients[other_id]), pawns[owner_id]


def spawn_probe(server, pawn, fixture):
    # These two UE helpers are internal Blueprint functions without Python wrappers.
    statics = unreal.get_default_object(unreal.GameplayStatics)
    transform = unreal.Transform()
    transform.translation = pawn.get_actor_location()
    scale = unreal.SpawnActorScaleMethod.MULTIPLY_WITH_ROOT
    args = (server, fixture, transform, unreal.SpawnActorCollisionHandlingMethod.ALWAYS_SPAWN,
            pawn.get_controller(), scale)
    actor = statics.call_method("BeginDeferredActorSpawnFromClass", args)
    if not actor:
        raise RuntimeError("Server could not spawn the replication fixture")
    statics.call_method("FinishSpawningActor", (actor, transform, scale))


def sample(result, fixture):
    pair = find_pair()
    if not pair:
        return
    worlds, pawn = pair
    instances = [unreal.GameplayStatics.get_all_actors_of_class(world, fixture) for world in worlds]
    if result["stage"] == "waiting_for_players":
        if any(instances):
            raise RuntimeError("Test requires a map without existing BP_K2RelayProbe actors")
        if not pawn.get_controller():
            return
        spawn_probe(worlds[0], pawn, fixture)
        result.update(stage="waiting_for_owner", owner_id=pawn.player_state.player_id,
                      worlds=[world.get_path_name() for world in worlds])
        return
    if result["worlds"] != [world.get_path_name() for world in worlds]:
        raise RuntimeError("PIE worlds or client ownership changed during the test")
    if any(len(group) != 1 for group in instances):
        return
    server, owner, observer = (group[0] for group in instances)
    if not owner.get_owner() or not owner.get_owner().is_local_controller():
        return
    values = [a.get_editor_property("Health") for a in (server, owner, observer)]
    expected = 100 - result["hits"] * 10
    result.update(stage="waiting_for_health", last_seen=values)
    if values != [expected] * 3:
        return
    result["samples"].append(values)
    if expected == 0:
        result.update(stage="passed", passed=True)
        return
    # Python's editor execution guard forces local RPC calls. Let the PIE world
    # invoke the Blueprint entry on its own next tick to use normal networking.
    unreal.SystemLibrary.set_timer_for_next_tick(owner, "SimulateHitInput")
    result["hits"] += 1


def execute(action):
    level = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    previous = getattr(unreal, "_ashen_replication_result", None)
    if action == "result":
        if not previous:
            raise ValueError("Start the replication test first")
        return {**previous, "restored_map":current_map() == previous["map"]}
    if level.is_in_play_in_editor() or (previous and previous["running"]):
        raise RuntimeError("An active session already exists")
    fixture = load_bp(FIXTURE).generated_class()
    defaults = unreal.get_default_object(fixture)
    if not defaults.get_editor_property("replicates") or defaults.get_editor_property("Health") != 100:
        raise ValueError("Expected a replicated BP_K2RelayProbe with Health 100")
    result = {"running":True, "passed":False, "stage":"starting", "map":current_map(),
              "columns":["server", "owner", "observer"], "samples":[], "hits":0}
    if not result["map"]:
        raise RuntimeError("No editor map loaded")
    deadline = time.monotonic() + 35

    def tick(delta):
        try:
            if time.monotonic() >= deadline:
                raise TimeoutError("Timed out at " + result["stage"])
            if not level.is_in_play_in_editor():
                if result["stage"] == "starting":
                    return
                raise RuntimeError("PIE ended before the test finished")
            if result["stage"] == "starting":
                result["stage"] = "waiting_for_players"
            sample(result, fixture)
            if not result["passed"]:
                return
        except Exception as exc:
            result.update(stage="failed", error=str(exc))
        result["running"] = False
        unreal.unregister_slate_post_tick_callback(token)
        if level.is_in_play_in_editor():
            level.editor_request_end_play()

    token = unreal.register_slate_post_tick_callback(tick)
    try:
        level.editor_request_begin_play()
    except Exception:
        unreal.unregister_slate_post_tick_callback(token)
        raise
    unreal._ashen_replication_result = result
    return result
