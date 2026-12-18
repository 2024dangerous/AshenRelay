"""Enhanced Input asset editing on the editor game thread (UE 5.8)."""
from collections import Counter
import unreal
from ashen_blueprints import ASSETS, project_asset


def prop(obj, name):
    return obj.get_editor_property(name)


def key_name(key):
    return str(prop(key, "key_name"))


def make_key(name):
    key = unreal.Key()
    key.set_editor_property("key_name", name)
    if not unreal.InputLibrary.key_is_valid(key):
        raise ValueError("Unknown UE input key: " + name)
    return key


def create(path, cls, factory_name):
    if ASSETS.does_asset_exist(path):
        raise ValueError("Destination exists")
    factory_class = unreal.load_class(None, "/Script/InputEditor." + factory_name)
    if not factory_class:
        raise RuntimeError("Enhanced Input editor factory unavailable")
    folder, label = path.rsplit("/", 1)
    asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        label, folder, cls, unreal.new_object(factory_class))
    if not asset:
        raise RuntimeError("Input asset creation failed")
    return asset


def action_settings(action):
    return {"path":action.get_path_name(), "value_type":str(prop(action,"value_type")),
            "consume":prop(action,"consume_input"), "paused":prop(action,"trigger_when_paused"),
            "accumulation":str(prop(action,"accumulation_behavior")), **rule_info(action)}


def setting_values(args):
    value = getattr(unreal.InputActionValueType, args["value_type"].upper())
    accumulation = (unreal.InputActionAccumulationBehavior.CUMULATIVE if args["accumulation"] == "cumulative"
                    else unreal.InputActionAccumulationBehavior.TAKE_HIGHEST_ABSOLUTE_VALUE)
    return {"value_type":value,"consume_input":args["consume"],"trigger_when_paused":args["paused"],
            "accumulation_behavior":accumulation}


def rule_info(target):
    result = {}
    for group in ("triggers","modifiers"):
        rows = []
        for index, rule in enumerate(prop(target,group)):
            row = {"index":index,"class":rule.get_class().get_name() if rule else None}
            if rule:
                for name in ("actuation_threshold","hold_time_threshold","tap_release_time_threshold",
                             "is_one_shot","x","y","z","scalar","order","lower_threshold","upper_threshold","type"):
                    try:
                        value = prop(rule,name)
                    except Exception:
                        continue
                    if isinstance(value, unreal.Vector):
                        value = [value.x,value.y,value.z]
                    elif not isinstance(value,(bool,int,float,str)):
                        value = str(value)
                    row[name] = value
            rows.append(row)
        result[group] = rows
    return result


def mapping_rows(data):
    result = []
    for index, mapping in enumerate(prop(data,"mappings")):
        action = prop(mapping,"action")
        key = prop(mapping,"key")
        result.append({"index":index,"action":action.get_path_name() if action else None,
                       "key":key_name(key),"valid_key":unreal.InputLibrary.key_is_valid(key),
                       **rule_info(mapping)})
    return result


def context_info(context):
    return {"path":context.get_path_name(),"description":str(prop(context,"context_description")),
            "registration":str(prop(context,"registration_tracking_mode")),
            "default":mapping_rows(prop(context,"default_key_mappings")),
            "profiles":{str(name):mapping_rows(data) for name,data in prop(context,"mapping_profile_overrides").items()}}


def match_mapping(mappings, action, key):
    name = key_name(key).casefold()
    return [i for i,m in enumerate(mappings) if prop(m,"action") == action and key_name(prop(m,"key")).casefold() == name]


def select_mapping(context, args):
    action = project_asset(args["action"], unreal.InputAction)
    key = make_key(args["key"])
    data = prop(context,"default_key_mappings")
    mappings = list(prop(data,"mappings"))
    matches = match_mapping(mappings,action,key)
    return data,mappings,matches,action,key


def commit_mapping(context, data, mappings):
    data.set_editor_property("mappings",mappings)
    context.set_editor_property("default_key_mappings",data)
    unreal.EnhancedInputLibrary.request_rebuild_control_mappings_using_context(context)


def mapping_edit(context, name, args):
    data,mappings,matches,action,key = select_mapping(context,args)
    if name == "input_map":
        if matches:
            raise ValueError("Action/key pair already mapped")
        mapping = unreal.EnhancedActionKeyMapping()
        mapping.set_editor_property("action",action)
        mapping.set_editor_property("key",key)
        mappings.append(mapping)
    else:
        if len(matches) != 1:
            raise ValueError("Expected exactly one matching default mapping")
        mappings.pop(matches[0])
    with unreal.ScopedEditorTransaction("AshenMCP " + name):
        context.modify()
        commit_mapping(context,data,mappings)
    return context_info(context)


