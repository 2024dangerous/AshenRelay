"""UE 5.8 graph, asset, scene and network operations."""
import unreal
import math
import re
import time
import uuid
from pathlib import Path
from collections import Counter
from ashen_blueprints import LIB, ASSETS, load_bp, project_asset
import ashen_commands
import ashen_blueprints
import ashen_graphs
import ashen_replication
import ashen_special_graphs
import ashen_widgets
import ashen_inputs
import ashen_data
import ashen_effects
import ashen_gameplay

def xyz(v):
    return [v.x, v.y, v.z]


def ability_system_component(actor):
    """Use the engine's standard IAbilitySystemInterface accessor (no component-search fallback needed here)."""
    if actor is None:
        return None
    library = getattr(unreal, "AbilitySystemLibrary", None)
    if library is None:
        return None
    try:
        return library.get_ability_system_component(actor)
    except Exception:
        return None


def optional_call(obj, method):
    if obj is None or not hasattr(obj, method):
        return None
    try:
        return getattr(obj, method)()
    except Exception:
        return None


def read_bool(obj, name):
    """Read a Blueprint bool that Python may expose as a property (e.g. is_dead from bIsDead) or a function."""
    value = getattr(obj, name, None)
    if callable(value):
        try:
            return bool(value())
        except Exception:
            return None
    return None if value is None else bool(value)


def snapshot():
    result = {}
    for world in unreal.EditorLevelLibrary.get_pie_worlds(True):
        rows = []
        for pawn in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Character)[:100]:
            state = pawn.player_state
            slot = None
            if state is not None and hasattr(state, "get_player_slot"):
                try:
                    slot = state.get_player_slot()
                except Exception:
                    slot = None
            asc_from_pawn = ability_system_component(pawn)
            asc_from_state = ability_system_component(state)
            asc_owner = optional_call(state, "get_ability_system_owner_actor")
            asc_avatar = optional_call(state, "get_ability_system_avatar_actor")
            player_owner = optional_call(state, "get_owner")
            rows.append({"pawn": pawn.get_name(), "pawn_path": pawn.get_path_name(),
                         "local": pawn.is_locally_controlled(),
                         "player_id": state.player_id if state else None,
                         "player_slot": slot,
                         "player_state": state.get_class().get_name() if state else None,
                         "player_state_path": state.get_path_name() if state else None,
                         "pawn_class": pawn.get_class().get_name(),
                         "asc_pawn": asc_from_pawn.get_path_name() if asc_from_pawn else None,
                         "asc_state": asc_from_state.get_path_name() if asc_from_state else None,
                         "asc_owner": asc_owner.get_path_name() if asc_owner else None,
                         "asc_avatar": asc_avatar.get_path_name() if asc_avatar else None,
                         "ps_owner": player_owner.get_path_name() if player_owner else None,
                         "has_connection": bool(optional_call(state, "has_owning_connection")),
                         "ability_count": optional_call(state, "get_granted_ability_count"),
                         "startup_grant_count": optional_call(state, "get_startup_grant_count"),
                         "callback_bind_count": optional_call(state, "get_ability_callback_bind_count"),
                         "activation_callback_count": optional_call(state, "get_ability_activated_callback_count"),
                         "health": optional_call(state, "get_health_value"),
                         "max_health": optional_call(state, "get_max_health_value"),
                         "stamina": optional_call(state, "get_stamina_value"),
                         "max_stamina": optional_call(state, "get_max_stamina_value"),
                         "ember_energy": optional_call(state, "get_ember_energy_value"),
                         "max_ember_energy": optional_call(state, "get_max_ember_energy_value"),
                         "dead": read_bool(state, "is_dead"),
                         "dead_tag": optional_call(state, "has_dead_tag"),
                         "temp_tags": optional_call(state, "get_temporary_state_tag_count"),
                         "cooldown_remaining": optional_call(state, "get_strike_cooldown_remaining"),
                         "active_effects": optional_call(state, "get_active_effect_count"),
                         "role": str(pawn.get_local_role()), "position": xyz(pawn.get_actor_location()),
                         "velocity": xyz(pawn.get_velocity())})
        result[world.get_path_name()] = rows
    return result


def resolve_class_path(value):
    """Resolve a project Blueprint path or native /Script/Module.Class path to a UClass."""
    if value.startswith("/Script/"):
        cls = unreal.load_class(None, value)
    else:
        cls = unreal.EditorAssetLibrary.load_blueprint_class(value)
    if cls is None:
        raise ValueError("Unknown class: " + value)
    return cls


def current_world_settings():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if world is None:
        raise RuntimeError("No editor world is open")
    getter = getattr(world, "get_world_settings", None)
    settings = getter() if getter else None
    if settings is None:
        raise RuntimeError("Could not read the current world settings")
    return world, settings


def read_world_settings():
    world, settings = current_world_settings()
    override = settings.get_editor_property("default_game_mode")
    return {"map": world.get_path_name(), "game_mode_override": override.get_path_name() if override else None}


def write_world_game_mode(args):
    world, settings = current_world_settings()
    before = settings.get_editor_property("default_game_mode")
    game_mode = resolve_class_path(args["game_mode"])
    with unreal.ScopedEditorTransaction("AshenMCP set_world_game_mode"):
        settings.modify()
        world.modify()
        settings.set_editor_property("default_game_mode", game_mode)
    after = settings.get_editor_property("default_game_mode")
    return {"map": world.get_path_name(), "before": before.get_path_name() if before else None,
            "after": after.get_path_name() if after else None}


def write_blueprint_class_default(args):
    bp = load_bp(args["path"])
    defaults = unreal.get_default_object(bp.generated_class())
    key = args["property"]
    before = defaults.get_editor_property(key)
    if not isinstance(before, unreal.Class):
        raise ValueError("Not a class reference property: " + key)
    game_class = resolve_class_path(args["value"])
    with unreal.ScopedEditorTransaction("AshenMCP bp_class_set"):
        bp.modify()
        defaults.modify()
        defaults.set_editor_property(key, game_class)
    after = defaults.get_editor_property(key)
    return {"path": args["path"], "property": key,
            "before": before.get_path_name() if before else None,
            "after": after.get_path_name() if after else None}


def respawn_pie_players(source):
    triggered = []
    for world in unreal.EditorLevelLibrary.get_pie_worlds(True):
        is_server = unreal.GameplayStatics.get_game_mode(world) is not None
        if (source == "server") != is_server:
            continue
        for controller in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.PlayerController):
            # Exec functions are not exposed to Python directly; route through the console command path.
            unreal.SystemLibrary.execute_console_command(world, "AshenRespawn", controller)
            triggered.append({"world": world.get_path_name(), "controller": controller.get_path_name()})
    if not triggered:
        raise RuntimeError("No PIE controllers found for " + source)
    return triggered


def server_pie_player_states():
    """Yield (world, PlayerState) for AshenRelay players on the PIE server world."""
    for world in unreal.EditorLevelLibrary.get_pie_worlds(True):
        if unreal.GameplayStatics.get_game_mode(world) is None:
            continue
        for state in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.PlayerState):
            if hasattr(state, "get_strike_cooldown_remaining"):
                yield world, state


