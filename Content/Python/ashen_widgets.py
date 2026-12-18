"""Widget designer and event graph operations for AshenMCP."""
import json
import unreal
from ashen_blueprints import ASSETS, LIB, project_asset
from ashen_graphs import node_info, select_graph


def bridge():
    api = getattr(unreal, "AshenBridgeLibrary", None)
    if not api or not hasattr(api, "widget_events"):
        raise RuntimeError("Requires AshenMCPBridge 2.0 beta 5. Check bridge_status.")
    return api


def controls(tree):
    return [w for w in unreal.ObjectIterator(unreal.Widget) if w.get_outer() == tree]


def create(path):
    api = bridge()
    if ASSETS.does_asset_exist(path):
        raise ValueError("Destination exists")
    folder, label = path.rsplit("/", 1)
    factory = unreal.WidgetBlueprintFactory()
    factory.set_editor_property("parent_class", unreal.UserWidget.static_class())
    bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(label, folder, unreal.WidgetBlueprint, factory)
    if not bp:
        raise RuntimeError("Could not create Widget Blueprint")
    tree = unreal.find_object(bp, "WidgetTree")
    root = next((w for w in controls(tree) if not w.get_parent()), None)
    if not root:
        root = api.add_widget_control(bp, unreal.CanvasPanel.static_class(), "HUDRoot", "None")
    if not root or not LIB.compile_blueprint(bp):
        raise RuntimeError("Widget created but root or compilation failed. Inspect " + path)
    return {"path":path, "root":root.get_name(), "class":root.get_class().get_name()}


def events(bp, widget):
    details = bridge().widget_events(bp, widget.get_name())
    if not details:
        raise ValueError("Control is not in the local designer tree")
    return json.loads(details)


def graph_action(name, bp, widget, args):
    details = events(bp, widget)
    if name == "ui_expose":
        if not bridge().expose_widget(bp, widget.get_name()):
            raise RuntimeError("Cannot expose this control")
        return events(bp, widget)
    graph = select_graph(bp, args["graph"])
    event = args.get("event", "None")
    if name == "ui_bind" and event not in details["events"]:
        raise ValueError("Choose an assignable delegate from ui_events")
    if not details["variable"]:
        raise ValueError("Enable Is Variable with ui_expose first")
    pos = unreal.IntPoint(int(args["x"]), int(args["y"]))
    node = bridge().widget_node(graph, widget.get_name(), event, pos)
    if not node:
        raise ValueError("Check graph type, existing event location and compiled widget variable")
    result = node_info(node)
    if name == "ui_bind":
        result["reused"] = bool(details["events"][event])
    return result


def audit(bp, tree):
    findings = []
    bindings = []
    graphs = {}
    widgets = controls(tree)
    for widget in widgets:
        label = widget.get_name()
        data = bridge().widget_events(bp, label)
        if not data:
            findings.append({"widget":label, "reason":"detached"})
            continue
        info = json.loads(data)
        if not info["registered"]:
            findings.append({"widget":label, "reason":"unregistered"})
        for event, binding in info["events"].items():
            if not binding:
                continue
            binding.update(widget=label, event=event)
            bindings.append(binding)
            path = binding["graph"]
            if path not in graphs:
                graph = select_graph(bp, path)
                graphs[path] = {n.get_name():n for n in bridge().editor_nodes(graph)}
            node = graphs[path].get(binding["node"])
            if not node or not any(str(pin.get_pin_name()) == "then" and pin.list_connected_pins()
                                   for pin in node.list_output_pins()):
                findings.append({"widget":label, "event":event, "reason":"unwired_event"})
    for graph in LIB.list_graphs(bp):
        if graph and graph.get_class().get_name() == "EdGraph":
            editor = unreal.BlueprintGraphEditor.get_graph_editor(graph)
            if editor:
                for key, items in (("error",editor.list_nodes_with_errors()), ("warning",editor.list_nodes_with_warnings())):
                    findings.extend({"graph":graph.get_name(), "reason":key, "node":n.get_name()} for n in items if n)
    return {"widgets":len(widgets), "bindings":bindings, "findings":findings}


