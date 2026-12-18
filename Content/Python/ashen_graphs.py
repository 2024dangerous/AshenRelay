"""K2 graph editing and diagnostics, executed on the editor thread."""
import json
from collections import defaultdict, deque
import unreal
import ashen_commands
from ashen_blueprints import LIB, load_bp


CALLS = {
    "subtract_int": "/Script/Engine.KismetMathLibrary.Subtract_IntInt",
    "multiply_int": "/Script/Engine.KismetMathLibrary.Multiply_IntInt",
    "clamp_int": "/Script/Engine.KismetMathLibrary.Clamp",
    "not_bool": "/Script/Engine.KismetMathLibrary.Not_PreBool",
    "print": "/Script/Engine.KismetSystemLibrary.PrintString",
    "is_valid": "/Script/Engine.KismetSystemLibrary.IsValid",
    "add_int": "/Script/Engine.KismetMathLibrary.Add_IntInt",
    "greater_int": "/Script/Engine.KismetMathLibrary.Greater_IntInt",
}


def pin_info(pin):
    return {"name": str(pin.get_pin_name()), "type": str(pin.get_pin_type_display_string()),
            "value": str(pin.get_pin_value())[:512],
            "links": [[p.get_owning_node().get_name(), str(p.get_pin_name())]
                      for p in pin.list_connected_pins() if p.get_owning_node()]}


def node_info(node):
    pos = node.get_node_pos()
    return {"id": node.get_name(), "title": str(node.get_node_title()), "x": pos.x, "y": pos.y,
            "inputs": [pin_info(p) for p in node.list_input_pins()],
            "outputs": [pin_info(p) for p in node.list_output_pins()]}


def select_graph(bp, selector):
    matches = [g for g in LIB.list_graphs(bp) if g and selector in (g.get_name(), g.get_path_name())]
    if len(matches) != 1:
        raise ValueError("Expected one graph. Use the exact path from bp_graph_index.")
    return matches[0]


def native_bridge():
    bridge = getattr(unreal, "AshenBridgeLibrary", None)
    if not bridge or not hasattr(bridge, "list_graph_functions"):
        raise RuntimeError("Requires AshenMCPBridge beta 2. Check bridge_status and rebuild the Editor plugin.")
    return bridge


def resolve_type(path):
    if path == "self":
        return None
    if path.startswith("/Script/"):
        obj = unreal.load_object(None, path)
    else:
        obj = unreal.EditorAssetLibrary.load_asset(path)
        if obj and obj.get_path_name().split(".")[0] != path:
            raise ValueError("Expected an exact project asset path")
    if isinstance(obj, unreal.Blueprint):
        obj = obj.generated_class()
    if not obj:
        raise ValueError("Unknown type " + path)
    return obj


def native_node(graph, args):
    kind = args.get("kind", "call")
    target = resolve_type(args.get("owner", args.get("type_path", "self")))
    position = unreal.IntPoint(int(args["x"]), int(args["y"]))
    node = native_bridge().add_k2_node(graph, kind, target, args.get("member", "None"), position)
    if not node:
        raise ValueError("UE rejected the type, function or graph for " + kind)
    return node_info(node)