def state_summary(state):
    return {"player_id": state.player_id,
            "dead": bool(read_bool(state, "is_dead")),
            "dead_tag": bool(state.has_dead_tag()),
            "temp_tags": state.get_temporary_state_tag_count(),
            "cooldown_remaining": state.get_strike_cooldown_remaining(),
            "active_effects": state.get_active_effect_count(),
            "health": state.get_health_value(),
            "max_health": state.get_max_health_value(),
            "stamina": state.get_stamina_value(),
            "max_stamina": state.get_max_stamina_value(),
            "ember_energy": optional_call(state, "get_ember_energy_value"),
            "max_ember_energy": optional_call(state, "get_max_ember_energy_value")}


def server_state_entries():
    entries = list(server_pie_player_states())
    if not entries:
        raise RuntimeError("No AshenRelay PlayerState found on the PIE server")
    return entries


def find_pawn_for_state(world, state):
    for pawn in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Character):
        owner_state = pawn.player_state
        if owner_state is not None and owner_state.get_path_name() == state.get_path_name():
            return pawn
    return None


def activate_strike_abilities():
    """D03 probe: activate the strike ability once per server PlayerState against the other player's pawn."""
    entries = server_state_entries()
    if len(entries) != 2:
        raise RuntimeError("Strike probe requires two server players")
    results = []
    for index, (world, state) in enumerate(entries):
        other_world, other_state = entries[(index + 1) % len(entries)]
        target = find_pawn_for_state(world, other_state)
        before = state.get_ability_activated_callback_count()
        activated = state.activate_strike_for_test(target)
        row = {"world": world.get_path_name(),
               "target": target.get_path_name() if target else None,
               "activated": bool(activated), "before": before,
               "after": state.get_ability_activated_callback_count()}
        row.update(state_summary(state))
        results.append(row)
    return results


def set_probe_health(health):
    """D01-02 probe: set Health on each server PlayerState to verify attribute replication + RepNotify."""
    results = []
    for world, state in server_state_entries():
        before = state.get_health_value()
        changed = state.set_health_for_test(health)
        row = {"world": world.get_path_name(), "ok": bool(changed), "before": before}
        row.update(state_summary(state))
        results.append(row)
    return results


def set_probe_stamina(stamina, slot=None):
    """D03 probe: set Stamina on each server PlayerState (or only the given seat) to verify cost checks and replication."""
    results = []
    for world, state in server_state_entries():
        if slot is not None and state.get_player_slot() != slot:
            continue
        before = state.get_stamina_value()
        changed = state.set_stamina_for_test(stamina)
        row = {"world": world.get_path_name(), "slot": state.get_player_slot(), "ok": bool(changed), "before": before}
        row.update(state_summary(state))
        results.append(row)
    if not results:
        raise RuntimeError(f"No server PlayerState for stamina probe slot={slot}")
    return results


def set_probe_energy(energy, slot=None):
    """D12-09 probe: set Ember Energy on each server PlayerState (or only the given seat) to test thresholds and replication."""
    results = []
    for world, state in server_state_entries():
        if slot is not None and state.get_player_slot() != slot:
            continue
        before = optional_call(state, "get_ember_energy_value")
        changed = state.set_ember_energy_for_test(energy)
        row = {"world": world.get_path_name(), "slot": state.get_player_slot(), "ok": bool(changed), "before": before}
        row.update(state_summary(state))
        results.append(row)
    if not results:
        raise RuntimeError(f"No server PlayerState for energy probe slot={slot}")
    return results


def apply_probe_damage(amount):
    """D03 probe: apply damage to each server PlayerState through the GameplayEffect pipeline."""
    results = []
    for world, state in server_state_entries():
        applied = state.apply_damage_to_self_for_test(amount)
        row = {"world": world.get_path_name(), "applied": bool(applied)}
        row.update(state_summary(state))
        results.append(row)
    return results


def apply_probe_temp_state():
    """D03 probe: apply Downed/Stunned/Combo tags and a temporary MaxStamina buff on each server PlayerState."""
    results = []
    for world, state in server_state_entries():
        applied = state.apply_temporary_state_for_test()
        row = {"world": world.get_path_name(), "applied": bool(applied)}
        row.update(state_summary(state))
        results.append(row)
    return results


def actor_action(name, args):
    subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actors = list(subsystem.get_all_level_actors())
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    for path, guid in list(PREVIEW_IDS.items()):
        preview = unreal.find_object(None, path)
        if not preview or preview.get_world() != world or str(preview.get_editor_property("actor_guid")) != guid:
            PREVIEW_IDS.pop(path)
        elif preview not in actors:
            actors.append(preview)
    if "label" in args and any(a.get_actor_label() == args["label"] and a.get_path_name() != args.get("actor") for a in actors):
        raise ValueError("Label already used")
    if "x" in args:
        vector = unreal.Vector(args["x"], args["y"], args["z"])
    if name == "actor_spawn":
        cls = load_bp(args["path"]).generated_class()
        if not isinstance(unreal.get_default_object(cls), unreal.Actor):
            raise ValueError("Requires an Actor subclass")
        actor = subsystem.spawn_actor_from_class(cls, vector, transient=args.get("preview", False))
        if not actor:
            raise RuntimeError("Spawn failed")
        actor.set_actor_label(args["label"])
        if args.get("preview"):
            PREVIEW_IDS[actor.get_path_name()] = str(actor.get_editor_property("actor_guid"))
    else:
        actor = next((a for a in actors if a.get_path_name() == args["actor"]), None)
        if not actor:
            raise ValueError("Actor not loaded")
        if name == "actor_end_preview":
            if actor.get_path_name() not in PREVIEW_IDS:
                raise ValueError("Only MCP-created transient previews can be removed")
            if not subsystem.destroy_actor(actor):
                raise RuntimeError("Could not remove preview")
            PREVIEW_IDS.pop(args["actor"])
            return "Preview removed"
        if name != "actor_info":
            actor.modify()
        if name == "actor_move":
            actor.set_actor_location(vector, False, True)
        elif name == "actor_rotate":
            actor.set_actor_rotation(unreal.Rotator(roll=args["roll"], pitch=args["pitch"], yaw=args["yaw"]), True)
        elif name == "actor_scale":
            actor.set_actor_scale3d(vector)
        elif name == "actor_label":
            actor.set_actor_label(args["label"])
    rotation = actor.get_actor_rotation()
    return {"path":actor.get_path_name(), "label":actor.get_actor_label(),
            "location":xyz(actor.get_actor_location()), "scale":xyz(actor.get_actor_scale3d()),
            "rotation":[rotation.pitch, rotation.yaw, rotation.roll],
            "components":[c.get_name() for c in actor.get_components_by_class(unreal.ActorComponent)]}


PREVIEW_IDS = globals().get("PREVIEW_IDS", {})