def new_rule(owner, name, args):
    kind = args["kind"]
    if name == "input_trigger":
        cls = {"down":"Down","pressed":"Pressed","released":"Released","hold":"Hold",
               "hold_release":"HoldAndRelease","tap":"Tap"}[kind]
        values = {"actuation_threshold":args["threshold"]}
        if kind in ("hold","hold_release"):
            values["hold_time_threshold"] = args["seconds"]
        if kind == "hold":
            values["is_one_shot"] = args.get("one_shot",False)
        if kind == "tap":
            values["tap_release_time_threshold"] = args["seconds"]
        cls = getattr(unreal,"InputTrigger" + cls)
    else:
        cls = getattr(unreal,"InputModifier" + {"scalar":"Scalar","negate":"Negate","swizzle":"SwizzleAxis","dead_zone":"DeadZone"}[kind])
        if kind == "negate":
            values = {axis:args["negate_"+axis] for axis in "xyz"}
        elif kind == "scalar":
            values = {"scalar":unreal.Vector(*[args[axis] for axis in "xyz"])}
        elif kind == "swizzle":
            values = {"order":getattr(unreal.InputAxisSwizzle,args["order"])}
        else:
            values = {"lower_threshold":args["lower"],"upper_threshold":args["upper"],
                      "type":getattr(unreal.DeadZoneType,args["dead_zone"].upper())}
    rule = unreal.new_object(cls,outer=owner)
    for key,value in values.items():
        rule.set_editor_property(key,value)
    return rule


def edit_rules(asset, name, args):
    context = isinstance(asset,unreal.InputMappingContext)
    if context != ("action" in args):
        raise ValueError("Provide action and key only for a Mapping Context")
    if context:
        data,mappings,matches,action,key = select_mapping(asset,args)
        if len(matches) != 1:
            raise ValueError("Expected exactly one default mapping")
        target = mappings[matches[0]]
    else:
        target = asset
    group = {"input_trigger":"triggers","input_modifier":"modifiers"}.get(name,args.get("rules"))
    rules = list(prop(target,group))
    index = args.get("index")
    if index is not None and not 0 <= index < len(rules):
        raise ValueError("Rule index out of range")
    if name == "input_rule_move" and not 0 <= args["destination_index"] < len(rules):
        raise ValueError("Destination index out of range")
    with unreal.ScopedEditorTransaction("AshenMCP " + name):
        asset.modify()
        if index is None:
            rules.append(new_rule(asset,name,args))
        elif name == "input_rule_remove":
            rules.pop(index)
        else:
            rules.insert(args["destination_index"],rules.pop(index))
        target.set_editor_property(group,rules)
        if context:
            mappings[matches[0]] = target
            commit_mapping(asset,data,mappings)
    return rule_info(target)


def audit(context):
    info = context_info(context)
    findings = []
    for profile,rows in [("default",info["default"]),*info["profiles"].items()]:
        pairs = Counter((row["action"],row["key"]) for row in rows)
        keys = Counter(row["key"] for row in rows)
        for row in rows:
            if not row["action"] or not row["valid_key"]:
                findings.append({"profile":profile,"index":row["index"],"issue":"missing action or invalid key"})
            if pairs[row["action"],row["key"]] > 1:
                findings.append({"profile":profile,"index":row["index"],"issue":"duplicate action/key"})
            for group in ("triggers","modifiers"):
                if any(rule["class"] is None for rule in row[group]):
                    findings.append({"profile":profile,"index":row["index"],"issue":"null "+group})
        for key,count in keys.items():
            if count > 1:
                findings.append({"profile":profile,"key":key,"issue":"shared key; review intended input consumption"})
    return {"path":info["path"],"default_count":len(info["default"]),"profile_count":len(info["profiles"]),"findings":findings}


def execute(name,args):
    path = args["path"]
    if name in ("input_action_create","input_action_settings"):
        values = setting_values(args)
        action = (create(path,unreal.InputAction,"InputAction_Factory") if name == "input_action_create"
                  else project_asset(path,unreal.InputAction))
        with unreal.ScopedEditorTransaction("AshenMCP " + name):
            action.modify()
            for key,value in values.items():
                action.set_editor_property(key,value)
        return action_settings(action)
    if name == "input_context_create":
        return context_info(create(path,unreal.InputMappingContext,"InputMappingContext_Factory"))
    if name in ("input_trigger","input_modifier","input_rule_remove","input_rule_move","input_save"):
        asset = project_asset(path,(unreal.InputAction,unreal.InputMappingContext))
    elif name == "input_action_inspect":
        return action_settings(project_asset(path,unreal.InputAction))
    else:
        asset = project_asset(path,unreal.InputMappingContext)
    if name == "input_save":
        if not ASSETS.save_loaded_asset(asset,only_if_is_dirty=False):
            raise RuntimeError("Input asset save failed")
        return asset.get_path_name()
    if name == "input_context_inspect":
        return context_info(asset)
    if name == "input_audit":
        return audit(asset)
    if name == "input_context_settings":
        mode = unreal.MappingContextRegistrationTrackingMode
        with unreal.ScopedEditorTransaction("AshenMCP " + name):
            asset.modify()
            asset.set_editor_property("context_description",args["description"])
            asset.set_editor_property("registration_tracking_mode",mode.COUNT_REGISTRATIONS if args["tracked"] else mode.UNTRACKED)
        return context_info(asset)
    if name in ("input_map","input_unmap"):
        return mapping_edit(asset,name,args)
    return edit_rules(asset,name,args)