def add_node(editor, bp, args):
    kind = args["kind"]
    member = args.get("member")
    if kind in CALLS:
        node = editor.add_call_function_node(CALLS[kind])
    elif kind == "event":
        if editor.get_graph().get_name() != "EventGraph":
            raise ValueError("Custom events require the EventGraph")
        # FindEventNode logs a warning for every successful (unused) name.
        read_event = getattr(getattr(unreal, "AshenBridgeLibrary", None), "read_event_replication", None)
        if read_event:
            names = [*LIB.list_graph_names(bp), *LIB.list_member_variable_names(bp, True)]
            for item in editor.list_all_nodes():
                if item and item.get_class().get_name() == "K2Node_CustomEvent":
                    names.append(json.loads(read_event(item))["event"])
            if member.casefold() in {str(key).casefold() for key in names}:
                raise ValueError("Event or member name already in use")
        elif editor.find_event_node(member):
            raise ValueError("Use a unique event in EventGraph")
        node = editor.add_custom_event_node(member)
    elif kind == "handler":
        if editor.get_graph().get_name() != "EventGraph" or member not in map(str, LIB.list_event_dispatchers(bp)):
            raise ValueError("Expected a local dispatcher and EventGraph")
        node = editor.add_dispatcher_event_node(member)
    elif kind in ("get_local", "set_local"):
        if member not in editor.list_local_variable_names():
            raise ValueError("Unknown function-local variable")
        node = (editor.add_get_local_variable_node(member) if kind == "get_local"
                else editor.add_set_local_variable_node(member))
    elif kind == "branch":
        node = editor.add_branch_node()
    elif kind == "return":
        if not editor.find_graph_entry_pin().is_valid():
            raise ValueError("Requires a function graph")
        node = editor.add_return_node()
    else:
        if member not in LIB.list_member_variable_names(bp, False):
            raise ValueError("Use a Blueprint-local variable from bp_inspect")
        if kind == "get":
            node = editor.add_get_member_variable_node(member)
        else:
            node = editor.add_set_member_variable_node(member)
    if not node:
        raise RuntimeError("Node creation failed")
    return node


def replication(node, args):
    bridge = native_bridge()
    old = bridge.read_event_replication(node)
    if not old:
        raise ValueError("Expected a custom event node")
    if "mode" not in args:
        return json.loads(old)
    if not bridge.set_event_replication(node, args["mode"], args["reliable"]):
        raise ValueError("Only locally defined Actor or ActorComponent events can change replication")
    current = json.loads(bridge.read_event_replication(node))
    if current["mode"] != args["mode"] or current["reliable"] != args["reliable"]:
        raise RuntimeError("RPC settings did not match after update. Inspect or undo the change.")
    return {"before":json.loads(old), "after":current}


def variable_replication(bp, args):
    member = args["member"]
    if (member not in LIB.list_member_variable_names(bp, False)
            or member in map(str, LIB.list_event_dispatchers(bp))):
        raise ValueError("Expected a variable declared in this Blueprint")
    if not isinstance(unreal.get_default_object(bp.generated_class()), (unreal.Actor, unreal.ActorComponent)):
        raise ValueError("Replication requires an Actor or ActorComponent")
    enum = unreal.BlueprintVariableReplication
    modes = {"none":enum.NONE, "replicated":enum.REPLICATED, "rep_notify":enum.REP_NOTIFY}
    current = LIB.get_blueprint_variable_replication(bp, member)
    before = next(key for key, value in modes.items() if value == current)
    mode = args.get("mode", before)
    if mode != before:
        bp.modify()
        LIB.set_blueprint_variable_replication(bp, member, modes[mode])
        if LIB.get_blueprint_variable_replication(bp, member) != modes[mode]:
            raise RuntimeError("Replication failed to update. Inspect the Blueprint.")
    return {"member":member, "before":before, "mode":mode}