def component_info(obj):
    info = {"class": obj.get_class().get_name()}
    if isinstance(obj, unreal.SceneComponent):
        rotation = obj.get_editor_property("relative_rotation")
        info.update(location=xyz(obj.get_editor_property("relative_location")),
                    rotation=[rotation.roll, rotation.pitch, rotation.yaw],
                    scale=xyz(obj.get_editor_property("relative_scale3d")))
    if isinstance(obj, unreal.StaticMeshComponent):
        mesh = obj.get_editor_property("static_mesh")
        info["mesh"] = mesh.get_path_name() if mesh else None
    if isinstance(obj, unreal.MeshComponent):
        info["materials"] = [m.get_path_name() if m else None for m in obj.get_materials()]
    return info


def blueprint_details(name, bp):
    if name == "bp_ancestry":
        chain = []
        while bp:
            parent = LIB.get_blueprint_parent_class(bp).get_path_name()
            if parent in chain:
                raise RuntimeError("Circular Blueprint inheritance")
            chain.append(parent)
            if not parent.startswith("/Game/"):
                break
            bp = load_bp(parent.split(".")[0])
        return chain
    if name == "bp_defaults":
        obj = unreal.get_default_object(bp.generated_class())
        values = {}
        sources = [bp] + [load_bp(parent.split(".")[0]) for parent in blueprint_details("bp_ancestry", bp)
                          if parent.startswith("/Game/")]
        keys = {str(key) for source in sources for key in LIB.list_member_variable_names(source, False)}
        dispatchers = {str(key) for source in sources for key in LIB.list_event_dispatchers(source)}
        for key in sorted(keys - dispatchers):
            try:
                value = obj.get_editor_property(str(key))
            except Exception:
                continue
            if type(value) in (int, float, str, bool):
                values[key] = value
        return values
    helpers = unreal.SubobjectDataBlueprintFunctionLibrary
    result = {}
    for key, data in ashen_blueprints.components(bp)[2].items():
        obj = helpers.get_object_for_blueprint(data, bp)
        info = component_info(obj) if obj else {}
        info.update(inherited=helpers.is_inherited_component(data), native=helpers.is_native_component(data))
        result[key] = info
    return result


def edit_component(name, args):
    bp = load_bp(args["path"])
    obj = ashen_blueprints.local_component(bp, args["component"])
    if not isinstance(obj, unreal.SceneComponent):
        raise ValueError("Expected scene component")
    if name == "bp_component_transform":
        field = args["field"]
        key = "relative_scale3d" if field == "scale" else "relative_" + field
        if field == "rotation":
            value = unreal.Rotator(roll=args["x"], pitch=args["y"], yaw=args["z"])
        else:
            value = unreal.Vector(args["x"], args["y"], args["z"])
    elif name == "bp_component_mesh":
        if not isinstance(obj, unreal.StaticMeshComponent):
            raise ValueError("Expected static mesh component")
        key = "static_mesh"
        value = project_asset(args["mesh"], unreal.StaticMesh)
    else:
        if not isinstance(obj, unreal.MeshComponent) or args["slot"] >= obj.get_num_materials():
            raise ValueError("Expected an existing mesh material slot")
        value = project_asset(args["material"], unreal.MaterialInterface)
    with unreal.ScopedEditorTransaction("AshenMCP " + name):
        bp.modify()
        obj.modify()
        if name == "bp_component_material":
            obj.set_material(args["slot"], value)
        else:
            obj.set_editor_property(key, value)
    return component_info(obj)


def color(args):
    return unreal.LinearColor(*[args[channel] for channel in "rgba"])


def create_material(args):
    path = args["path"]
    if ASSETS.does_asset_exist(path):
        raise ValueError("Destination exists")
    folder, asset_name = path.rsplit("/", 1)
    if "parent" in args:
        parent = project_asset(args["parent"], unreal.MaterialInterface)
        cls = unreal.MaterialInstanceConstant
        factory = unreal.MaterialInstanceConstantFactoryNew()
    else:
        if any(not 0 <= args[k] <= 1 for k in ("metallic", "roughness")):
            raise ValueError("Metallic and roughness must be in [0,1]")
        cls = unreal.Material
        factory = unreal.MaterialFactoryNew()
    asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(asset_name, folder, cls, factory)
    if not asset:
        raise RuntimeError("Material creation failed")
    lib = unreal.MaterialEditingLibrary
    if "parent" in args:
        lib.set_material_instance_parent(asset, parent)
        lib.update_material_instance(asset)
    else:
        prop = unreal.MaterialProperty
        params = [("Tint", color(args), prop.MP_BASE_COLOR),
                  ("Roughness", float(args["roughness"]), prop.MP_ROUGHNESS),
                  ("Metallic", float(args["metallic"]), prop.MP_METALLIC)]
        for index, (key, value, output) in enumerate(params):
            kind = unreal.MaterialExpressionScalarParameter if index else unreal.MaterialExpressionVectorParameter
            node = lib.create_material_expression(asset, kind, -400, index * 240)
            node.set_editor_property("parameter_name", key)
            node.set_editor_property("default_value", value)
            if not lib.connect_material_property(node, "", output):
                raise RuntimeError("Failed to connect " + key + ". Inspect unsaved material.")
        lib.recompile_material(asset)
    return asset.get_path_name()


def material_action(name, args):
    if name in ("mat_create", "mat_instance"):
        return create_material(args)
    asset = project_asset(args["path"], (unreal.Material, unreal.MaterialInstanceConstant))
    if name == "mat_save":
        if not ASSETS.save_loaded_asset(asset, only_if_is_dirty=False):
            raise RuntimeError("Material save failed")
        return asset.get_path_name()
    lib = unreal.MaterialEditingLibrary
    instance = isinstance(asset, unreal.MaterialInstanceConstant)
    prefix = "get_material_instance_" if instance else "get_material_default_"
    if name == "mat_inspect":
        parent = asset.get_editor_property("parent") if instance else None
        result = {"parent": parent.get_path_name() if parent else None}
        for kind in ("scalar", "vector", "texture"):
            values = {}
            for key in getattr(lib, "get_" + kind + "_parameter_names")(asset):
                value = getattr(lib, prefix + kind + "_parameter_value")(asset, key)
                if kind == "vector":
                    value = [value.r, value.g, value.b, value.a]
                elif kind == "texture":
                    value = value.get_path_name() if value else None
                values[str(key)] = value
            result[kind] = values
        return result
    if not instance:
        raise ValueError("Parameter overrides require a constant instance")
    kind = name.removeprefix("mat_")
    key = args["member"]
    if key not in map(str, getattr(lib, "get_" + kind + "_parameter_names")(asset)):
        raise ValueError("Unknown " + kind + " parameter")
    if kind == "texture":
        value = project_asset(args["texture"], unreal.Texture2D)
    elif kind == "vector":
        value = color(args)
    else:
        value = float(args["value"])
    with unreal.ScopedEditorTransaction("AshenMCP " + name):
        asset.modify()
        # UE can return false even when it applies the override. Verify the effective value.
        getattr(lib, "set_material_instance_" + kind + "_parameter_value")(asset, key, value)
        lib.update_material_instance(asset)
    actual = material_action("mat_inspect", args)[kind][key]
    if kind == "texture":
        matches = actual == value.get_path_name()
    elif kind == "vector":
        matches = all(math.isclose(v, args[c], rel_tol=1e-6, abs_tol=1e-8) for v, c in zip(actual, "rgba"))
    else:
        matches = math.isclose(actual, value, rel_tol=1e-6, abs_tol=1e-8)
    if not matches:
        raise RuntimeError("Parameter readback mismatch. Inspect the unsaved instance.")
    return actual


