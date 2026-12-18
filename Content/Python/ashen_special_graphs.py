"""Animation graphs and Behavior Trees use different schemas from ordinary K2 graphs."""
import json

import unreal
from ashen_blueprints import ASSETS, LIB, load_bp, project_asset
from ashen_graphs import select_graph


def bridge():
    api = getattr(unreal, "AshenBridgeLibrary", None)
    if not api or not hasattr(api, "editor_nodes"):
        raise RuntimeError("Requires AshenMCPBridge 2.0 beta 4. Rebuild and reopen the editor.")
    return api


def nodes(graph):
    return {item.get_name():item for item in bridge().editor_nodes(graph) if item}


def describe(node):
    if not node:
        raise ValueError("UE rejected the node, asset type, condition or graph")
    row = json.loads(bridge().describe_editor_node(node))
    if row.get("type") == "/Script/AIModule.BTDecorator_Blackboard" and "operation" in row:
        # Numeric comparison operators also start at zero. Only basic keys use Set/NotSet.
        tree = node.get_outer().get_outer()
        board = tree.get_editor_property("blackboard_asset") if isinstance(tree, unreal.BehaviorTree) else None
        while board:
            keys = board.get_editor_property("keys")
            entry = next((key for key in keys if str(key.get_editor_property("entry_name")) == row["key"]), None)
            if entry:
                kind = entry.get_editor_property("key_type")
                if kind and kind.get_class().get_name() in ("BlackboardKeyType_Bool", "BlackboardKeyType_Object",
                                                           "BlackboardKeyType_Vector"):
                    row["condition"] = {0:"is_set", 1:"is_not_set"}.get(row["operation"], "unknown")
                break
            board = board.get_editor_property("parent")
    return row


def lookup(items, key):
    if key not in items:
        raise ValueError("Unknown node ID in this graph: " + key)
    return items[key]


def point(args):
    return unreal.IntPoint(int(args.get("x", 0)), int(args.get("y", 0)))


def audit(bp):
    issues = []
    total = 0
    for graph in LIB.list_graphs(bp):
        if not graph or not graph.get_class().get_name().startswith("Animation"):
            continue
        path = graph.get_path_name()
        report = json.loads(bridge().audit_graph(graph))
        total += report["nodes"]
        issues.extend(dict(issue, graph=path) for issue in report["issues"])
        for node in nodes(graph).values():
            row = describe(node)
            if row.get("asset") == "None" or row.get("graph") == "None":
                issues.append({"graph":path, "node":row["id"], "reason":"missing_reference"})
            for pin in row["pins"]:
                if pin["pose"] and not pin["links"]:
                    issues.append({"graph":path, "node":row["id"], "reason":"open_pose", "pin":pin["pin"]})
            if row["class"] == "AnimStateNode" and not any(p["links"] for p in row["pins"] if p["input"]):
                issues.append({"graph":path, "node":row["id"], "reason":"no_incoming_state_link"})
    return {"nodes":total, "findings":issues[:100], "truncated":len(issues) > 100}


def animation_graph(name, args):
    bp = project_asset(args["path"], unreal.AnimBlueprint)
    if name == "anim_audit":
        return audit(bp)
    graph = select_graph(bp, args["graph"])
    graph_type = graph.get_class().get_name()
    if not graph_type.startswith("Animation"):
        raise ValueError("Use an animation graph path from bp_graph_index")
    items = nodes(graph)
    if name == "anim_graph":
        return [describe(item) for item in items.values()]
    kind = args.get("kind")
    machine = kind == "state" or name == "anim_transition"
    allowed = ("AnimationStateMachineGraph",) if machine else ("AnimationGraph","AnimationStateGraph")
    if graph_type not in allowed:
        raise ValueError("Expected one of " + str(allowed))
    if name in ("anim_node", "anim_player"):
        source = None
        if name == "anim_player":
            classes = {"linked":unreal.AnimBlueprint, "sequence":unreal.AnimSequence, "blend":unreal.BlendSpace}
            source = project_asset(args["source"], classes[kind])
            if kind == "linked" and (source == bp or not source.generated_class()):
                raise ValueError("Expected another compiled animation blueprint")
        if kind in ("machine", "state"):
            for item in items.values():
                child = describe(item).get("graph", "").rsplit(".", 1)[-1]
                if args["label"].casefold() == child.casefold():
                    raise ValueError("Name already used in this graph")
        return describe(bridge().place_pose(graph, kind, source, args.get("label","None"), point(args)))
    source = lookup(items, args["node"])
    target = lookup(items, args["target"])
    if name == "anim_transition":
        return describe(bridge().connect_state(source, target, args["condition"], args["duration"]))
    if not bridge().connect_pose(source, target, args["input"]):
        raise ValueError("Expected compatible free local pose pins without a cycle")
    return describe(target)


