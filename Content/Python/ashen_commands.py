"""Additional editor commands and their MCP input schemas."""
import math
import re

TEXT = {"type": "string", "minLength": 1, "maxLength": 512}
NAME = {"type": "string", "pattern": r"^[A-Za-z_][A-Za-z0-9_]{0,79}$"}
PATH = {**TEXT, "pattern": r"^/Game/(?:[\w-]+/)*[\w-]+$"}
NUM = {"type": "number", "minimum": -10000000, "maximum": 10000000}
POINT = {"x": NUM, "y": NUM}
XYZ = {**POINT, "z": NUM}
GRAPH = {"path": PATH, "graph": TEXT}
NODE = {**GRAPH, "node": TEXT}
LINK = {**NODE, "output": TEXT, "target": TEXT, "input": TEXT}
ACTOR = {"actor": TEXT}
MEMBER_KINDS = ("get", "set", "event", "get_local", "set_local", "bind", "unbind", "broadcast", "handler")
FLOW_KINDS = ("sequence", "switch_int", "make_array")
KINDS = [*MEMBER_KINDS, *FLOW_KINDS, "branch", "print", "return", "is_valid", "add_int", "greater_int",
         "subtract_int", "multiply_int", "clamp_int", "not_bool"]
TYPED = {**GRAPH, "member":TEXT, "kind":{"type":"string","enum":["bool","int","real","string","name"]}}
ASSET = {"path": PATH}
COLOR = {channel: NUM for channel in "rgba"}
PARAM = {**ASSET, "member": TEXT}
WIDGET = {**ASSET, "widget": TEXT}
COPY = {**ASSET, "destination": PATH}
WIDGET_KINDS = ["Overlay", "VerticalBox", "HorizontalBox", "CanvasPanel", "TextBlock",
                "Button", "Image", "ProgressBar", "Border", "SizeBox", "Spacer", "CheckBox",
                "Slider", "ScrollBox", "ScaleBox", "EditableTextBox", "WidgetSwitcher", "UniformGridPanel"]