def create_variant(name, args, source):
    dest = args["destination"]
    if ASSETS.does_asset_exist(dest):
        raise ValueError("Destination exists")
    if name in ("anim_copy", "ui_create"):
        asset = ASSETS.duplicate_asset(args["path"], dest)
    else:
        if not isinstance(source, unreal.AnimSequence) or not source.get_skeleton():
            raise ValueError("Expected an animation sequence with a skeleton")
        folder, label = dest.rsplit("/", 1)
        if name == "anim_blueprint":
            cls = unreal.AnimBlueprint
            factory = unreal.AnimBlueprintFactory()
        else:
            cls = unreal.AnimMontage
            factory = unreal.AnimMontageFactory()
            factory.set_editor_property("source_animation", source)
        factory.set_editor_property("target_skeleton", source.get_skeleton())
        asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(label, folder, cls, factory)
    if not asset:
        raise RuntimeError("Creation failed")
    return asset.get_path_name()


def save_variant(asset):
    if isinstance(asset, unreal.Blueprint) and not LIB.compile_blueprint(asset):
        raise RuntimeError("Compile failed. Inspect the Blueprint before saving.")
    if not ASSETS.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError("Save failed")
    return asset.get_path_name()


def notify_info(event):
    notify = event.get_editor_property("notify")
    if isinstance(notify, unreal.AnimNotify_PlayMontageNotify):
        label = notify.get_editor_property("notify_name")
    else:
        label = event.get_editor_property("notify_name")
    return {"name": str(label), "time": unreal.AnimationLibrary.get_anim_notify_event_trigger_time(event),
            "duration": unreal.AnimationLibrary.get_anim_notify_event_duration(event)}


def animation_action(name, args):
    if name == "anim_save":
        return save_variant(project_asset(args["path"], (unreal.AnimSequence, unreal.AnimMontage,
                                                        unreal.AnimBlueprint, unreal.BlendSpace1D)))
    asset = project_asset(args["path"], (unreal.AnimSequence, unreal.AnimMontage, unreal.AnimBlueprint))
    if "destination" in args:
        return create_variant(name, args, asset)
    if isinstance(asset, unreal.AnimBlueprint):
        if name != "anim_inspect":
            raise ValueError("Expected a sequence or montage")
        skeleton = asset.get_editor_property("target_skeleton")
        return {"skeleton": skeleton.get_path_name() if skeleton else None,
                "parent": LIB.get_blueprint_parent_class(asset).get_path_name(),
                "graphs": [str(key) for key in LIB.list_graph_names(asset)]}
    lib = unreal.AnimationLibrary
    tracks = [str(key) for key in lib.get_animation_notify_track_names(asset)]
    montage = isinstance(asset, unreal.AnimMontage)
    if name == "anim_inspect":
        skeleton = asset.get_skeleton()
        events = lib.get_animation_notify_events(asset)
        info = {"class": asset.get_class().get_name(), "seconds": asset.get_play_length(),
                "rate": asset.get_editor_property("rate_scale"), "tracks": tracks,
                "skeleton": skeleton.get_path_name() if skeleton else None,
                "notifies": [notify_info(event) for event in events]}
        if montage:
            info["slots"] = [str(slot) for slot in lib.get_montage_slot_names(asset)]
            info["sections"] = [str(asset.get_section_name(i)) for i in range(asset.get_num_sections())]
        return info
    with unreal.ScopedEditorTransaction("AshenMCP " + name):
        if name == "anim_rate":
            if not 0 < args["rate"] <= 10:
                raise ValueError("Rate outside (0,10]")
            asset.modify()
            asset.set_editor_property("rate_scale", float(args["rate"]))
            return asset.get_editor_property("rate_scale")
        track = args["track"]
        if name == "anim_track":
            if track.casefold() in {key.casefold() for key in tracks}:
                raise ValueError("Track already exists")
            asset.modify()
            lib.add_animation_notify_track(asset, track)
            return [str(key) for key in lib.get_animation_notify_track_names(asset)]
        if not montage or track not in tracks or not 0 <= args["time"] < asset.get_play_length():
            raise ValueError("Expected montage, existing track and time inside montage")
        for event in lib.get_animation_notify_events(asset):
            existing = notify_info(event)
            if (existing["name"].casefold() == args["member"].casefold()
                    and math.isclose(existing["time"], args["time"], abs_tol=0.0002)):
                raise ValueError("This named notify already exists at that time")
        asset.modify()
        notify = lib.add_animation_notify_event(asset, track, args["time"], unreal.AnimNotify_PlayMontageNotify)
        if not notify:
            raise RuntimeError("Cannot create Montage Notify")
        notify.set_editor_property("notify_name", args["member"])
        return str(notify.get_editor_property("notify_name"))


def blackboard_info(board):
    parent = board.get_editor_property("parent")
    keys = {}
    for entry in board.get_editor_property("keys"):
        kind = entry.get_editor_property("key_type")
        keys[str(entry.get_editor_property("entry_name"))] = kind.get_class().get_name() if kind else None
    return {"parent": parent.get_path_name() if parent else None, "keys": keys}


def ai_action(name, args):
    path = args["path"]
    if name == "ai_blueprint":
        bp = ashen_blueprints.create(path, args["kind"])
        return {"path":bp.get_path_name(), "compiled":LIB.compile_blueprint(bp)}
    if name in ("ai_blackboard", "ai_tree"):
        if ASSETS.does_asset_exist(path):
            raise ValueError("Destination exists")
        folder, label = path.rsplit("/", 1)
        if name == "ai_tree":
            board = project_asset(args["blackboard"], unreal.BlackboardData)
            cls, factory = unreal.BehaviorTree, unreal.BehaviorTreeFactory()
        else:
            cls, factory = unreal.BlackboardData, unreal.BlackboardDataFactory()
        asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(label, folder, cls, factory)
        if not asset:
            raise RuntimeError("AI asset creation failed")
        if name == "ai_tree":
            asset.set_editor_property("blackboard_asset", board)
        return asset.get_path_name()
    asset = project_asset(path, (unreal.BlackboardData, unreal.BehaviorTree))
    if name == "ai_save":
        return save_variant(asset)
    if isinstance(asset, unreal.BehaviorTree):
        if name != "ai_inspect":
            raise ValueError("Expected a blackboard")
        board = asset.get_editor_property("blackboard_asset")
        root = asset.get_editor_property("root_node")
        return {"blackboard":board.get_path_name() if board else None,
                "root":root.get_class().get_name() if root else None}
    if name == "ai_inspect":
        return blackboard_info(asset)
    member = args["member"]
    board = asset
    while board:
        if member.casefold() in {"none", "selfactor"} | {k.casefold() for k in blackboard_info(board)["keys"]}:
            raise ValueError("Duplicate or reserved blackboard key")
        board = board.get_editor_property("parent")
    with unreal.ScopedEditorTransaction("AshenMCP add blackboard key"):
        entry = unreal.BlackboardEntry()
        entry.set_editor_property("entry_name", member)
        cls = unreal.load_class(None, "/Script/AIModule.BlackboardKeyType_" + args["kind"])
        if not cls:
            raise RuntimeError("Missing UE blackboard key type")
        key_type = unreal.new_object(cls, outer=asset)
        entry.set_editor_property("key_type", key_type)
        asset.modify()
        asset.set_editor_property("keys", [*asset.get_editor_property("keys"), entry])
    return blackboard_info(asset)


