"""GAS, AI and batch checks in the UE editor."""
import json
import unreal
from ashen_blueprints import ASSETS, LIB, create, load_bp, local_component, project_asset


def report(raw):
    if not raw:
        raise ValueError("UE rejected this asset, target or configuration")
    return json.loads(raw)


def defaults(path, expected):
    bp = load_bp(path)
    obj = unreal.get_default_object(bp.generated_class())
    if not isinstance(obj, expected):
        raise ValueError("Unexpected Blueprint type")
    return bp, obj


def gas(name, args):
    api = unreal.AshenBridgeLibrary
    if name.startswith("tag_"):
        return report(api.manage_tags(args.get("tag",args.get("prefix")), name == "tag_register"))
    attr = None
    if "class_path" in args:
        attr = unreal.load_class(None,args["class_path"])
        if not attr or not isinstance(unreal.get_default_object(attr),unreal.AttributeSet):
            raise ValueError("Expected native AttributeSet")
    if name == "gas_attributes":
        return report(api.configure_effect(None,"",0,attr,"None",0))
    path = args["path"]
    if name == "gas_create":
        bp = create(path,args["kind"])
        return {"path":path,"compiled":LIB.compile_blueprint(bp)}
    if name == "gas_component":
        component = local_component(load_bp(path),args["component"])
        if not isinstance(component,unreal.AbilitySystemComponent):
            raise ValueError("Expected AbilitySystemComponent")
        return {"replicated":component.get_editor_property("replicates"),
                "component":component.get_path_name()}
    bp,obj = defaults(path,(unreal.GameplayAbility,unreal.GameplayEffect))
    if isinstance(obj,unreal.GameplayAbility):
        fields = {"cost":"cost_gameplay_effect_class","cooldown":"cooldown_gameplay_effect_class"}
        if name == "gas_bind":
            effects = {key:defaults(args[key],unreal.GameplayEffect)[0].generated_class() for key in fields}
            if effects["cost"] == effects["cooldown"]:
                raise ValueError("Use distinct cost and cooldown effects")
            with unreal.ScopedEditorTransaction("AshenMCP bind effects"):
                bp.modify()
                obj.modify()
                for key,field in fields.items():
                    obj.set_editor_property(field,effects[key])
        elif name != "gas_inspect":
            raise ValueError("Expected GameplayEffect")
        return {key:unreal.SystemLibrary.get_path_name(obj.get_editor_property(field)) if obj.get_editor_property(field) else None
                for key,field in fields.items()}
    if name == "gas_bind":
        raise ValueError("Expected GameplayAbility")
    with unreal.ScopedEditorTransaction("AshenMCP GameplayEffect"):
        result = report(api.configure_effect(obj,args.get("tag",""),args.get("seconds",0),
                                             attr,args.get("attribute","None"),-args.get("amount",0)))
    return result


def perception(name,args):
    bp = load_bp(args["path"])
    component = local_component(bp,args["component"])
    if not isinstance(component,unreal.AIPerceptionComponent):
        raise ValueError("Expected local AIPerceptionComponent")
    configs = list(component.get_editor_property("senses_config"))
    fields = {"sight":{"sight_radius":"radius","lose_sight_radius":"lose_radius",
                       "peripheral_vision_angle_degrees":"angle"},"hearing":{"hearing_range":"radius"}}
    classes = {"sight":unreal.AISenseConfig_Sight,"hearing":unreal.AISenseConfig_Hearing}
    if name != "sense_inspect":
        kind = name.removeprefix("sense_")
        if kind == "sight" and args["lose_radius"] < args["radius"]:
            raise ValueError("Lose radius must be at least the sight radius")
        with unreal.ScopedEditorTransaction("AshenMCP perception"):
            bp.modify()
            component.modify()
            config = next((c for c in configs if isinstance(c,classes[kind])),None)
            if not config:
                config = unreal.new_object(classes[kind],outer=component)
                configs.append(config)
            config.modify()
            for field,key in fields[kind].items():
                config.set_editor_property(field,args[key])
            component.set_editor_property("senses_config",configs)
    return {kind:{key:c.get_editor_property(field) for field,key in fields[kind].items()}
            for kind,cls in classes.items() for c in configs if isinstance(c,cls)}


def ai(name,args):
    path = args["path"]
    api = unreal.AshenBridgeLibrary
    if name.startswith("sense_"):
        return perception(name,args)
    if name == "eqs_grid":
        if args["radius"] > 50 * args["spacing"] or ASSETS.does_asset_exist(path):
            raise ValueError("Grid exceeds 101 per side or destination exists")
        folder,label = path.rsplit("/",1)
        factory = unreal.new_object(unreal.load_class(None,"/Script/EnvironmentQueryEditor.EnvironmentQueryFactory"))
        query = unreal.AssetToolsHelpers.get_asset_tools().create_asset(label,folder,unreal.EnvQuery,factory)
        return report(api.query_grid(query,args["radius"],args["spacing"],args["distance"]))
    if name == "eqs_inspect":
        return report(api.query_grid(project_asset(path,unreal.EnvQuery),0,0,False))
    if name == "ai_asset_save":
        asset = project_asset(path,(unreal.EnvQuery,unreal.StateTree))
        if isinstance(asset,unreal.StateTree):
            state = report(api.edit_state_tree(asset,"compile","",""))
            if not state["ready"] or state["dirty"]:
                raise RuntimeError("StateTree not ready")
        if not ASSETS.save_loaded_asset(asset,only_if_is_dirty=False):
            raise RuntimeError("Save failed")
        return path
    tree = project_asset(path,unreal.StateTree)
    if name == "state_copy":
        if ASSETS.does_asset_exist(args["destination"]):
            raise ValueError("Destination exists")
        tree = ASSETS.duplicate_loaded_asset(tree,args["destination"])
    with unreal.ScopedEditorTransaction("AshenMCP " + name):
        return report(api.edit_state_tree(tree,name.removeprefix("state_"),args.get("parent",args.get("source","")),
                                          args.get("label",args.get("target",""))))


def batch(name,folder,dispatch):
    if not ASSETS.does_directory_exist(folder):
        raise ValueError("Unknown project folder")
    paths = sorted({str(p).split(".")[0] for p in ASSETS.list_assets(folder,recursive=True)})
    if len(paths) > 50:
        raise ValueError("Select a folder with at most 50 assets")
    checked,issues = [],{}
    for path in paths:
        try:
            if name == "test_blueprints":
                bp = ASSETS.load_asset(path)
                if not isinstance(bp,unreal.Blueprint):
                    continue
                checked.append(path)
                if not LIB.compile_blueprint(bp):
                    issues[path] = "Compilation failed"
            else:
                checked.append(path)
                missing = dispatch("asset_audit",{"path":path})["missing_project_packages"]
                if missing:
                    issues[path] = missing
        except Exception as exc:
            issues[path] = str(exc)
    return {"passed":bool(checked) and not issues,"checked":checked,"issues":issues}


def execute(name,args,dispatch):
    if name.startswith(("gas_","tag_")):
        return gas(name,args)
    if name.startswith("test_"):
        return batch(name,args["folder"],dispatch)
    if name == "perf_budget":
        sample = dispatch("perf_result",{})
        if not sample.get("complete"):
            raise ValueError("Wait for perf_start to finish sampling")
        return {**sample,"budget_ms":args["budget_ms"],"passed":sample["p95_ms"] <= args["budget_ms"]}
    return ai(name,args)