def margin(args):
    return unreal.Margin(*[float(args[side]) for side in ("left","top","right","bottom")])


def edit_slot(bp, widget, name, args):
    parent = widget.get_parent()
    layout = unreal.WidgetLayoutLibrary
    if name in ("ui_canvas", "ui_layout") and isinstance(parent, unreal.CanvasPanel):
        slot = layout.slot_as_canvas_slot(widget)
        if name == "ui_layout":
            if min(args["width"], args["height"]) <= 0:
                raise ValueError("Expected positive size")
            bp.modify()
            slot.modify()
            slot.set_position(unreal.Vector2D(args["x"], args["y"]))
            slot.set_size(unreal.Vector2D(args["width"], args["height"]))
        else:
            anchors = unreal.Anchors(minimum=unreal.Vector2D(args["min_x"], args["min_y"]),
                                     maximum=unreal.Vector2D(args["max_x"], args["max_y"]))
            offsets = margin(args)
            bp.modify()
            slot.modify()
            slot.set_anchors(anchors)
            slot.set_alignment(unreal.Vector2D(args["pivot_x"], args["pivot_y"]))
            slot.set_offsets(offsets)
            slot.set_auto_size(args["auto_size"])
            slot.set_z_order(args["z_order"])
    elif name == "ui_panel_slot":
        slots = {unreal.VerticalBox:layout.slot_as_vertical_box_slot,
                 unreal.HorizontalBox:layout.slot_as_horizontal_box_slot, unreal.Overlay:layout.slot_as_overlay_slot}
        slot = next((get(widget) for kind,get in slots.items() if isinstance(parent,kind)), None)
        if not slot:
            raise ValueError("Expected an Overlay, VerticalBox or HorizontalBox child")
        horizontal = getattr(unreal.HorizontalAlignment, "H_ALIGN_" + args["horizontal"].upper())
        vertical = getattr(unreal.VerticalAlignment, "V_ALIGN_" + args["vertical"].upper())
        padding = margin(args)
        bp.modify()
        slot.modify()
        slot.set_padding(padding)
        slot.set_horizontal_alignment(horizontal)
        slot.set_vertical_alignment(vertical)
    elif name == "ui_grid" and isinstance(parent, unreal.UniformGridPanel):
        slot = layout.slot_as_uniform_grid_slot(widget)
        for sibling in parent.get_all_children():
            other = layout.slot_as_uniform_grid_slot(sibling)
            if sibling != widget and (other.get_editor_property("row"),other.get_editor_property("column")) == (args["row"],args["column"]):
                raise ValueError("Cell already occupied")
        bp.modify()
        slot.modify()
        slot.set_row(args["row"])
        slot.set_column(args["column"])
    else:
        raise ValueError("Incompatible parent for this layout")
    return widget_info(widget)