def profile_editor(name):
    if name == "level_profile":
        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
        classes = Counter(actor.get_class().get_name() for actor in actors)
        components = Counter(c.get_class().get_name() for actor in actors
                             for c in actor.get_components_by_class(unreal.ActorComponent))
        return {"actors":len(actors), "components":sum(components.values()),
                "actor_classes":classes.most_common(30), "component_classes":components.most_common(30)}
    samples = getattr(unreal, "_ashen_intervals", [])
    if name == "perf_start":
        if getattr(unreal, "_ashen_sampler", None) is not None:
            raise RuntimeError("Sampling already active")
        samples = []
        unreal._ashen_intervals = samples

        def sample(delta):
            samples.append(delta * 1000)
            if len(samples) >= 120:
                unreal.unregister_slate_post_tick_callback(unreal._ashen_sampler)
                unreal._ashen_sampler = None

        unreal._ashen_sampler = unreal.register_slate_post_tick_callback(sample)
        return {"target":120}
    values = sorted(samples)
    if not values:
        return {"ticks":0}
    return {"ticks":len(values), "complete":len(values) >= 120, "mean_ms":sum(values)/len(values),
            "p95_ms":values[math.ceil(len(values)*0.95)-1], "max_ms":values[-1],
            "over_33ms":sum(v > 33.33 for v in values)}


def pie_action(slot, action):
    worlds = {}
    owners = []
    for world in unreal.EditorLevelLibrary.get_pie_worlds(True):
        rows = []
        for pawn in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Pawn):
            if hasattr(pawn, "get_enemy_health"):
                asc = ability_system_component(pawn)
                rows.append({"enemy": pawn.get_name(), "hp": pawn.get_enemy_health(),
                             "max_hp": optional_call(pawn, "get_enemy_max_health"),
                             "radius": optional_call(pawn, "get_warning_radius"),
                             "segments": optional_call(pawn, "get_warning_segments"),
                             "seconds": optional_call(pawn, "get_warning_seconds"),
                             "break_progress": optional_call(pawn, "get_boss_break_progress"),
                             "break_count": optional_call(pawn, "get_boss_break_count"),
                             "break_interrupted": optional_call(pawn, "get_boss_break_interrupted_count"),
                             "grip_rescued": optional_call(pawn, "get_boss_grip_rescued_count"),
                             "grip_failed": optional_call(pawn, "get_boss_grip_failed_count"),
                             "grip_interrupted": optional_call(pawn, "get_boss_grip_interrupted_count"),
                             "ember_mark": optional_call(pawn, "is_ember_marked"),
                             "ember_mark_seconds": optional_call(pawn, "get_ember_mark_seconds"),
                             "broken": optional_call(pawn, "is_boss_broken"),
                             "broken_seconds": optional_call(pawn, "get_broken_seconds"),
                             "action": pawn.get_enemy_action(), "focus": pawn.get_enemy_target_slot(),
                             "phase": pawn.get_enemy_phase(), "landed": pawn.get_enemy_hits(),
                             "dead_tag": pawn.has_enemy_dead_tag(), "pos": xyz(pawn.get_actor_location()),
                             "cues": pawn.get_enemy_cue_count(), "sfx": optional_call(pawn, "get_enemy_sfx_count"),
                             "sfx_kind": optional_call(pawn, "get_enemy_sfx_kind"), "server": pawn.get_local_role() == unreal.NetRole.ROLE_AUTHORITY,
                             "asc_owner": asc.get_owner() == pawn if asc else False})
                continue
            if hasattr(pawn, "get_probe_health"):
                rows.append({"target": pawn.get_name(), "hp": pawn.get_probe_health(),
                             "reactions": pawn.get_probe_reactions(),
                             "pos": xyz(pawn.get_actor_location())})
                continue
            state = pawn.player_state
            if not state or not hasattr(pawn, "queue_pie_action"):
                continue
            local = pawn.is_locally_controlled()
            authority = pawn.get_local_role() == unreal.NetRole.ROLE_AUTHORITY
            lock = pawn.get_probe_lock()
            row = {"pawn": pawn.get_name(), "slot": state.get_player_slot(), "local": local, "server": authority,
                   "swings": pawn.get_probe_swing_count(), "step": pawn.get_probe_combo_step(),
                   "clips": pawn.get_probe_attack_clips(), "hits": pawn.get_probe_hit_clips(),
                   "skills": optional_call(pawn, "get_probe_skill_casts"),
                   "skills2": optional_call(pawn, "get_probe_skill2_casts"),
                   "ultimates": optional_call(pawn, "get_probe_ultimate_casts"),
                   "fx": optional_call(pawn, "get_probe_skill_fx_instances"),
                   "fx_kind": optional_call(pawn, "get_probe_skill_fx_kind"),
                   "sfx": optional_call(pawn, "get_probe_sfx_count"),
                   "sfx_kind": optional_call(pawn, "get_probe_sfx_kind"),
                   "shakes": optional_call(pawn, "get_probe_shake_count"),
                   "shake": optional_call(pawn, "get_probe_shake_intensity"),
                   "shake_peak": optional_call(pawn, "get_probe_shake_peak"),
                   "temp": state.get_temporary_state_tag_count(), "ping_ms": state.get_ping_in_milliseconds(),
                   "lock": lock.get_name() if lock else None, "pos": xyz(pawn.get_actor_location()),
                   "hp": state.get_health_value(), "max_hp": state.get_max_health_value(),
                   "stamina": state.get_stamina_value(), "max_stamina": state.get_max_stamina_value(),
                   "ember_energy": optional_call(state, "get_ember_energy_value"),
                   "ember_energy_max": optional_call(state, "get_max_ember_energy_value"),
                   "ember_ward": optional_call(state, "is_ember_ward_active"),
                   "ember_ward_seconds": optional_call(state, "get_ember_ward_seconds"),
                   "dead": bool(read_bool(state, "is_dead")), "speed": pawn.get_velocity().length()}
            if local:
                camera = pawn.get_component_by_class(unreal.CameraComponent)
                row.update(control=pawn.get_control_rotation().yaw, camera=camera.get_world_rotation().yaw)
            rows.append(row)
            if row["slot"] == slot and (authority if action in ("target", "target_side", "enemy", "defeat_player", "boss", "boss_cover", "away") else local and not authority):
                owners.append(pawn)
        worlds[world.get_path_name()] = rows
    if action == "defeat_player":
        if len(owners) != 1 or not owners[0].player_state.apply_damage_to_self_for_test(10000.0):
            raise RuntimeError("Expected one living authority pawn for the target-switch probe")
    elif action != "read":
        if len(owners) != 1:
            raise RuntimeError(f"PIE action {action}: expected one owner, found {len(owners)}")
        if not owners[0].queue_pie_action(action):
            raise RuntimeError(f"PIE action {action} refused by {owners[0].get_name()}")
    return worlds


