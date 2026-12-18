"""Editor material graphs and project-local Niagara systems."""
import json
import time
import unreal
from ashen_blueprints import ASSETS, load_bp, local_component, project_asset
from ashen_commands import FX_COMMANDS

MAT = unreal.MaterialEditingLibrary


def node_info(node):
    sources = MAT.get_inputs_for_material_expression(node.get_outer(), node)
    return {"id":node.get_name(), "position":list(MAT.get_material_expression_node_position(node)),
            "inputs":list(MAT.get_material_expression_input_names(node)),
            "sources":[item.get_name() if item else None for item in sources],
            "outputs":list(MAT.get_material_expression_output_names(node))}


def status(material):
    return json.loads(unreal.AshenBridgeLibrary.material_status(material))


def add_node(material, nodes, name, args):
    kinds = {"mat_sample":"TextureSampleParameter2D", "mat_scalar_node":"ScalarParameter",
             "mat_vector_node":"VectorParameter"}
    cls = getattr(unreal, "MaterialExpression" + kinds.get(name, args.get("kind")))
    member = args.get("member")
    if member:
        names = [str(n.get_editor_property("parameter_name")).casefold() for n in nodes.values()
                 if isinstance(n, (unreal.MaterialExpressionParameter, unreal.MaterialExpressionTextureSampleParameter))]
        if member.casefold() in names + ["none"]:
            raise ValueError("Reserved or duplicate parameter")
    if name == "mat_sample":
        texture = project_asset(args["texture"], unreal.Texture2D)
    material.modify()
    node = MAT.create_material_expression(material, cls, int(args["x"]), int(args["y"]))
    if not node:
        raise RuntimeError("Expression creation failed")
    try:
        if member:
            node.set_editor_property("parameter_name", member)
        if name == "mat_sample":
            node.set_editor_property("texture", texture)
        elif name == "mat_scalar_node":
            node.set_editor_property("default_value", float(args["value"]))
        elif name == "mat_vector_node":
            node.set_editor_property("default_value", unreal.LinearColor(*[args[k] for k in "rgba"]))
        return node_info(node)
    except Exception:
        MAT.delete_material_expression(material, node)
        raise


def connect(material, nodes, args):
    source = nodes[args["node"]]
    output = args["output"]
    if output and output not in MAT.get_material_expression_output_names(source):
        raise ValueError("Unknown source output")
    if "property" in args:
        prop = getattr(unreal.MaterialProperty, "MP_" + args["property"])
        existing = MAT.get_material_property_input_node(material, prop)
        if existing:
            raise ValueError("Surface input already connected")
        material.modify()
        linked = MAT.connect_material_property(source, output, prop)
    else:
        target = nodes[args["target"]]
        pins = list(MAT.get_material_expression_input_names(target))
        pin = args["input"]
        if pins.count(pin) != 1:
            raise ValueError("Expected one matching target input")
        if MAT.get_inputs_for_material_expression(material, target)[pins.index(pin)]:
            raise ValueError("Target input already connected")
        stack, seen = [source], set()
        while stack:
            item = stack.pop()
            if item == target:
                raise ValueError("Connection would create a cycle")
            if item and item not in seen:
                seen.add(item)
                stack.extend(MAT.get_inputs_for_material_expression(material, item))
        material.modify()
        target.modify()
        linked = MAT.connect_material_expressions(source, output, target, pin)
    if not linked:
        raise ValueError("UE rejected connection")
    return {"connected":True}


def material_action(name, args):
    material = project_asset(args["path"], unreal.Material)
    if name == "mat_compile":
        MAT.recompile_material(material)
        return {"requested":True}
    if name == "mat_status":
        return status(material)
    nodes = {n.get_name():n for n in MAT.get_material_expressions(material) if n}
    if name == "mat_graph":
        roots = {}
        for key in FX_COMMANDS["mat_output"][1]["property"]["enum"]:
            prop = getattr(unreal.MaterialProperty, "MP_" + key)
            node = MAT.get_material_property_input_node(material, prop)
            if node:
                roots[key] = node.get_name()
        return {"nodes":[node_info(n) for n in nodes.values()], "roots":roots}
    with unreal.ScopedEditorTransaction("AshenMCP " + name):
        if name == "mat_layout":
            material.modify()
            MAT.layout_material_expressions(material)
            return {"count":len(nodes)}
        if name in ("mat_output","mat_link"):
            return connect(material, nodes, args)
        return add_node(material, nodes, name, args)


def preview(system, args):
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    location = unreal.Vector(*[args[k] for k in "xyz"])
    component = unreal.NiagaraFunctionLibrary.spawn_system_at_location(
        world, system, location, auto_destroy=True, pre_cull_check=False)
    if not component:
        raise RuntimeError("UE could not spawn the preview")
    deadline = time.monotonic() + args["seconds"]

    def expire(delta):
        if time.monotonic() >= deadline:
            unreal.unregister_slate_post_tick_callback(handle)
            if unreal.SystemLibrary.is_valid(component):
                component.call_method("K2_DestroyComponent", (component,))

    handle = unreal.register_slate_post_tick_callback(expire)
    return {"component":component.get_path_name(),"seconds":args["seconds"]}


def execute(name, args):
    if name.startswith("mat_"):
        return material_action(name, args)
    if name == "fx_component":
        bp = load_bp(args["path"])
        component = local_component(bp, args["component"])
        if not isinstance(component, unreal.NiagaraComponent):
            raise ValueError("Expected a NiagaraComponent")
        system = project_asset(args["system"], unreal.NiagaraSystem)
        with unreal.ScopedEditorTransaction("AshenMCP assign Niagara"):
            bp.modify()
            component.modify()
            component.set_editor_property("asset", system)
            component.set_editor_property("auto_activate", args["activate"])
        return component.get_editor_property("asset").get_path_name()
    system = project_asset(args["path"], unreal.NiagaraSystem)
    if name == "fx_create":
        if ASSETS.does_asset_exist(args["destination"]):
            raise ValueError("Destination exists")
        copy = ASSETS.duplicate_loaded_asset(system, args["destination"])
        if not copy:
            raise RuntimeError("Niagara template duplication failed")
        return copy.get_path_name()
    if name == "fx_preview":
        return preview(system, args)
    op = "read" if name in ("fx_inspect","fx_save") else name.removeprefix("fx_")
    value = float(args.get("value",args.get("enabled",0)))
    channels = unreal.LinearColor(*[args.get(k,0) for k in ("xyzw" if op == "vector" else "rgba")])
    with unreal.ScopedEditorTransaction("AshenMCP " + name):
        raw = unreal.AshenBridgeLibrary.niagara_edit(system, op, args.get("member",""), value, channels)
    result = json.loads(raw)
    if "error" in result:
        raise ValueError(result["error"])
    if name == "fx_save":
        if result["pending"] or not result["ready"]:
            raise RuntimeError("System not ready. Check fx_inspect")
        if not ASSETS.save_loaded_asset(system, only_if_is_dirty=False):
            raise RuntimeError("Niagara save failed")
        return system.get_path_name()
    return result