def edit_control(bp, widget, name, args):
    if name == "ui_display":
        visibility = {"Visible":"VISIBLE","Hidden":"HIDDEN","Collapsed":"COLLAPSED",
                      "HitTestInvisible":"HIT_TEST_INVISIBLE","SelfHitTestInvisible":"SELF_HIT_TEST_INVISIBLE"}
        values = {"visibility":getattr(unreal.SlateVisibility, visibility[args["visibility"]]),
                  "is_enabled":args["enabled"], "render_opacity":float(args["opacity"])}
    elif name == "ui_font" and isinstance(widget, unreal.TextBlock):
        font = widget.get_editor_property("font").copy()
        font.set_editor_property("size",args["size"])
        values = {"font":font, "justification":getattr(unreal.TextJustify,args["justify"].upper())}
    elif name == "ui_text" and isinstance(widget, unreal.TextBlock):
        values = {"text":unreal.Text(args["text"])}
    elif name == "ui_progress" and isinstance(widget, unreal.ProgressBar) and 0 <= args["value"] <= 1:
        values = {"percent":float(args["value"])}
    elif name == "ui_color":
        color = unreal.LinearColor(*[args[k] for k in "rgba"])
        if isinstance(widget, unreal.TextBlock):
            values = {"color_and_opacity":unreal.SlateColor(specified_color=color)}
        elif isinstance(widget, unreal.Image):
            values = {"color_and_opacity":color}
        elif isinstance(widget, unreal.Border):
            values = {"brush_color":color}
        elif isinstance(widget, unreal.Button):
            values = {"background_color":color}
        elif isinstance(widget, unreal.ProgressBar):
            values = {"fill_color_and_opacity":color}
        else:
            raise ValueError("Unsupported color target")
    elif name == "ui_image" and isinstance(widget, unreal.Image):
        texture = project_asset(args["texture"], unreal.Texture2D)
        bp.modify()
        widget.modify()
        widget.set_brush_from_texture(texture, False)
        return widget_info(widget)
    elif name == "ui_size" and isinstance(widget, unreal.SizeBox):
        if min(args["width"],args["height"]) <= 0:
            raise ValueError("Expected positive size")
        bp.modify()
        widget.modify()
        widget.set_width_override(args["width"])
        widget.set_height_override(args["height"])
        return widget_info(widget)
    elif name == "ui_check" and isinstance(widget, unreal.CheckBox):
        values = {"checked_state":unreal.CheckBoxState.CHECKED if args["checked"] else unreal.CheckBoxState.UNCHECKED}
    elif name == "ui_slider" and isinstance(widget, unreal.Slider):
        if not widget.get_editor_property("min_value") <= args["value"] <= widget.get_editor_property("max_value"):
            raise ValueError("Value outside slider range")
        values = {"value":float(args["value"])}
    else:
        raise ValueError("Incompatible widget or value")
    previous = {key:widget.get_editor_property(key) for key in values}
    bp.modify()
    widget.modify()
    applied = []
    try:
        for key,value in values.items():
            widget.set_editor_property(key, value)
            applied.append(key)
    except Exception:
        for key in reversed(applied):
            widget.set_editor_property(key, previous[key])
        raise
    return widget_info(widget)