HUD_SNAPSHOT_FIELDS = (
    "draw_count", "player_rows", "local_slot", "local_health", "local_max_health",
    "local_stamina", "local_max_stamina", "local_dead",
    "local_skill_name", "local_skill_cost", "local_skill_cooldown", "local_skill_ready",
    "local_skill2_name", "local_skill2_cost", "local_skill2_cooldown", "local_skill2_ready",
    "local_ember_energy", "local_max_ember_energy",
    "local_ultimate_name", "local_ultimate_cost", "local_ultimate_cooldown", "local_ultimate_ready",
    "local_ember_ward", "local_ember_ward_seconds",
    "teammate_health", "teammate_max_health", "teammate_stamina", "teammate_max_stamina",
    "teammate_ember_energy", "teammate_max_ember_energy", "teammate_dead",
    "teammate_ember_ward", "teammate_ember_ward_seconds",
    "boss_visible", "boss_health", "boss_max_health", "boss_phase", "boss_action",
    "boss_warning_seconds", "boss_warning_radius", "boss_warning_cone", "local_in_boss_warning",
    "boss_broken", "boss_broken_seconds",
    "boss_break_progress", "boss_break_count", "boss_break_interrupted",
    "boss_ember_marked", "boss_ember_mark_seconds",
    "hit_feedback_count", "hit_feedback_total", "hit_feedback_last_amount",
    "hit_feedback_last_kind", "hit_feedback_last_age",
    "frame_avg_ms", "frame_p95_ms", "frame_max_ms", "frame_fps", "frame_samples", "ping_ms",
    "login_required", "local_logged_in", "local_account", "login_ui_active",
    "login_pending", "login_status", "login_code",
)


def hud_snapshot():
    """D07: read the last rendered AAshenRelayHUD snapshot in each PIE world."""
    result = {}
    for world in unreal.EditorLevelLibrary.get_pie_worlds(True):
        rows = []
        for hud in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.HUD):
            if not hasattr(hud, "get_hud_snapshot"):
                continue
            snap = hud.get_hud_snapshot()
            row = {"hud": hud.get_name(), "hud_class": hud.get_class().get_name()}
            for field in HUD_SNAPSHOT_FIELDS:
                if hasattr(snap, field):
                    row[field] = getattr(snap, field)
                else:
                    row[field] = snap.get_editor_property(field)
            rows.append(row)
        result[world.get_path_name()] = rows
    return result


def request_round(slot, match_id, action):
    owners = []
    for world in unreal.EditorLevelLibrary.get_pie_worlds(True):
        if unreal.GameplayStatics.get_game_mode(world) is not None:
            continue
        pc = unreal.GameplayStatics.get_player_controller(world, 0)
        if pc and pc.player_state and pc.player_state.get_player_slot() == slot:
            owners.append(pc)
    if len(owners) != 1:
        raise RuntimeError(f"Expected one client for slot {slot}, found {len(owners)}")
    owners[0].request_round_action(match_id, {"cancel": 0, "ready": 1, "rematch": 2}[action])
    return {"queued": True, "match_id": match_id, "slot": slot, "action": action}


def submit_login(slot, action, account, password):
    """D10-01: submit account/password to a PIE client's local PlayerController login form."""
    clients = [world for world in unreal.EditorLevelLibrary.get_pie_worlds(True)
               if unreal.GameplayStatics.get_game_mode(world) is None]
    clients.sort(key=lambda world: world.get_path_name())
    if slot < 0 or slot >= len(clients):
        raise RuntimeError(f"No PIE client at index {slot}")
    world = clients[slot]
    pc = unreal.GameplayStatics.get_player_controller(world, 0)
    if pc is None or not hasattr(pc, "submit_login"):
        raise RuntimeError("PIE client controller has no login entry")
    if action in ("type_login", "type_register"):
        pc.type_login_keys_for_test(account, password, action == "type_register")
    else:
        pc.submit_login(account, password, action == "register")
    return {"queued": True, "slot": slot, "action": action, "account": account,
            "world": world.get_path_name()}


def lobby_snapshot():
    """Read PlayerStates directly: spectators have no combat Character."""
    result = {}
    for world in unreal.EditorLevelLibrary.get_pie_worlds(True):
        actors = unreal.GameplayStatics.get_all_actors_of_class
        state = next((g for g in actors(world, unreal.GameStateBase) if hasattr(g, "get_lobby_state")), None)
        if state is None:
            raise RuntimeError("AshenRelay lobby unavailable in " + world.get_path_name())
        lobby = state.get_lobby_state()
        pawns = {p.player_state: p.get_name() for p in actors(world, unreal.Character) if p.player_state}
        players = [{"id": p.player_id, "slot": p.get_player_slot(), "character": pawns.get(p),
                    "account": p.get_account_name() if hasattr(p, "get_account_name") else "",
                    "logged_in": bool(p.is_logged_in()) if hasattr(p, "is_logged_in") else False}
                   for p in actors(world, unreal.PlayerState) if hasattr(p, "get_player_slot")]
        result[world.get_path_name()] = {
            "server": unreal.GameplayStatics.get_game_mode(world) is not None,
            "match_id": lobby.match_id, "result": lobby.result.name,
            "special": lobby.special_victory, "deadline": lobby.phase_end_time,
            "login_required": bool(lobby.login_required),
            "seats": [{"ready": s.ready, "rematch": s.rematch, "away": s.away_until,
                       "damage": s.damage_dealt, "contributions": s.break_contributions,
                       "triggers": s.break_triggers, "deaths": s.deaths} for s in lobby.seats],
            "phase": lobby.phase.name, "capacity": lobby.capacity, "combatants": lobby.combatants,
            "players": sorted(players, key=lambda p: p["id"])}
    return result


def frame_stats(reset=False):
    """D07: read per-world GameState rolling frame timing; optionally clear it first."""
    result = {}
    for world in unreal.EditorLevelLibrary.get_pie_worlds(True):
        row = None
        for state in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.GameStateBase):
            if hasattr(state, "get_frame_avg_ms"):
                if reset:
                    state.reset_frame_stats()
                row = {"game_state": state.get_name(), "samples": state.get_frame_sample_count(),
                       "avg_ms": state.get_frame_avg_ms(), "p95_ms": state.get_frame_p95_ms(),
                       "max_ms": state.get_frame_max_ms(), "fps": state.get_frame_fps(),
                       "slow_frames": state.get_frame_slow_count()}
                break
        result[world.get_path_name()] = row
    return result