UNIT = {"type":"number", "minimum":0, "maximum":1}
MARGIN = {side:NUM for side in ("left","top","right","bottom")}
PLACEMENT = {**WIDGET, **GRAPH, **POINT}
AI_KEYS = ["Bool", "Int", "Float", "String", "Name", "Vector", "Rotator", "Object"]
BOOL = {"type":"boolean"}
INPUT_VALUE = {"type":"string","enum":["Boolean","Axis1D","Axis2D","Axis3D"]}
INPUT_ACCUMULATION = {"type":"string","enum":["highest","cumulative"]}
INPUT_SETTINGS = {**ASSET,"value_type":INPUT_VALUE,"consume":BOOL,"paused":BOOL,"accumulation":INPUT_ACCUMULATION}
INPUT_MAPPING = {**ASSET,"action":PATH,"key":TEXT}
RULE_INDEX = {"type":"integer","minimum":0,"maximum":1023}
RULE_KIND = {"type":"string","enum":["triggers","modifiers"]}
TYPE_PATH = {**TEXT, "pattern": r"^(/Game/(?:[\w-]+/)*[\w-]+|/Script/(?:Engine|CoreUObject|AIModule|UMG|AshenRelay)\.\w+)$"}
CLASS_PATH = {"type":"string", "pattern": r"^(/Game/(?:[\w-]+/)*[\w-]+|/Script/[A-Za-z_]\w*\.[A-Za-z_]\w*)$"}
OWNER = {**TEXT, "description": "self, a project Blueprint path, or a gameplay class like /Script/Engine.KismetMathLibrary"}
RPC_MODE = {"type":"string", "enum":["local", "server", "client", "multicast"]}
VARIABLE_MODE = {"type":"string", "enum":["none", "replicated", "rep_notify"]}
IDENTIFIER = {**TEXT, "pattern":r"^[A-Za-z_][A-Za-z0-9_]{0,79}$"}
TREE_PARENT = {**ASSET, "parent":TEXT}
TREE_POINT = {**TREE_PARENT, **POINT}
POSE_POINT = {**GRAPH, **POINT}
SPECIAL_GRAPH_COMMANDS = {
    "anim_graph": ("Read animation or state machine nodes, pins, child graphs and links. Use bp_graph_index for paths.", GRAPH),
    "anim_audit": ("Inspect Anim Blueprint graphs for missing references, disconnected poses and structural issues.", ASSET),
    "anim_node": ("Place a machine, state or registered skeleton slot by name. First state connects to Entry.",
                  {**POSE_POINT,"kind":{"type":"string","enum":["machine","state","slot"]},"label":IDENTIFIER}),
    "anim_player": ("Place a sequence, BlendSpace or linked Anim Blueprint with the same skeleton.",
                    {**POSE_POINT,"kind":{"type":"string","enum":["sequence","blend","linked"]},"source":PATH}),
    "anim_link": ("Connect a free local pose to a free pose input. Use IDs and input name from anim_graph.",
                  {**NODE,"target":TEXT,"input":TEXT}),
    "anim_transition": ("Add a directional state transition using an existing bool variable or None for automatic remaining-time rule.",
                        {**NODE,"target":TEXT,"condition":IDENTIFIER,"duration":NUM}),
    "anim_sections": ("Read ordered montage sections with start times, jump targets and slots.", ASSET),
    "anim_section_add": ("Append a named section after all existing start times, in seconds.",
                         {**ASSET,"label":IDENTIFIER,"time":NUM}),
    "anim_section_next": ("Set the next montage section, or None to stop.", {**ASSET,"label":TEXT,"next":TEXT}),
    "anim_slot": ("Assign an existing skeleton slot to a single-track montage.", {**ASSET,"label":TEXT}),
    "anim_blend_create": ("Create a 1D BlendSpace for the source sequence skeleton. Axis ranges from 0 to maximum.",
                          {**COPY,"axis":IDENTIFIER,"maximum":NUM}),
    "anim_blend_sample": ("Add a compatible non-additive clip to a free 1D position.", {**ASSET,"source":PATH,"value":NUM}),
    "anim_blend_read": ("Read BlendSpace 1D axis, clip paths, positions and validity.", ASSET),
    "ai_graph": ("Read Behavior Tree editor nodes, runtime classes, execution indices, keys and links.", ASSET),
    "ai_composite": ("Add selector or sequence. Use parent=root for an empty tree, otherwise a composite ID. X orders siblings.",
                     {**TREE_POINT,"kind":{"type":"string","enum":["selector","sequence"]}}),
    "ai_wait": ("Add a Wait task under a composite, in seconds.", {**TREE_POINT,"seconds":NUM}),
    "ai_move_to": ("Add a Move To task using an existing Vector blackboard key.", {**TREE_POINT,"key":IDENTIFIER}),
    "ai_condition": ("Attach a Bool, Object or Vector blackboard condition to a task or composite.",
                     {**TREE_PARENT,"key":IDENTIFIER,"kind":{"type":"string","enum":["is_set","is_not_set"]}}),
    "ai_custom_node": ("Attach a compiled task, decorator or service Blueprint. Coordinates apply to tasks.",
                       {**TREE_POINT,"source":PATH}),
}
DATA_ROW = {**ASSET, "row":TEXT}
DATA_COMMANDS = {
    "data_table_create": ("Create a DataTable from GameplayTagTableRow or a /Game user-defined structure.", {**ASSET,"structure":TEXT}),
    "data_table_inspect": ("List row structure, export columns and row names.", ASSET),
    "data_table_read": ("Read one DataTable row by name.", DATA_ROW),
    "data_table_fill": ("Populate an empty table with a JSON array of complete rows, including Name. Save separately.", {**ASSET,"rows":{**TEXT,"maxLength":65536}}),
    "data_asset_create": ("Instantiate a compiled PrimaryDataAsset Blueprint at a fresh path.", {**ASSET,"parent":PATH}),
    "data_asset_read": ("Read one DataAsset editor property.", {**ASSET,"property":IDENTIFIER}),
    "data_asset_set": ("Set a scalar DataAsset field using a JSON literal, e.g. 25 or true.", {**ASSET,"property":IDENTIFIER,"literal":TEXT}),
    "data_curve_create": ("Create a CurveTable and name its initial row.", DATA_ROW),
    "data_curve_read": ("Read curve row names and UE JSON export.", ASSET),
    "data_curve_key": ("Add a key at an unused time in an existing curve row.", {**DATA_ROW,"time":NUM,"value":NUM}),
    "data_curve_eval": ("Evaluate a curve row at a time using UE interpolation.", {**DATA_ROW,"time":NUM}),
    "data_save": ("Save one DataTable, CurveTable or DataAsset.", ASSET),
}
FX_POINT = {**ASSET, **POINT}
FX_SOURCE = {**ASSET, "node":TEXT, "output":{**TEXT,"minLength":0}}
FX_COMMANDS = {
    "mat_graph": ("Read expression IDs, pin names, sources and surface outputs.", ASSET),
    "mat_expression": ("Add a math, time or Fresnel expression.", {**FX_POINT,"kind":{"type":"string","enum":["Multiply","Add","LinearInterpolate","Fresnel","Time","Sine","OneMinus","Power","Clamp"]}}),
    "mat_scalar_node": ("Create a named scalar parameter.", {**FX_POINT,"member":IDENTIFIER,"value":NUM}),
    "mat_vector_node": ("Create a named linear RGBA parameter.", {**FX_POINT,"member":IDENTIFIER,**COLOR}),
    "mat_sample": ("Create a TextureSampleParameter2D with a project texture.", {**FX_POINT,"member":IDENTIFIER,"texture":PATH}),
    "mat_link": ("Link to an unused expression input. Empty output selects the first output.", {**FX_SOURCE,"target":TEXT,"input":{**TEXT,"minLength":0}}),
    "mat_output": ("Connect a free material property. Empty output selects first output.", {**FX_SOURCE,"property":{"type":"string","enum":["BASE_COLOR","EMISSIVE_COLOR","METALLIC","ROUGHNESS","NORMAL","SPECULAR","OPACITY","OPACITY_MASK"]}}),
    "mat_layout": ("Auto-layout material expressions.", ASSET),
    "mat_compile": ("Request shader compilation. Poll mat_status for completion.", ASSET),
    "mat_status": ("Read active platform shader completion and compiler errors.", ASSET),
    "fx_create": ("Create a Niagara System from an existing project system template.", COPY),
    "fx_inspect": ("Read emitters, renderers, user parameters, numeric script inputs and compilation states.", ASSET),
    "fx_emitter": ("Enable or disable an emitter by exact name.", {**PARAM,"enabled":BOOL}),
    "fx_renderer": ("Enable or disable an embedded renderer by ID from fx_inspect.", {**PARAM,"enabled":BOOL}),
    "fx_set": ("Set existing float or int user or rapid iteration parameter by exact ID.", {**PARAM,"value":NUM}),
    "fx_color": ("Set a linear color by exact ID from fx_inspect.", {**PARAM,**COLOR}),
    "fx_vector": ("Set a float3 by exact ID from fx_inspect.", {**PARAM,**XYZ}),
    "fx_compile": ("Request Niagara recompilation. Poll fx_inspect.", ASSET),
    "fx_component": ("Assign a system to a local Blueprint NiagaraComponent and configure activation.", {**ASSET,"component":TEXT,"system":PATH,"activate":BOOL}),
    "fx_preview": ("Spawn a temporary editor preview for up to 15 seconds.", {**ASSET,**XYZ,"seconds":{"type":"number","minimum":0.1,"maximum":15}}),
    "fx_save": ("Save a ready Niagara System.", ASSET),
}
TAG = {**TEXT,"pattern":r"^[A-Za-z][A-Za-z0-9_]*(?:\.[A-Za-z][A-Za-z0-9_]*)*$"}
ATTRIBUTE_CLASS = {**TEXT,"pattern":r"^/Script/(?:AshenRelay|GameplayAbilities)\.[A-Za-z_]\w*$"}
LOCAL_COMPONENT = {**ASSET,"component":IDENTIFIER}
RANGE_CM = {"type":"number","minimum":1,"maximum":100000}
GAMEPLAY_COMMANDS = {
    "tag_find": ("List explicitly registered tags at or below a prefix.", {"prefix":TAG}),
    "tag_register": ("Persist one GameplayTag via UE tag editor. Existing tags are reused.", {"tag":TAG}),
    "gas_create": ("Create a GameplayAbility or GameplayEffect Blueprint. Use bp_save separately.", {**ASSET,"kind":{"type":"string","enum":["GameplayAbility","GameplayEffect"]}}),
    "gas_attributes": ("List FGameplayAttributeData fields and replication flags on a native AttributeSet.", {"class_path":ATTRIBUTE_CLASS}),
    "gas_inspect": ("Read cost and cooldown classes or effect tags, duration and modifier summary.", ASSET),
    "gas_cost": ("Add one negative additive cost to an empty instant effect.", {**ASSET,"class_path":ATTRIBUTE_CLASS,"attribute":IDENTIFIER,"amount":{"type":"number","minimum":0.001,"maximum":1000000}}),
    "gas_cooldown": ("Configure a timed effect with an existing cooldown tag.", {**ASSET,"tag":TAG,"seconds":{"type":"number","minimum":0.01,"maximum":86400}}),
    "gas_bind": ("Bind cost and cooldown GameplayEffects to an ability.", {**ASSET,"cost":PATH,"cooldown":PATH}),
    "gas_component": ("Inspect a local AbilitySystemComponent.", LOCAL_COMPONENT),
    "eqs_grid": ("Create a grid query with optional distance test, dimensions in cm.", {**ASSET,"radius":RANGE_CM,"spacing":RANGE_CM,"distance":BOOL}),
    "eqs_inspect": ("Read EQS generators, grid settings and tests.", ASSET),
    "sense_sight": ("Configure local perception sight in cm and half-angle degrees.", {**LOCAL_COMPONENT,"radius":RANGE_CM,"lose_radius":RANGE_CM,"angle":{"type":"number","minimum":0,"maximum":180}}),
    "sense_hearing": ("Configure local perception hearing range in cm.", {**LOCAL_COMPONENT,"radius":RANGE_CM}),
    "sense_inspect": ("Read local AI perception settings.", LOCAL_COMPONENT),
    "state_copy": ("Duplicate an existing StateTree including schema to a fresh path.", COPY),
    "state_inspect": ("Read StateTree state IDs, children and task/transition counts.", ASSET),
    "state_child": ("Add a named child to a state ID.", {**ASSET,"parent":TEXT,"label":IDENTIFIER}),
    "state_transition": ("Add a completion transition from a state without transitions to another state ID.", {**ASSET,"source":TEXT,"target":TEXT}),
    "state_compile": ("Compile changed StateTree and report readiness.", ASSET),
    "ai_asset_save": ("Save an EQS query or compiled StateTree.", ASSET),
    "test_blueprints": ("Compile up to 50 Blueprints within a project folder. Does not save.", {"folder":PATH}),
    "test_dependencies": ("Audit direct project dependencies of up to 50 assets in a folder.", {"folder":PATH}),
    "perf_budget": ("Check the last complete editor Slate sample against a p95 budget in ms.", {"budget_ms":{"type":"number","minimum":0.1,"maximum":5000}}),
}
COMMANDS = {
    "test_suite": ("Audit dependencies and compile Blueprints with the last completed Slate sample. Write a JSON report under Saved/AshenMCP/Reports.",
                   {**GAMEPLAY_COMMANDS["test_dependencies"][1], **GAMEPLAY_COMMANDS["perf_budget"][1]}),
    **GAMEPLAY_COMMANDS,
    **FX_COMMANDS,
    **DATA_COMMANDS,
    **SPECIAL_GRAPH_COMMANDS,
    "input_action_create": ("Create an Enhanced Input Action with value type and consumption settings.", INPUT_SETTINGS),
    "input_action_settings": ("Edit an existing Input Action's value type, consumption, pause and accumulation settings.", INPUT_SETTINGS),
    "input_action_inspect": ("Read Input Action settings, triggers and modifiers.", ASSET),
    "input_context_create": ("Create an empty Enhanced Input Mapping Context.", ASSET),
    "input_context_inspect": ("Read default key mappings and profile override mappings, including rules.", ASSET),
    "input_context_settings": ("Set context description and registration tracking mode.", {**ASSET,"description":{**TEXT,"minLength":0},"tracked":BOOL}),
    "input_map": ("Append a unique action/key pair to default mappings. Key is a UE key name such as W or Gamepad_FaceButton_Bottom.", INPUT_MAPPING),
    "input_unmap": ("Remove one unique default action/key pair, including its local triggers and modifiers.", INPUT_MAPPING),
    "input_trigger": ("Append an action or default mapping trigger. Hold and tap require seconds; hold supports one_shot.", {**ASSET,"kind":{"type":"string","enum":["down","pressed","released","hold","hold_release","tap"]},"threshold":UNIT}),
    "input_modifier": ("Append an action or default mapping modifier. Supply fields appropriate to its kind.", {**ASSET,"kind":{"type":"string","enum":["negate","scalar","swizzle","dead_zone"]}}),
    "input_rule_remove": ("Remove a trigger or modifier by its zero-based index; action and key select a default mapping.", {**ASSET,"rules":RULE_KIND,"index":RULE_INDEX}),
    "input_rule_move": ("Move a trigger or modifier to a new zero-based position.", {**ASSET,"rules":RULE_KIND,"index":RULE_INDEX,"destination_index":RULE_INDEX}),
    "input_audit": ("Find null actions, invalid keys, duplicate pairs, shared keys and null input rules in a context.", ASSET),
    "input_save": ("Save an Enhanced Input Action or Mapping Context.", ASSET),
    "bridge_status": ("Report the active Blueprint audit backend and available checks.", {}),
    "bp_graph_index": ("Enumerate graph paths to disambiguate repeated graph names.", ASSET),
    "bp_graph_audit": ("Read-only graph health check. Supply exact graph path from bp_graph_index or a unique graph name.", GRAPH),
    "bp_functions": ("List graph-compatible callable functions on an owner, 40 per page. Use search to filter native names.", {**GRAPH, "owner":OWNER}),
    "bp_call": ("Place a call node for a function from bp_functions. Does not execute the function.", {**GRAPH, **POINT, "owner":OWNER, "member":TEXT}),
    "bp_typed_node": ("Place a cast, enum switch or struct operation. Supply a matching class, enum or struct path.",
                      {**GRAPH, **POINT, "type_path":TYPE_PATH, "kind":{"type":"string","enum":["cast","switch_enum","make_struct","break_struct"]}}),
    "bp_add_pin": ("Append one pin on a Sequence, integer Switch or Make Array node.", NODE),
    "bp_remove_pin": ("Remove the last unlinked dynamic pin by name on Sequence, integer Switch or Make Array.", {**NODE, "pin":TEXT}),
    "bp_rpc": ("Read custom event RPC flags. To edit a local event, provide both mode and reliable.", NODE),
    "bp_variable_replication": ("Read a Blueprint-local variable's replication. Set mode to change. rep_notify creates its OnRep function.", PARAM),
    "bp_rename_function": ("Rename a local function with Unreal's graph refactoring. Loaded callers or child Blueprints may also become dirty.", {**GRAPH, "member":TEXT}),
    "bp_layout": ("Preview or apply left-to-right layout for the connected K2 component anchored at node. Existing comments stay in place.", {**NODE, "preview":{"type":"boolean"}}),
    "ai_blackboard": ("Create an empty project blackboard.", ASSET),
    "ai_tree": ("Create an empty Behavior Tree using a project blackboard.", {**ASSET,"blackboard":PATH}),
    "ai_key": ("Append a typed, uniquely named blackboard key.", {**PARAM,"kind":{"type":"string","enum":AI_KEYS}}),
    "ai_inspect": ("Read blackboard keys, parent, or Behavior Tree root and blackboard.", ASSET),
    "ai_save": ("Save a blackboard or Behavior Tree including pending changes.", ASSET),
    "ai_blueprint": ("Create a Blueprint for a controller, task, decorator or service.",
                     {**ASSET,"kind":{"type":"string","enum":["AIController","BTTask_BlueprintBase","BTDecorator_BlueprintBase","BTService_BlueprintBase"]}}),
    "perf_start": ("Sample the next 120 editor Slate ticks asynchronously. Read with perf_result.", {}),
    "perf_result": ("Read editor tick interval statistics in milliseconds, including p95 and slow ticks.", {}),
    "level_profile": ("Count loaded editor actors and components by class.", {}),
    "asset_audit": ("Inspect direct project dependencies, missing packages and referencers.", ASSET),
    "anim_copy": ("Duplicate an animation sequence, montage or Anim Blueprint to a fresh path.", COPY),
    "anim_blueprint": ("Create an Anim Blueprint for the input sequence's skeleton.", COPY),
    "anim_montage": ("Create a montage from an animation sequence.", COPY),
    "anim_track": ("Add a unique notify track to a sequence or montage.", {**ASSET, "track":TEXT}),
    "anim_notify": ("Add a named Montage Notify to an existing track at seconds.", {**PARAM, "track":TEXT, "time":NUM}),
    "anim_rate": ("Set positive sequence or montage playback rate scale, up to 10.", {**ASSET, "rate":NUM}),
    "anim_save": ("Save a sequence, montage, 1D BlendSpace or compiled Anim Blueprint.", ASSET),
    "ui_create": ("Duplicate a project Widget Blueprint template, including its logic, to a fresh destination.", COPY),
    "ui_new": ("Create a blank Widget Blueprint from UserWidget, with a canvas if the factory creates no root.", ASSET),
    "ui_events": ("List assignable widget delegates, existing event graph IDs and variable status.", WIDGET),
    "ui_expose": ("Enable Is Variable on a local widget so graphs can reference it.", WIDGET),
    "ui_bind": ("Place or reuse a widget event node. Use a delegate name from ui_events and EventGraph. Wire using bp_link.",
                {**PLACEMENT,"event":IDENTIFIER}),
    "ui_get": ("Place a variable getter for an exposed widget in a function or event graph.", PLACEMENT),
    "ui_canvas": ("Set canvas anchors, pivot, offsets, auto-size and Z order. Right/bottom are size on unstretched axes.",
                  {**WIDGET, **MARGIN, "min_x":UNIT,"max_x":UNIT,"min_y":UNIT,"max_y":UNIT,
                   "pivot_x":UNIT,"pivot_y":UNIT,"auto_size":{"type":"boolean"},
                   "z_order":{"type":"integer","minimum":-100000,"maximum":100000}}),
    "ui_panel_slot": ("Set overlay or horizontal/vertical box slot padding and alignment.",
                      {**WIDGET, **MARGIN,"horizontal":{"type":"string","enum":["Left","Center","Right","Fill"]},
                       "vertical":{"type":"string","enum":["Top","Center","Bottom","Fill"]}}),
    "ui_display": ("Set visibility, enabled state and opacity of a designer widget.",
                   {**WIDGET,"visibility":{"type":"string","enum":["Visible","Hidden","Collapsed","HitTestInvisible","SelfHitTestInvisible"]},
                    "enabled":{"type":"boolean"},"opacity":UNIT}),
    "ui_font": ("Set TextBlock point size and justification, preserving its font family and style.",
                {**WIDGET, "size":{"type":"integer","minimum":1,"maximum":512},
                 "justify":{"type":"string","enum":["Left","Center","Right"]}}),
    "ui_size": ("Set positive width and height overrides on a SizeBox.", {**WIDGET,"width":NUM,"height":NUM}),
    "ui_image": ("Set the Image brush from a project Texture2D.", {**WIDGET,"texture":PATH}),
    "ui_grid": ("Place a child of a UniformGridPanel at a free zero-based row and column.",
                {**WIDGET, "row":{"type":"integer","minimum":0,"maximum":1024},
                 "column":{"type":"integer","minimum":0,"maximum":1024}}),
    "ui_check": ("Set initial checked state on a CheckBox.", {**WIDGET,"checked":{"type":"boolean"}}),
    "ui_slider": ("Set initial Slider value within its current range.", {**WIDGET,"value":NUM}),
    "ui_audit": ("Inspect registered widget IDs, bound events with no outgoing execution and existing compiler messages.", ASSET),
    "ui_add": ("Add a named widget under an existing panel. Compile with ui_save.", {**WIDGET, "parent":TEXT, "kind":{"type":"string","enum":WIDGET_KINDS}}),
    "ui_text": ("Set TextBlock default display text.", {**WIDGET, "text":{**TEXT,"minLength":0}}),
    "ui_progress": ("Set ProgressBar default fraction from zero to one.", {**WIDGET,"value":NUM}),
    "ui_color": ("Set TextBlock or Image tint, ProgressBar fill or Border/Button background in linear RGBA.", {**WIDGET, **COLOR}),
    "ui_layout": ("Set CanvasPanel child position and size in Slate units.", {**WIDGET, **POINT, "width":NUM, "height":NUM}),
    "ui_save": ("Compile and save a Widget Blueprint with its pending changes.", ASSET),
    "ui_inspect": ("Inspect widget hierarchy.", ASSET),
    "anim_inspect": ("Inspect sequence, montage or Animation Blueprint.", ASSET),
    "bp_components": ("Inspect component types, transforms and ownership.", ASSET),
    "bp_defaults": ("Read primitive class defaults including inherited Blueprint variables.", ASSET),
    "bp_ancestry": ("Trace Blueprint parents up to the native base.", ASSET),
    "bp_component_transform": ("Set a local scene component's relative location (cm), rotation (degrees) or scale. XYZ rotation means roll, pitch, yaw.",
                               {**ASSET, "component": TEXT, "field": {"type":"string","enum":["location","rotation","scale"]}, **XYZ}),
    "bp_component_material": ("Assign a project material to a local mesh component slot.",
                              {**ASSET, "component":TEXT, "material":PATH, "slot":{"type":"integer","minimum":0,"maximum":63}}),
    "bp_component_mesh": ("Assign a project static mesh to a local StaticMeshComponent.", {**ASSET,"component":TEXT,"mesh":PATH}),
    "mat_create": ("Create a surface material with Tint (linear RGBA), Roughness and Metallic parameters. Save separately.",
                   {**ASSET, **COLOR, "roughness":NUM, "metallic":NUM}),
    "mat_instance": ("Create a constant material instance from a project material or instance.", {**ASSET, "parent":PATH}),
    "mat_inspect": ("Read parent and global scalar, vector and texture parameters.", ASSET),
    "mat_scalar": ("Override an existing global scalar on a material instance.", {**PARAM,"value":NUM}),
    "mat_vector": ("Override an existing global linear color on a material instance.", {**PARAM,**COLOR}),
    "mat_texture": ("Override an existing global 2D texture on a material instance.", {**PARAM,"texture":PATH}),
    "mat_save": ("Save a material or constant instance including pending edits.", ASSET),
    "bp_output": ("Add a typed function output and return its result node.", TYPED),
    "bp_local": ("Add a function-local variable.", TYPED),
    "bp_comment": ("Add a comment box around one node by ID.", {**NODE,"text":TEXT}),
    "bp_diagnostics": ("List graph warnings, errors, comments and function locals.", GRAPH),
    "bp_remove_node": ("Remove a disconnected ordinary node. Entry, event and result nodes are protected.", NODE),
    "bp_graph": ("Read K2 nodes, IDs, positions, pins, defaults and connections. Use graph name from bp_inspect.", GRAPH),
    "bp_node": ("Create a K2 node. Supply member for variables, events or dispatchers (bind, unbind, broadcast, handler).", {**GRAPH, **POINT, "kind": {"type":"string", "enum":KINDS}}),
    "bp_move_node": ("Reposition a K2 node by ID.", {**NODE, **POINT}),
    "bp_link": ("Connect to a free input. Native mode permits compatible data fan-out without replacing links.", LINK),
    "bp_unlink": ("Disconnect only the specified pair of pins.", LINK),
    "bp_pin": ("Set an unconnected input pin literal using UE string syntax.", {**NODE, "input":TEXT, "literal":{**TEXT, "minLength":0}}),
    "bp_dispatcher": ("Add an event dispatcher to a Blueprint.", {"path":PATH, "member":TEXT}),
    "bp_parameter": ("Add a typed input to an existing Blueprint function graph.", TYPED),
    "bp_dependencies": ("List direct package dependencies and referencers from the asset registry.", {"path":PATH}),
    "bp_class_set": ("Set one class-typed Blueprint default (for example default_pawn_class) from a Blueprint or native class path. Compile and save with bp_save.", {"path":PATH,"property":NAME,"value":CLASS_PATH}),
    "asset_info": ("Inspect a project asset's class and package.", {"path":PATH}),
    "asset_duplicate": ("Duplicate a project Blueprint at a fresh project path.", {"path":PATH,"destination":PATH}),
    "asset_move": ("Rename or move one project asset and fix up its referencers. Leaves a redirector at the old path; do not use for World Partition maps (use the builder commandlet).", {"path":PATH,"destination":PATH}),
    "asset_delete": ("Delete one project asset by exact path, for redirectors or explicitly obsolete assets. World Partition maps must be handled through the rename builder.", {"path":PATH}),
    "actor_info": ("Inspect a loaded editor actor by exact path including components and transform.", ACTOR),
    "actor_end_preview": ("Remove a transient preview created by actor_spawn in this session.", ACTOR),
    "actor_spawn": ("Place an Actor Blueprint at XYZ in cm. Use a unique label. Leaves level unsaved.", {"path":PATH,"label":TEXT,**XYZ}),
    "actor_move": ("Set world location in cm by exact editor actor path.", {**ACTOR, **XYZ}),
    "actor_rotate": ("Set world rotation in degrees.", {**ACTOR,"pitch":NUM,"yaw":NUM,"roll":NUM}),
    "actor_scale": ("Set world scale.", {**ACTOR, **XYZ}),
    "actor_label": ("Set editor actor label.", {**ACTOR,"label":TEXT}),
    "dirty_packages": ("List unsaved map and content packages.", {}),
    "level_save": ("Save current level including its pending edits.", {}),
    "world_settings": ("Read the current level's GameMode override and world settings.", {}),
    "set_world_game_mode": ("Set the current level's GameMode override from a Blueprint or native GameMode class. Does not save the level.", {"game_mode":CLASS_PATH}),
    "level_create": ("Create and open a new map at an unused path. Requires clean editor.", {"path":PATH}),
    "level_open": ("Open an existing map. Requires clean editor.", {"path":PATH}),
    "pie_snapshot": ("Read player IDs, network roles, positions and velocities per PIE world.", {}),
    "pie_action": ("PIE only. Queue one owning-client action by slot (0-2, probe range; skill casts the seat active skill: slot 0 Ember Nova, slot 1 Cinder Lance; skill2 casts the seat second skill: slot 0 Ember Mend, slot 1 Cinder Flare; ultimate casts the seat R ultimate: slot 0 Ember Requiem, slot 1 Cinder Cataclysm; key_e/key_q/key_r inject the real E/Q/R key through the owning PlayerController input stack), spawn one server fixture (boss/enemy/target, or target_side for a second lateral Lockable probe target beside target; D14-01 away makes a server-authoritative dodge directly away from the Boss using server positions), or observe cameras and targets; Boss rows also report break progress/counts and Broken seconds; player rows include pawn name, max health, stamina, Ember Energy/max, dead, skill/second-skill/ultimate cue casts and the last skill FX kind; D11-03 adds client-only sound cue counters/sfx_kind and local camera shake count/current intensity/shake_peak (peak of the latest shake, for polling after the 0.35 s decay), and enemy/Boss rows add sfx/sfx_kind.",
                   {"slot":{"type":"integer","minimum":0,"maximum":2},
                    "action":{"type":"string","enum":["read","move","approach","dodge","lock","cycle","attack","skill","skill2","ultimate","key_e","key_q","key_r","target","target_side","combo","cancel","enemy","defeat_player","boss","boss_cover","away","retreat"]}}),
    "pie_round_fixture": ("Isolated PIE only: simulate a seat leaving, returning or being replaced without dropping the socket, or inject simultaneous lethal damage to test Last Ember.",
                          {"slot":{"type":"integer","minimum":0,"maximum":31},
                           "scenario":{"type":"string","enum":["leave","return","replace","tie"]}}),
    "pie_round": ("Send ready, cancel or rematch through the owning PIE client. Match ID is checked on the server. Slot -1 selects a single spectator.",
                  {"slot":{"type":"integer","minimum":-1,"maximum":31},
                   "match_id":{"type":"integer","minimum":0,"maximum":2147483647},
                   "action":{"type":"string","enum":["ready","cancel","rematch"]}}),
    "pie_login": ("D10-01 login form automation. Targets a PIE client by client index (0 = first client world, sorted by world path) and submits account/password through PlayerController.SubmitLogin. action=login verifies an existing account, register creates it and signs in. Read pie_lobby or pie_hud for the replicated result.",
                  {"slot":{"type":"integer","minimum":0,"maximum":2},
                   "action":{"type":"string","enum":["login","register","type_login","type_register"]},
                   "account":{"type":"string","pattern":r"^[A-Za-z0-9]{3,20}$"},
                   "password":{"type":"string","pattern":r"^[A-Za-z0-9]{4,32}$"}}),
    "pie_lobby": ("Read replicated lobby phase, capacity, player slots, login gate, account names and combat pawn ownership in every PIE world, including spectators.", {}),
    "pie_hud": ("PIE only. Read the last rendered local-client HUD snapshot per PIE world: player/teammate health, stamina and Ember Energy (local_ember_energy, local_max_ember_energy, teammate_ember_energy, teammate_max_ember_energy), both seat skills (E/Q) cooldown and readiness, the R ultimate (local_ultimate_name, local_ultimate_cost, local_ultimate_cooldown, local_ultimate_ready), Ember Ward (local_ember_ward/_seconds, teammate_ember_ward/_seconds), Boss bar, warning (boss_warning_seconds, boss_warning_radius, boss_warning_cone, local_in_boss_warning), break state, floating hit-feedback fields (hit_feedback_count, hit_feedback_total, hit_feedback_last_amount, hit_feedback_last_kind, hit_feedback_last_age), frame timing and ping.", {}),
    "pie_screenshot": ("PIE only. Request one PNG of each selected client's game viewport render target on its next rendered frame (Canvas HUD included, no editor chrome). Files go under Saved/Screenshots/WindowsEditor/<run>/ (a fresh unique run folder unless run names one; existing files are never removed or overwritten); poll for each returned file.", {}),
    "pie_record": ("PIE only. Start a fixed-length PNG sequence of one client's game viewport render target (HUD included, no editor chrome) under a new Saved/Screenshots/Sequence/<name>/<run>/<name>_0000.png directory. Validates the target client first; existing captures are never removed or overwritten and an explicit run must not exist. Returns the run directory and frame paths; poll for the last file to know it finished.",
                   {"slot":{"type":"integer","minimum":0,"maximum":1},"name":{"type":"string","pattern":r"^[A-Za-z0-9_-]{1,32}$"}}),
    "pie_test_capture": ("D08-02 dev-only: while PIE is running, register one viewport capture (screenshot or 240-frame sequence) under Saved/AshenMCP/CaptureLifecycle/ and immediately request ending PIE. Inspect [AshenCapture] log lines for the release reason and active handler counts.",
                         {"action":{"type":"string","enum":["screenshot","sequence"]}}),
    "pie_frame_stats": ("PIE only. Read per-world GameState frame timing (avg/p95/max ms, FPS, slow frames). Optionally reset the rolling window first.", {}),
    "pie_respawn": ("Ask PIE players to respawn through AshenRespawn. source=server calls the server controllers; source=client calls each owning client controller through the Server RPC.", {"source":{"type":"string","enum":["server","client"]}}),
    "pie_asc_activate": ("D03 probe: activate the strike ability on each server PlayerState in PIE against the other player's pawn.", {}),
    "pie_asc_health": ("D01-02 probe: set Health on each server PlayerState in PIE to check attribute replication and RepNotify.", {"health":{"type":"number","minimum":0,"maximum":100000}}),
    "pie_asc_stamina": ("D03/D12-03 probe: set Stamina on each server PlayerState in PIE (or only the seat given by optional slot) and return the resulting combat state.", {"stamina":{"type":"number","minimum":0,"maximum":100000}}),
    "pie_asc_energy": ("D12-09 probe: set Ember Energy on each server PlayerState in PIE (or only the seat given by optional slot) and return the resulting combat state.", {"energy":{"type":"number","minimum":0,"maximum":100000}}),
    "pie_net_emulation": ("D11-05 dev probe (PIE only): apply engine packet emulation to the active PIE net drivers via NetEmulation.PktLag / NetEmulation.PktLoss (milliseconds / percent), or disable it with reset=true (NetEmulation.Off); returns the PIE worlds targeted. Does not edit assets.", {}),
    "pie_asc_damage": ("D03 probe: apply damage to each server PlayerState in PIE through the GameplayEffect pipeline and return the resulting combat state.", {"amount":{"type":"number","minimum":0.1,"maximum":100000}}),
    "pie_asc_temp_state": ("D03 probe: apply temporary Downed/Stunned/Combo tags and a temporary MaxStamina buff to each server PlayerState in PIE.", {}),
    "pie_test_replication": ("Start a clean in-process 2-client + server PIE test using BP_K2RelayProbe. "
                             "It sends 10 hits, checks all three Health values after each and stops PIE. "
                             "Once status.playing is false, use action=result to read the last run.",
                             {"action":{"type":"string","enum":["start","result"]}}),
}