def layout(nodes, anchor, preview):
    # Work only on the anchor's connected component. Reject cycles before moving any node.
    incoming = defaultdict(set)
    outgoing = defaultdict(set)
    exec_parent = {}
    for key, node in nodes.items():
        branch = 0
        for pin in node.list_output_pins():
            for peer in pin.list_connected_pins():
                target = peer.get_owning_node()
                if target and target.get_name() in nodes:
                    incoming[target.get_name()].add(key)
                    outgoing[key].add(target.get_name())
                    if str(peer.get_pin_name()) == "execute":
                        exec_parent[target.get_name()] = (key, branch)
                        branch += 1
    connected = {anchor}
    pending = [anchor]
    while pending:
        key = pending.pop()
        neighbors = (incoming[key] | outgoing[key]) - connected
        connected.update(neighbors)
        pending.extend(neighbors)
    if len(connected) > 250:
        raise ValueError("Layout limited to 250 connected nodes")

    remaining = {key:len(incoming[key]) for key in connected}
    ready = deque(sorted(key for key in connected if not remaining[key]))
    depth = defaultdict(int)
    layers = defaultdict(list)
    while ready:
        key = ready.popleft()
        layers[depth[key]].append(key)
        for target in sorted(outgoing[key]):
            depth[target] = max(depth[target], depth[key] + 1)
            remaining[target] -= 1
            if not remaining[target]:
                ready.append(target)
    if sum(map(len, layers.values())) != len(connected):
        raise ValueError("Layout requires an acyclic component")

    origin = nodes[anchor].get_node_pos()
    obstacles = []
    for key in nodes.keys() - connected:
        node = nodes[key]
        pos = node.get_node_pos()
        obstacles.append((pos.x, pos.y, pos.y + node_height(node)))
    obstacles.sort(key=lambda item: item[1])
    changes = []
    rows = {}

    def ideal_y(key):
        if key == anchor:
            return origin.y
        if key in exec_parent:
            parent, branch = exec_parent[key]
            return rows[parent] + 240 * branch
        if incoming[key]:
            return max(rows[parent] for parent in incoming[key])
        return nodes[key].get_node_pos().y

    for column, keys in sorted(layers.items()):
        x = origin.x + (column - depth[anchor]) * 400
        y = origin.y
        keys.sort(key=lambda key: (key != anchor, ideal_y(key), key))
        for key in keys:
            node = nodes[key]
            previous = node.get_node_pos()
            height = node_height(node)
            if key != anchor:
                y = max(y, ideal_y(key))
                for other_x, top, bottom in obstacles:
                    if abs(x - other_x) < 360 and y < bottom and y + height > top:
                        y = bottom
            if previous.x != x or previous.y != y:
                changes.append({"node":key, "x":x, "y":y})
            rows[key] = y
            y += height
    if not preview:
        for item in changes:
            node = nodes[item["node"]]
            node.modify()
            node.set_node_pos(unreal.IntPoint(item["x"], item["y"]))
    return {"preview":preview, "connected":len(connected), "changes":changes}


def node_height(node):
    return 144 + 32 * max(len(node.list_input_pins()), len(node.list_output_pins()))


def resize_node(editor, node, remove_pin=None):
    kind = node.get_class().get_name()
    if kind not in ("K2Node_ExecutionSequence", "K2Node_SwitchInteger", "K2Node_MakeArray"):
        raise ValueError("Expected Sequence, Switch on Int or Make Array")
    if remove_pin is None:
        if not editor.add_node_pin(node):
            raise ValueError("Node refused an additional pin")
    else:
        pins = node.list_input_pins() if kind == "K2Node_MakeArray" else node.list_output_pins()
        if (not pins or str(pins[-1].get_pin_name()) != remove_pin or remove_pin == "Default"
                or pins[-1].list_connected_pins()):
            raise ValueError("Expected the final, unconnected dynamic pin")
        if not editor.remove_node_pin(node, pins[-1]):
            raise ValueError("UE requires this pin")
    return node_info(node)


def rename_function(bp, graph, member):
    old = graph.get_name()
    if (graph.get_outer() != bp or graph.get_class().get_name() != "EdGraph"
            or old == "UserConstructionScript" or old.casefold().startswith("onrep_")
            or old in map(str, LIB.list_event_dispatchers(bp))):
        raise ValueError("Expected a local function, excluding construction, delegate and RepNotify graphs")
    parent = LIB.get_blueprint_parent_class(bp)
    if parent and unreal.find_object(parent, old):
        raise ValueError("Cannot rename an override")
    if old != member:
        names = [*LIB.list_graph_names(bp), *LIB.list_member_variable_names(bp, True)]
        if member.casefold() in {str(n).casefold() for n in names} or member.casefold() == "none":
            raise ValueError("Member name already in use or reserved")
        LIB.rename_graph(graph, member)
        if graph.get_name() == old:
            raise RuntimeError("Unreal rejected the new function name")
    return {"before":old, "after":graph.get_name(), "graph":graph.get_path_name()}