def widget_info(widget):
    parent = widget.get_parent()
    info = {"class": widget.get_class().get_name(), "parent": parent.get_name() if parent else None}
    info.update(enabled=widget.get_editor_property("is_enabled"), opacity=widget.get_editor_property("render_opacity"),
                visibility=str(widget.get_editor_property("visibility")))
    if isinstance(widget, unreal.TextBlock):
        info["size"] = widget.get_editor_property("font").get_editor_property("size")
        info["justify"] = str(widget.get_editor_property("justification"))
        info["text"] = str(widget.get_editor_property("text"))
        tint = widget.get_editor_property("color_and_opacity").get_editor_property("specified_color")
    elif isinstance(widget, unreal.ProgressBar):
        info["value"] = widget.get_editor_property("percent")
        tint = widget.get_editor_property("fill_color_and_opacity")
    elif isinstance(widget, unreal.Image):
        tint = widget.get_editor_property("color_and_opacity")
        resource = widget.get_editor_property("brush").get_editor_property("resource_object")
        info["texture"] = resource.get_path_name() if resource else None
    elif isinstance(widget, unreal.Border):
        tint = widget.get_editor_property("brush_color")
    elif isinstance(widget, unreal.Button):
        tint = widget.get_editor_property("background_color")
    else:
        tint = None
    if isinstance(widget, unreal.CheckBox):
        info["checked"] = str(widget.get_editor_property("checked_state"))
    elif isinstance(widget, unreal.Slider):
        info["value"] = widget.get_editor_property("value")
    elif isinstance(widget, unreal.SizeBox):
        info["size"] = [widget.get_editor_property(k) for k in ("width_override","height_override")]
    if tint is not None:
        info["color"] = [tint.r, tint.g, tint.b, tint.a]
    if isinstance(parent, unreal.CanvasPanel):
        slot = unreal.WidgetLayoutLibrary.slot_as_canvas_slot(widget)
        pos, size = slot.get_position(), slot.get_size()
        info["layout"] = [pos.x, pos.y, size.x, size.y]
        anchor, pivot = slot.get_anchors(), slot.get_alignment()
        info["anchors"] = [anchor.minimum.x, anchor.minimum.y, anchor.maximum.x, anchor.maximum.y]
        info["pivot"] = [pivot.x, pivot.y]
        info.update(z_order=slot.get_z_order(), auto_size=slot.get_auto_size())
    elif isinstance(parent, unreal.UniformGridPanel):
        slot = unreal.WidgetLayoutLibrary.slot_as_uniform_grid_slot(widget)
        info.update(row=slot.get_editor_property("row"), column=slot.get_editor_property("column"))
    elif isinstance(parent, (unreal.Overlay, unreal.VerticalBox, unreal.HorizontalBox)):
        layout = unreal.WidgetLayoutLibrary
        if isinstance(parent, unreal.Overlay):
            slot = layout.slot_as_overlay_slot(widget)
        elif isinstance(parent, unreal.VerticalBox):
            slot = layout.slot_as_vertical_box_slot(widget)
        else:
            slot = layout.slot_as_horizontal_box_slot(widget)
        pad = slot.get_editor_property("padding")
        info.update(padding=[pad.left,pad.top,pad.right,pad.bottom],
                    horizontal=str(slot.get_editor_property("horizontal_alignment")),
                    vertical=str(slot.get_editor_property("vertical_alignment")))
    return info


def execute(name, args):
    if name == "ui_new":
        return create(args["path"])
    bp = project_asset(args["path"], unreal.WidgetBlueprint)
    tree = unreal.find_object(bp, "WidgetTree")
    if not isinstance(tree, unreal.WidgetTree):
        raise ValueError("No local widget tree")
    if name == "ui_inspect":
        return {w.get_name():widget_info(w) for w in controls(tree)}
    if name == "ui_audit":
        return audit(bp, tree)
    widget = unreal.find_object(tree, args["widget"])
    if name == "ui_events":
        if not isinstance(widget, unreal.Widget) or widget.get_outer() != tree:
            raise ValueError("Unknown local widget")
        return events(bp, widget)
    with unreal.ScopedEditorTransaction("AshenMCP " + name):
        if name == "ui_add":
            parent = unreal.find_object(tree, args["parent"])
            if not isinstance(parent, unreal.PanelWidget) or parent.get_outer() != tree or widget:
                raise ValueError("Expected local panel and unused widget name")
            if isinstance(parent, unreal.ContentWidget) and parent.get_children_count():
                raise ValueError("Single child panel already occupied")
            if hasattr(getattr(unreal, "AshenBridgeLibrary", None), "add_widget_control"):
                added = bridge().add_widget_control(bp, getattr(unreal, args["kind"]).static_class(),
                                                    args["widget"], args["parent"])
                if not added:
                    raise ValueError("Panel rejected widget or name is reserved")
                return added.get_name()
            bp.modify()
            tree.modify()
            parent.modify()
            widget = getattr(unreal, args["kind"])(outer=tree, name=args["widget"])
            if not parent.add_child(widget):
                raise RuntimeError("Panel refused widget")
            return widget.get_name()
        if not isinstance(widget, unreal.Widget) or widget.get_outer() != tree:
            raise ValueError("Unknown local widget")
        if name in ("ui_expose", "ui_bind", "ui_get"):
            return graph_action(name, bp, widget, args)
        if name in ("ui_layout", "ui_canvas", "ui_panel_slot", "ui_grid"):
            return edit_slot(bp, widget, name, args)
        return edit_control(bp, widget, name, args)