def spec(name):
    description, fields = COMMANDS[name]
    props = dict(fields)
    if name == "actor_spawn":
        props["preview"] = {"type":"boolean","description":"Transient test actor. Remove with actor_end_preview."}
    if name in ("bp_graph", "bp_functions"):
        props["offset"] = {"type":"integer","minimum":0,"maximum":2147483647}
    if name == "bp_functions":
        props["search"] = TEXT
    if name == "bp_rpc":
        props.update(mode=RPC_MODE, reliable={"type":"boolean"})
    if name == "bp_variable_replication":
        props["mode"] = VARIABLE_MODE
    if name == "bp_node":
        props["member"] = TEXT
    if name in ("input_trigger","input_modifier","input_rule_remove","input_rule_move"):
        props.update(action=PATH, key=TEXT)
    if name == "input_trigger":
        props.update(seconds={"type":"number","minimum":0.001,"maximum":60}, one_shot=BOOL)
    if name == "input_modifier":
        props.update(x=NUM,y=NUM,z=NUM,negate_x=BOOL,negate_y=BOOL,negate_z=BOOL,
                     order={"type":"string","enum":["YXZ","ZYX","XZY","YZX","ZXY"]},
                     lower=UNIT,upper=UNIT,dead_zone={"type":"string","enum":["axial","radial","unscaled_radial"]})
    if name == "pie_frame_stats":
        props["reset"] = {"type":"boolean", "description":"Clear the rolling sample window before reading."}
    if name in ("pie_asc_stamina", "pie_asc_energy"):
        props["slot"] = {"type":"integer", "minimum":0, "maximum":1,
                         "description":"Set only this seat's server PlayerState instead of every player."}
    if name == "pie_net_emulation":
        props["lag"] = {"type":"integer", "minimum":0, "maximum":2000,
                        "description":"Outgoing packet latency in ms (NetEmulation.PktLag)."}
        props["loss"] = {"type":"integer", "minimum":0, "maximum":100,
                         "description":"Packet loss percentage (NetEmulation.PktLoss)."}
        props["reset"] = {"type":"boolean", "description":"Disable packet emulation (NetEmulation.Off) instead of setting values."}
    if name == "pie_screenshot":
        props["slot"] = {"type":"integer", "minimum":0, "maximum":1,
                         "description":"Capture only the client whose local player has this player slot."}
        props["name"] = {"type":"string", "pattern":r"^[A-Za-z0-9_-]{1,64}$",
                         "description":"File name prefix without slot; <name>_slot<N>.png. Omit for an unused AshenRelay_<index>_slot<N>.png."}
        props["run"] = {"type":"string", "pattern":r"^[A-Za-z0-9_-]{1,64}$",
                        "description":"Run folder under Saved/Screenshots/WindowsEditor; omit to allocate a new unique run folder. Reuse a run to group captures."}
    if name == "pie_record":
        props["interval"] = {"type":"number", "minimum":0.05, "maximum":5, "description":"Seconds between frames (default 0.15)."}
        props["frames"] = {"type":"integer", "minimum":1, "maximum":600, "description":"Number of PNG frames to capture (default 60)."}
        props["run"] = {"type":"string", "pattern":r"^[A-Za-z0-9_-]{1,64}$",
                        "description":"New run folder under Saved/Screenshots/Sequence/<name>; must not exist. Omit to allocate a unique folder."}
    return {"name":name, "description":description, "inputSchema":{
        "type":"object", "properties":props, "required":list(fields), "additionalProperties":False}}