def execute(name, args):
    bp = load_bp(args["path"])
    if name == "bp_dispatcher":
        if not LIB.add_event_dispatcher(bp, args["member"]):
            raise ValueError("Cannot create dispatcher")
        return [str(n) for n in LIB.list_event_dispatchers(bp)]
    if name == "bp_variable_replication":
        return variable_replication(bp, args)
    graph = select_graph(bp, args["graph"])
    if name == "bp_functions":
        owner = resolve_type(args["owner"])
        data = native_bridge().list_graph_functions(graph, owner, args.get("search", ""), args.get("offset", 0))
        if not data:
            raise ValueError("Expected an editable K2 event or function graph")
        result = json.loads(data)
        for item in result["functions"]:
            item["declared_by"] = item["owner"]
            item["owner"] = args["owner"]
        return result
    if name in ("bp_typed_node", "bp_call") or (name == "bp_node" and args["kind"] in (
            *ashen_commands.FLOW_KINDS, "bind", "unbind", "broadcast")):
        return native_node(graph, args)
    editor = unreal.BlueprintGraphEditor.get_graph_editor(graph)
    if not editor or not editor.get_graph():
        raise ValueError("Unknown graph")
    nodes = {node.get_name(): node for node in editor.list_all_nodes() if node}
    if "node" in args and args["node"] not in nodes:
        raise ValueError("Unknown node. Check bp_graph for current IDs.")
    if name == "bp_layout":
        return layout(nodes, args["node"], args["preview"])
    if name == "bp_rpc":
        return replication(nodes[args["node"]], args)
    if name in ("bp_add_pin", "bp_remove_pin"):
        return resize_node(editor, nodes[args["node"]], args.get("pin"))
    if name == "bp_graph":
        start = args.get("offset", 0)
        return {"total": len(nodes), "nodes": [node_info(n) for n in list(nodes.values())[start:start+40]]}
    is_function = any(n.get_class().get_name() == "K2Node_FunctionEntry" for n in nodes.values())
    if name == "bp_rename_function":
        if not is_function:
            raise ValueError("Expected a function graph")
        return rename_function(bp, graph, args["member"])
    if name == "bp_diagnostics":
        return {"errors": [n.get_name() for n in editor.list_nodes_with_errors()],
                "warnings": [n.get_name() for n in editor.list_nodes_with_warnings()],
                "comments": [str(LIB.get_comment_text(n)) for n in editor.list_comment_nodes()],
                "locals": list(editor.list_local_variable_names()) if is_function else []}
    if name == "bp_comment":
        comment = editor.add_comment_to_nodes(args["text"], [nodes[args["node"]]], 48)
        if not comment:
            raise RuntimeError("Comment creation failed")
        return comment.get_name()
    if name == "bp_remove_node":
        node = nodes[args["node"]]
        if node.get_class().get_name() not in ("K2Node_CallFunction", "K2Node_PromotableOperator",
                "K2Node_VariableGet", "K2Node_VariableSet", "K2Node_IfThenElse", "K2Node_ExecutionSequence",
                "K2Node_DynamicCast", "K2Node_SwitchInteger", "K2Node_SwitchEnum", "K2Node_MakeArray",
                "K2Node_MakeStruct", "K2Node_BreakStruct", "K2Node_AddDelegate", "K2Node_RemoveDelegate",
                "K2Node_CallDelegate"):
            raise ValueError("Protected node")
        if any(pin.list_connected_pins() for pin in [*node.list_input_pins(), *node.list_output_pins()]):
            raise ValueError("Disconnect node first")
        editor.remove_nodes([node])
        return {"removed":args["node"]}
    if name in ("bp_parameter", "bp_output", "bp_local"):
        if not is_function or graph.get_name() == "UserConstructionScript":
            raise ValueError("Requires a function graph")
        member = args["member"]
        existing = {str(n).casefold() for n in editor.list_local_variable_names()}
        for node in nodes.values():
            if node.get_class().get_name() in ("K2Node_FunctionEntry", "K2Node_FunctionResult"):
                existing.update(str(p.get_pin_name()).casefold() for p in node.list_all_pins())
        if member.casefold() in existing:
            raise ValueError("Duplicate parameter or local")
        pin_type = LIB.get_basic_type_by_name(args["kind"])
        if name == "bp_output":
            result = editor.add_graph_output_parameter(member, pin_type)
            if not result:
                raise RuntimeError("Output creation failed")
            return node_info(result)
        if name == "bp_local":
            if not editor.add_local_variable(member, pin_type, ""):
                raise RuntimeError("Local creation failed")
            return list(editor.list_local_variable_names())
        pin = editor.add_graph_input_parameter(args["member"], LIB.get_basic_type_by_name(args["kind"]))
        if not pin.is_valid():
            raise ValueError("Could not add parameter")
        return pin_info(pin)
    if name == "bp_node":
        node = add_node(editor, bp, args)
    else:
        node = nodes[args["node"]]
    if name in ("bp_node", "bp_move_node"):
        node.modify()
        node.set_node_pos(unreal.IntPoint(int(args["x"]), int(args["y"])))
        return node_info(node)
    target = nodes[args["target"]] if "target" in args else node
    dest = target.find_input_pin(args["input"])
    if not dest.is_valid():
        raise ValueError("Unknown input pin")
    if name == "bp_pin":
        if dest.list_connected_pins() or not dest.set_pin_value(args["literal"]):
            raise ValueError("Linked input or invalid literal")
        return pin_info(dest)
    source = node.find_output_pin(args["output"])
    if not source.is_valid() or node == target:
        raise ValueError("Invalid output or self-link")
    linked = any(p.is_same_native_pin(dest) for p in source.list_connected_pins())
    if name == "bp_link" and not linked:
        if dest.list_connected_pins():
            raise ValueError("Occupied pin. Disconnect explicitly first")
        if source.list_connected_pins():
            check = getattr(getattr(unreal, "AshenBridgeLibrary", None), "can_share_output", None)
            if not check or not check(node, args["output"], target, args["input"]):
                raise ValueError("Output cannot be shared without rewiring")
        if not source.try_create_connection(dest):
            raise ValueError("Incompatible pins")
    elif name == "bp_unlink" and linked:
        source.break_single_pin_link(dest)
    return pin_info(source)