def _capture_base(kind):
    saved = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()))
    return saved / "Screenshots" / kind


def _new_capture_run(base, run=None):
    """Allocate a fresh run directory; an explicit run id must not already exist, and old captures are never reused or cleared."""
    if run is not None:
        if not isinstance(run, str) or not re.fullmatch(r"[A-Za-z0-9_-]{1,64}", run):
            raise ValueError("Invalid capture run id")
        folder = base / run
        if folder.exists():
            raise RuntimeError("Capture run directory already exists: " + str(folder))
        return folder
    stamp = time.strftime("%Y%m%d-%H%M%S")
    for _ in range(64):
        folder = base / f"{stamp}-{uuid.uuid4().hex[:8]}"
        if not folder.exists():
            return folder
    raise RuntimeError("Unable to allocate a new capture run directory under " + str(base))


def _local_pie_clients():
    """Return (world, player_slot) for each local PIE client, including signed-out spectators (slot -1)."""
    clients = []
    for world in unreal.EditorLevelLibrary.get_pie_worlds(True):
        if unreal.GameplayStatics.get_game_mode(world) is not None:
            continue
        pc = unreal.GameplayStatics.get_player_controller(world, 0)
        if pc is None or not pc.is_local_player_controller():
            continue
        state = pc.player_state
        player_slot = state.get_player_slot() if state is not None and hasattr(state, "get_player_slot") else -1
        clients.append((world, player_slot))
    return clients


def pie_screenshot(slot=None, name=None, run=None):
    """D08: capture a PNG of each selected PIE client's viewport into a new or explicit run folder; never deletes or overwrites files."""
    targets = [(world, player_slot) for world, player_slot in _local_pie_clients()
               if slot is None or player_slot == slot]
    if not targets:
        raise RuntimeError("No local PIE client found for capture")
    base = _capture_base("WindowsEditor")
    if run is not None:
        if not isinstance(run, str) or not re.fullmatch(r"[A-Za-z0-9_-]{1,64}", run):
            raise ValueError("Invalid capture run id")
        folder = base / run
    else:
        folder = _new_capture_run(base)
    planned = []
    for world, player_slot in targets:
        if name is not None:
            target = folder / f"{name}_slot{player_slot}.png"
        else:
            index = 0
            while True:
                target = folder / f"AshenRelay_{index:04d}_slot{player_slot}.png"
                if not target.exists() and not any(target == existing for existing, _, _ in planned):
                    break
                index += 1
        if target.exists() or any(target == existing for existing, _, _ in planned):
            raise RuntimeError("Screenshot file already exists: " + str(target))
        planned.append((target, world, player_slot))
    folder.mkdir(parents=True, exist_ok=True)
    results = []
    for target, world, player_slot in planned:
        captured = unreal.AshenBridgeLibrary.capture_viewport(world, str(target))
        if not captured:
            raise RuntimeError("Viewport capture unavailable for " + world.get_path_name())
        results.append({"world": world.get_path_name(), "slot": player_slot,
                        "file": captured, "directory": str(folder)})
    return results


def record_pie(slot, name, interval=0.15, frames=60, run=None):
    """D08: capture a fixed-length PNG sequence into a fresh run folder after the target client has been verified."""
    target = next(((world, player_slot) for world, player_slot in _local_pie_clients()
                   if player_slot == slot), None)
    if target is None:
        raise RuntimeError("No local PIE client found for recording")
    world, player_slot = target
    folder = _new_capture_run(_capture_base("Sequence") / name, run)
    folder.mkdir(parents=True, exist_ok=True)
    requested = unreal.AshenBridgeLibrary.capture_viewport_sequence(
        world, str(folder), name, float(interval), int(frames))
    if requested <= 0:
        try:
            folder.rmdir()
        except OSError:
            pass
        raise RuntimeError("Viewport sequence capture unavailable for " + world.get_path_name())
    return {"world": world.get_path_name(), "slot": player_slot, "directory": str(folder), "prefix": name,
            "run": folder.name, "frames": requested, "interval": interval,
            "first": str(folder / f"{name}_0000.png"),
            "last": str(folder / f"{name}_{requested - 1:04d}.png")}


def capture_exit_test(action):
    """D08-02 dev-only: register a viewport capture in the running PIE then immediately request ending PIE."""
    if action not in ("screenshot", "sequence"):
        raise ValueError("Unsupported capture test action")
    targets = _local_pie_clients()
    if not targets:
        raise RuntimeError("No local PIE client found for capture test")
    world, slot = targets[0]
    root = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())) / "AshenMCP" / "CaptureLifecycle"
    folder = root / f"{time.strftime('%Y%m%d-%H%M%S')}-{uuid.uuid4().hex[:8]}"
    folder.mkdir(parents=True, exist_ok=True)
    if action == "screenshot":
        target = folder / f"exit_slot{slot}.png"
        requested = unreal.AshenBridgeLibrary.capture_viewport(world, str(target))
        if not requested:
            raise RuntimeError("Viewport capture unavailable for " + world.get_path_name())
        result = {"action": action, "world": world.get_path_name(), "slot": slot,
                  "file": requested, "directory": str(folder)}
    else:
        frames = 240
        requested = unreal.AshenBridgeLibrary.capture_viewport_sequence(world, str(folder), "exit", 0.04, frames)
        if requested <= 0:
            raise RuntimeError("Viewport sequence capture unavailable for " + world.get_path_name())
        result = {"action": action, "world": world.get_path_name(), "slot": slot, "directory": str(folder),
                  "prefix": "exit", "frames": requested, "first": str(folder / "exit_0000.png")}
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
    result["exit_requested"] = True
    return result


def net_emulation(lag=None, loss=None, reset=False):
    """D11-05: apply engine packet emulation (NetEmulation.PktLag/PktLoss) or turn it off on the active PIE net drivers."""
    worlds = unreal.EditorLevelLibrary.get_pie_worlds(True)
    if not worlds:
        raise RuntimeError("No active PIE worlds for network emulation")
    commands = []
    if reset:
        commands.append("NetEmulation.Off")
    else:
        if lag is not None:
            commands.append("NetEmulation.PktLag %d" % int(lag))
        if loss is not None:
            commands.append("NetEmulation.PktLoss %d" % int(loss))
        if not commands:
            raise RuntimeError("Provide lag, loss or reset")
    results = []
    for world in worlds:
        for command in commands:
            unreal.SystemLibrary.execute_console_command(world, command)
        results.append({"world": world.get_path_name(),
                        "server": unreal.GameplayStatics.get_game_mode(world) is not None})
    return {"commands": commands, "worlds": results}