def validate(name, args):
    fields = spec(name)["inputSchema"]["properties"]
    if not isinstance(args, dict) or args.keys() - fields.keys() or COMMANDS[name][1].keys() - args.keys():
        raise ValueError("Unexpected or missing fields")
    for key, val in args.items():
        rule = fields[key]
        if rule["type"] == "boolean":
            if type(val) is not bool:
                raise ValueError("Expected boolean for " + key)
            continue
        if rule["type"] == "integer":
            if type(val) is not int or val < rule.get("minimum",0) or val > rule.get("maximum", val):
                raise ValueError("Invalid " + key)
            continue
        if rule["type"] == "number":
            if type(val) not in (int, float) or not rule.get("minimum",-1e7) <= val <= rule.get("maximum",1e7) or not math.isfinite(val):
                raise ValueError("Invalid coordinate")
            continue
        if not isinstance(val, str) or not rule.get("minLength",1) <= len(val) <= rule.get("maxLength",512) or "\x00" in val:
            raise ValueError("Invalid " + key)
        if "pattern" in rule and not re.fullmatch(rule["pattern"], val):
            raise ValueError("Invalid " + key)
        if "enum" in rule and val not in rule["enum"]:
            raise ValueError("Unsupported " + key)
    if name == "ui_bind" and args["event"].casefold() == "none":
        raise ValueError("Select an event from ui_events")
    if name in ("input_trigger","input_modifier","input_rule_remove","input_rule_move") and ("action" in args) != ("key" in args):
        raise ValueError("Supply both action and key to select a mapping")
    if name == "input_trigger":
        kind = args["kind"]
        if args["threshold"] <= 0 or ("seconds" in args) != (kind in ("hold","hold_release","tap")) or ("one_shot" in args and kind != "hold"):
            raise ValueError("Use a positive threshold; timed triggers require seconds; one_shot is for hold")
    if name == "input_modifier":
        required = {"negate":{"negate_x","negate_y","negate_z"},"scalar":{"x","y","z"},
                    "swizzle":{"order"},"dead_zone":{"lower","upper","dead_zone"}}[args["kind"]]
        if set(args) - {"path","kind","action","key"} != required:
            raise ValueError("Expected modifier fields: " + ", ".join(sorted(required)))
        if args["kind"] == "dead_zone" and args["lower"] >= args["upper"]:
            raise ValueError("Dead zone lower threshold must be below upper")
    if name == "ui_canvas":
        for axis, size in (("x","right"),("y","bottom")):
            start, end = args["min_"+axis], args["max_"+axis]
            if start > end or (start == end and not args["auto_size"] and args[size] <= 0):
                raise ValueError("Expected ordered anchors and positive fixed dimensions")
    if name == "ui_add" and (args["widget"].casefold() == "none" or not re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]{0,79}", args["widget"])):
        raise ValueError("Invalid widget name")
    if name in ("anim_track", "anim_notify"):
        for key in ("track", "member"):
            if key in args and args[key].strip().casefold() in ("", "none"):
                raise ValueError("Invalid " + key)
    if "owner" in args and args["owner"] != "self" and not re.fullmatch(TYPE_PATH["pattern"], args["owner"]):
        raise ValueError("Use self or a project Blueprint or gameplay class path")
    if name == "anim_blend_create" and (args["maximum"] <= 0 or args["axis"].casefold() == "none"):
        raise ValueError("Use a named axis with positive maximum")
    if name == "anim_transition" and not 0 <= args["duration"] <= 10:
        raise ValueError("Transition duration must be between 0 and 10 seconds")
    if name == "ai_wait" and not 0 <= args["seconds"] <= 3600:
        raise ValueError("Wait time must be between 0 and 3600 seconds")
    if "label" in args and name.startswith("anim_") and args["label"].casefold() == "none":
        raise ValueError("Reserved FName")
    if name == "bp_call" and (not args["member"].strip() or args["member"].casefold() == "none"):
        raise ValueError("Use a function name from bp_functions")
    if name == "bp_rpc":
        if ("mode" in args) != ("reliable" in args):
            raise ValueError("Supply both mode and reliable when editing an RPC")
        if args.get("mode") == "local" and args["reliable"]:
            raise ValueError("Local events cannot have reliable delivery")
    if (name.startswith("bp_") or name == "ai_key") and name != "bp_call" and "member" in args and not re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]{0,79}", args["member"]):
        raise ValueError("Invalid member name")
    if name == "bp_node" and (args["kind"] in MEMBER_KINDS) != ("member" in args):
        raise ValueError("Provide member only for variables, events and dispatchers")