def montage(name, args):
    obj = project_asset(args["path"], unreal.AnimMontage)
    action = {"anim_sections":"read", "anim_section_add":"append", "anim_section_next":"next", "anim_slot":"slot"}
    result = bridge().montage_sections(obj, action[name], args.get("label","None"),
                                       args.get("next","None"), args.get("time", 0))
    if not result:
        raise ValueError("Check section order, unique name, duration, target or registered slot")
    return json.loads(result)


def blend_space(name, args):
    api = bridge()
    clip = None
    if name == "anim_blend_create":
        source = project_asset(args["path"], unreal.AnimSequence)
        dest = args["destination"]
        if ASSETS.does_asset_exist(dest) or not source.get_skeleton():
            raise ValueError("Expected an unused destination and a sequence with a skeleton")
        folder, label = dest.rsplit("/", 1)
        factory = unreal.BlendSpaceFactory1D()
        factory.set_editor_property("target_skeleton", source.get_skeleton())
        blend = unreal.AssetToolsHelpers.get_asset_tools().create_asset(label, folder, unreal.BlendSpace1D, factory)
        if not blend:
            raise RuntimeError("Failed to create BlendSpace")
    else:
        blend = project_asset(args["path"], unreal.BlendSpace1D)
        if name == "anim_blend_sample":
            clip = project_asset(args["source"], unreal.AnimSequence)
    result = api.blend_samples(blend, clip, args.get("axis","None"), args.get("maximum",0), args.get("value",0))
    if not result:
        raise ValueError("Check BlendSpace, axis, clip skeleton, additive mode and sample position")
    return {"path":blend.get_path_name(), **json.loads(result)}


def behavior(name, args):
    tree = project_asset(args["path"], unreal.BehaviorTree)
    items = nodes(tree)
    if name == "ai_graph":
        root = tree.get_editor_property("root_node")
        board = tree.get_editor_property("blackboard_asset")
        return {"root":root.get_class().get_name() if root else None,
                "blackboard":board.get_path_name() if board else None,
                "nodes":[describe(node) for node in items.values()]}
    parent = None
    if name != "ai_composite" or args["parent"] != "root":
        parent = lookup(items, args["parent"])
    kind = {"ai_wait":"wait","ai_move_to":"move_to","ai_custom_node":"custom"}.get(name, args.get("kind"))
    cls = None
    if kind == "custom":
        cls = load_bp(args["source"]).generated_class()
        if not cls:
            raise ValueError("Compile the node Blueprint first")
    return describe(bridge().add_tree_node(tree, parent, kind, args.get("key","None"),
                                           point(args), args.get("seconds",0), cls))


def execute(name, args):
    if name.startswith("ai_"):
        operation = behavior
    elif name.startswith("anim_blend_"):
        operation = blend_space
    elif name.startswith("anim_section") or name == "anim_slot":
        operation = montage
    else:
        operation = animation_graph
    if name in ("anim_graph", "anim_audit", "anim_blend_read", "anim_sections", "ai_graph"):
        return operation(name, args)
    with unreal.ScopedEditorTransaction("AshenMCP " + name):
        return operation(name, args)