def execute(name, args):
    ashen_commands.validate(name, args)
    if name == "pie_action":
        return pie_action(**args)
    if name == "pie_round_fixture":
        modes = [unreal.GameplayStatics.get_game_mode(w) for w in unreal.EditorLevelLibrary.get_pie_worlds(True)]
        servers = [m for m in modes if m and hasattr(m, "probe_round")]
        if len(servers) != 1 or not servers[0].probe_round(args["scenario"], args["slot"]):
            raise RuntimeError("Round fixture rejected")
        return {"simulated": args["scenario"], "slot": args["slot"]}
    if name == "pie_round":
        return request_round(**args)
    if name == "pie_login":
        return submit_login(**args)
    if name == "pie_lobby":
        return lobby_snapshot()
    if name == "pie_hud":
        return hud_snapshot()
    if name == "pie_frame_stats":
        return frame_stats(bool(args.get("reset", False)))
    if name == "pie_screenshot":
        return pie_screenshot(args.get("slot"), args.get("name"), args.get("run"))
    if name == "pie_record":
        return record_pie(args["slot"], args["name"], args.get("interval", 0.15), args.get("frames", 60), args.get("run"))
    if name == "pie_test_capture":
        return capture_exit_test(args["action"])
    if name == "world_settings":
        return read_world_settings()
    if name == "set_world_game_mode":
        return write_world_game_mode(args)
    if name == "bp_class_set":
        return write_blueprint_class_default(args)
    if name == "pie_respawn":
        return respawn_pie_players(args["source"])
    if name == "pie_asc_activate":
        return activate_strike_abilities()
    if name == "pie_asc_health":
        return set_probe_health(float(args["health"]))
    if name == "pie_asc_stamina":
        return set_probe_stamina(float(args["stamina"]), args.get("slot"))
    if name == "pie_asc_energy":
        return set_probe_energy(float(args["energy"]), args.get("slot"))
    if name == "pie_net_emulation":
        return net_emulation(args.get("lag"), args.get("loss"), bool(args.get("reset", False)))
    if name == "pie_asc_damage":
        return apply_probe_damage(float(args["amount"]))
    if name == "pie_asc_temp_state":
        return apply_probe_temp_state()
    if name in ashen_commands.GAMEPLAY_COMMANDS:
        return ashen_gameplay.execute(name, args, execute)
    if name in ashen_commands.FX_COMMANDS:
        return ashen_effects.execute(name, args)
    if name in ashen_commands.DATA_COMMANDS:
        return ashen_data.execute(name,args)
    if name.startswith("input_"):
        return ashen_inputs.execute(name,args)
    if name in ashen_commands.SPECIAL_GRAPH_COMMANDS:
        return ashen_special_graphs.execute(name, args)
    if name in ("bridge_status", "bp_graph_index", "bp_graph_audit"):
        return ashen_graphs.graph_audit(name, args)
    if name.startswith("ai_"):
        return ai_action(name, args)
    if name in ("perf_start", "perf_result", "level_profile"):
        return profile_editor(name)
    if name == "asset_audit":
        result = execute("asset_info", args)
        links = execute("bp_dependencies", args)
        # World Partition external actor/object packages are not assets in the Asset Registry; skip them
        # instead of reporting valid OFPA packages as missing project dependencies.
        packages = [path for path in links["dependencies"] if path.startswith("/Game/")
                    and not path.startswith(("/Game/__ExternalActors__/", "/Game/__ExternalObjects__/"))]
        result.update(links)
        result["missing_project_packages"] = [path for path in packages if not ASSETS.does_asset_exist(path)]
        return result
    if name.startswith("anim_"):
        return animation_action(name, args)
    if name.startswith("ui_"):
        if name == "ui_create":
            return create_variant(name, args, project_asset(args["path"], unreal.WidgetBlueprint))
        if name == "ui_save":
            return save_variant(project_asset(args["path"], unreal.WidgetBlueprint))
        return ashen_widgets.execute(name, args)
    if name.startswith("mat_"):
        return material_action(name, args)
    if name in ("bp_components", "bp_defaults", "bp_ancestry"):
        return blueprint_details(name, load_bp(args["path"]))
    if name.startswith("bp_component_"):
        return edit_component(name, args)
    if name == "pie_snapshot":
        return snapshot()
    if name == "pie_test_replication":
        if args["action"] == "start" and any(execute("dirty_packages", {}).values()):
            raise RuntimeError("Save pending changes before testing replication")
        return ashen_replication.execute(args["action"])
    if name == "dirty_packages":
        utils = unreal.EditorLoadingAndSavingUtils
        return {"maps":[p.get_name() for p in utils.get_dirty_map_packages()],
                "content":[p.get_name() for p in utils.get_dirty_content_packages()]}
    if name in ("level_open", "level_create"):
        if any(execute("dirty_packages", {}).values()):
            raise RuntimeError("Resolve unsaved packages before switching levels")
        level = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
        path = args["path"]
        if name == "level_create":
            if ASSETS.does_asset_exist(path):
                raise ValueError("Destination exists")
            return level.new_level(path)
        if execute("asset_info", args)["class"] != "World":
            raise ValueError("Expected a map")
        return level.load_level(path)
    if name == "level_save":
        return unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    if name == "asset_info":
        data = ASSETS.find_asset_data(args["path"])
        if not data.is_valid():
            raise ValueError("Unknown asset")
        return {"class":str(data.asset_class_path.asset_name), "package":str(data.package_name)}
    if name == "asset_duplicate":
        load_bp(args["path"])
        if ASSETS.does_asset_exist(args["destination"]):
            raise ValueError("Destination exists")
        copy = ASSETS.duplicate_asset(args["path"], args["destination"])
        if not copy:
            raise RuntimeError("Duplicate failed")
        return copy.get_path_name()
    if name == "asset_move":
        if not ASSETS.does_asset_exist(args["path"]):
            raise ValueError("Unknown asset")
        if ASSETS.does_asset_exist(args["destination"]):
            raise ValueError("Destination exists")
        if not ASSETS.rename_asset(args["path"], args["destination"]):
            raise RuntimeError("Asset move failed")
        return {"moved": args["destination"], "old_path": args["path"]}
    if name == "asset_delete":
        data = ASSETS.find_asset_data(args["path"])
        if not data.is_valid():
            raise ValueError("Unknown asset")
        asset_class = str(data.asset_class_path.asset_name)
        if not ASSETS.delete_asset(args["path"]):
            raise RuntimeError("Asset delete failed")
        return {"deleted": args["path"], "class": asset_class}
    if name == "bp_dependencies":
        registry = unreal.AssetRegistryHelpers.get_asset_registry()
        options = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True,
                                                        include_hard_package_references=True)
        return {key: [str(p) for p in fn(args["path"], options) or []]
                for key, fn in (("dependencies", registry.get_dependencies), ("referencers", registry.get_referencers))}
    action = actor_action if name.startswith("actor_") else ashen_graphs.execute
    read_only = (name in ("actor_info", "bp_graph", "bp_diagnostics", "bp_functions")
                 or (name in ("bp_rpc", "bp_variable_replication") and "mode" not in args)
                 or (name == "bp_layout" and args["preview"]))
    if read_only:
        return action(name, args)
    with unreal.ScopedEditorTransaction("AshenMCP " + name):
        return action(name, args)