def graph_audit(name, args):
    bridge = getattr(unreal, "AshenBridgeLibrary", None)
    native = callable(getattr(bridge, "audit_graph", None))
    if name == "bridge_status":
        return {"backend": "native" if native else "python",
                "native_methods": [n for n in dir(bridge) if n.startswith(("add_k", "audit_", "can_share_",
                                  "list_graph_", "read_event_", "set_event_", "place_pose", "connect_pose",
                                  "connect_state", "editor_nodes", "describe_editor_node", "montage_sections",
                                  "blend_samples", "add_tree_node", "add_widget_control", "expose_widget",
                                  "widget_events", "widget_node", "niagara_edit", "material_status",
                                  "manage_tags", "configure_effect", "edit_state_tree", "query_grid"))] if native else [],
                "checks": (["node_guids", "orphaned_pins", "link_symmetry", "pin_direction"]
                           if native else ["k2_compiler_diagnostics", "k2_link_counts"])}
    bp = load_bp(args["path"])
    if name == "bp_graph_index":
        return [{"name":g.get_name(), "graph":g.get_path_name(), "class":g.get_class().get_name()}
                for g in LIB.list_graphs(bp) if g]
    graph = select_graph(bp, args["graph"])
    if native:
        result = bridge.audit_graph(graph)
        if not result:
            raise RuntimeError("Native audit failed")
        return json.loads(result)
    editor = unreal.BlueprintGraphEditor.get_graph_editor(graph)
    if not editor:
        raise ValueError("No Python graph editor available for this graph")
    nodes = [n for n in editor.list_all_nodes() if n]
    outputs = [pin for node in nodes for pin in node.list_output_pins()]
    issues = [{"reason":reason, "node":node.get_name()}
              for reason, items in (("compiler_error", editor.list_nodes_with_errors()),
                                    ("compiler_warning", editor.list_nodes_with_warnings()))
              for node in items if node]
    return {"backend":"python", "graph":graph.get_path_name(), "nodes":len(nodes),
            "output_pins":len(outputs), "links":sum(len(p.list_connected_pins()) for p in outputs),
            "issue_count":len(issues), "issues":issues[:100],
            "coverage":"K2 nodes and existing compiler messages only. Native GUID and pin checks unavailable."}


