"""Allowlisted Blueprint operations. All calls run on the editor game thread."""
import unreal
import ashen_spec

LIB = unreal.BlueprintEditorLibrary
ASSETS = unreal.EditorAssetLibrary


def project_asset(path, expected):
    obj = ASSETS.load_asset(path)
    if not isinstance(obj, expected) or obj.get_path_name().split(".")[0] != path:
        raise ValueError("Unexpected asset type or path: " + path)
    return obj


def load_bp(path):
    bp = ASSETS.load_asset(path)
    if not isinstance(bp, unreal.Blueprint) or bp.get_path_name().split(".")[0] != path:
        raise ValueError("Expected an existing Blueprint at its exact /Game path")
    return bp


def create(path, parent):
    if ASSETS.does_asset_exist(path):
        raise ValueError("Asset already exists")
    folder, name = path.rsplit("/", 1)
    if parent.startswith("/Game/"):
        base = load_bp(parent).generated_class()
    elif parent.startswith("/Script/"):
        base = unreal.load_class(None, parent)
        if base is None:
            raise ValueError("Unknown native parent class " + parent)
    else:
        base = getattr(unreal, parent).static_class()
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", base)
    bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.Blueprint, factory)
    if not bp:
        raise RuntimeError("Blueprint creation failed")
    return bp


def components(bp):
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    helpers = unreal.SubobjectDataBlueprintFunctionLibrary
    handles = subsystem.k2_gather_subobject_data_for_blueprint(bp)
    items = {}
    for handle in handles:
        data = helpers.get_data(handle)
        if helpers.is_component(data):
            key = str(helpers.get_variable_name(data))
            if key in ("None", ""):
                key = str(helpers.get_display_name(data))
            items[key] = data
    return subsystem, handles, items


def add_component(bp, member, kind):
    if not isinstance(unreal.get_default_object(bp.generated_class()), unreal.Actor):
        raise ValueError("Requires an Actor Blueprint")
    subsystem, handles, items = components(bp)
    if not handles or member.casefold() in {key.casefold() for key in items}:
        raise ValueError("Missing root or duplicate component")
    params = unreal.AddNewSubobjectParams(parent_handle=handles[0],
                                         new_class=getattr(unreal, kind).static_class(),
                                         blueprint_context=bp)
    handle, reason = subsystem.add_new_subobject(params=params)
    helpers = unreal.SubobjectDataBlueprintFunctionLibrary
    if not helpers.is_handle_valid(handle):
        raise RuntimeError(str(reason))
    current = str(helpers.get_variable_name(helpers.get_data(handle)))
    if current != member and not subsystem.rename_subobject(handle, unreal.Text(member)):
        raise RuntimeError("Component added but rename failed. Inspect or undo before retrying.")


def local_component(bp, component):
    data = components(bp)[2].get(component)
    helpers = unreal.SubobjectDataBlueprintFunctionLibrary
    if data is None or helpers.is_inherited_component(data) or helpers.is_native_component(data):
        raise ValueError("Select a component defined in this Blueprint")
    obj = helpers.get_object_for_blueprint(data, bp)
    if not obj or obj.get_path_name().split(".")[0] != bp.get_path_name().split(".")[0]:
        raise ValueError("Component template is outside this Blueprint")
    return obj


def property_access(bp, args, write):
    obj = unreal.get_default_object(bp.generated_class())
    if "component" in args:
        obj = local_component(bp, args["component"])
    key = args["property"]
    old = obj.get_editor_property(key)
    if not write:
        return old if type(old) in (str, int, float, bool) else str(old)
    value = args["value"]
    if type(old) is float and type(value) is int:
        value = float(value)
    if type(old) is not type(value):
        raise ValueError("Expected scalar type " + type(old).__name__)
    if value != old:
        bp.modify()
        obj.modify()
        obj.set_editor_property(key, value)
    return {"before": old, "after": obj.get_editor_property(key)}


def execute(name, args):
    ashen_spec.validate(name, args)
    path = args["path"]
    if name == "bp_create":
        bp = create(path, args["parent"])
        return {"created": bp.get_path_name(), "compiled": LIB.compile_blueprint(bp)}
    bp = load_bp(path)
    if name == "bp_open":
        return unreal.get_editor_subsystem(unreal.AssetEditorSubsystem).open_editor_for_assets([bp])
    if name == "bp_get":
        return property_access(bp, args, False)
    if name == "bp_inspect":
        return {"path": path, "parent": LIB.get_blueprint_parent_class(bp).get_path_name(),
                "variables": list(LIB.list_member_variable_names(bp, False)),
                "graphs": [str(n) for n in LIB.list_graph_names(bp)],
                "components": list(components(bp)[2])}
    if name in ("bp_compile", "bp_save"):
        if not LIB.compile_blueprint(bp):
            raise RuntimeError("Compile failed. Check LogBlueprint in the editor.")
        if name == "bp_save" and not ASSETS.save_loaded_asset(bp, only_if_is_dirty=False):
            raise RuntimeError("Save failed")
        return {"path": path, "compiled": True, "saved": name == "bp_save"}
    with unreal.ScopedEditorTransaction("AshenMCP " + name):
        if name == "bp_set":
            return property_access(bp, args, True)
        member = args["member"]
        existing = list(LIB.list_member_variable_names(bp, True)) + list(LIB.list_graph_names(bp))
        if member.casefold() in {str(n).casefold() for n in existing}:
            raise ValueError("Member name already in use")
        if name == "bp_add_variable":
            if not LIB.add_member_variable(bp, member, LIB.get_basic_type_by_name(args["kind"])):
                raise RuntimeError("Variable creation failed")
        elif name == "bp_add_function":
            graph = LIB.add_function_graph(bp, member)
            if not graph:
                raise RuntimeError("Function creation failed")
            member = graph.get_name()
        elif name == "bp_add_component":
            add_component(bp, member, args["kind"])
    if not LIB.compile_blueprint(bp):
        raise RuntimeError("Edit applied in memory. Compile failed, inspect or undo before retrying.")
    return {"path": path, "added": member, "compiled": True}
