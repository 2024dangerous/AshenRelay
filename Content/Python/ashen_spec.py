"""Data-only specifications shared by the MCP server and UE editor."""
import math
import re

PATH = {"type": "string", "pattern": r"^/Game/(?:[\w-]+/)*[\w-]+$"}
NAME = {"type": "string", "pattern": r"^[A-Za-z_][A-Za-z0-9_]{0,79}$"}
PARENTS = ["Actor", "Pawn", "Character", "PlayerController", "GameModeBase", "ActorComponent", "PrimaryDataAsset"]
COMPONENTS = ["AbilitySystemComponent", "AIPerceptionComponent", "SceneComponent", "StaticMeshComponent", "BoxComponent", "SphereComponent", "NiagaraComponent",
              "CapsuleComponent", "CameraComponent", "SpringArmComponent", "PointLightComponent"]
TYPES = ["bool", "int", "real", "string", "name"]
VALUE = {"type": ["string", "number", "boolean"]}
SPECS = {
    "bp_create": ("Create an unsaved Blueprint at a new /Game path. Parent: built-in class, /Game Blueprint or /Script/Module.Class native class.",
                  {"parent": {"type": "string"}}),
    "bp_inspect": ("List Blueprint parent, variables, graphs and component names.", {}),
    "bp_open": ("Open a Blueprint in the editor.", {}),
    "bp_add_variable": ("Add a primitive Blueprint member and compile. Does not save.",
                        {"member": NAME, "kind": {"type": "string", "enum": TYPES}}),
    "bp_add_function": ("Create an empty function graph and compile. Does not save.", {"member": NAME}),
    "bp_add_component": ("Add a named component to an Actor Blueprint and compile. Does not save.",
                         {"member": NAME, "kind": {"type": "string", "enum": COMPONENTS}}),
    "bp_get": ("Read one editor property. Omit component to read class defaults.", {"property": NAME}),
    "bp_set": ("Set one scalar default or local component property. Does not save.",
               {"property": NAME, "value": VALUE}),
    "bp_compile": ("Compile the Blueprint and report success.", {}),
    "bp_save": ("Compile and save this Blueprint including pending edits.", {}),
}


def spec(name):
    description, fields = SPECS[name]
    required = {"path": PATH, **fields}
    properties = dict(required)
    if name in ("bp_get", "bp_set"):
        properties["component"] = NAME
    return {"name": name, "description": description, "inputSchema": {
        "type": "object", "properties": properties, "required": list(required),
        "additionalProperties": False}}


def validate(name, args):
    schema = spec(name)["inputSchema"]
    fields = schema["properties"]
    if not isinstance(args, dict) or args.keys() - fields.keys() or set(schema["required"]) - args.keys():
        raise ValueError("Check required and unexpected arguments for " + name)
    for key, value in args.items():
        field = fields[key]
        if key == "value":
            if type(value) not in (bool, int, float, str) or (isinstance(value, float) and not math.isfinite(value)):
                raise ValueError("Expected a finite scalar")
        elif not isinstance(value, str):
            raise ValueError("Expected string for " + key)
        if isinstance(value, str) and (len(value) > 1024 or "\x00" in value):
            raise ValueError("Invalid string")
        if "pattern" in field and not re.fullmatch(field["pattern"], value):
            raise ValueError("Invalid " + key)
        if "enum" in field and value not in field["enum"]:
            raise ValueError("Unsupported " + key)
        if key == "parent" and value not in PARENTS and not re.fullmatch(PATH["pattern"], value) \
                and not re.fullmatch(r"/Script/[A-Za-z_]\w*\.[A-Za-z_]\w*", value):
            raise ValueError("Expected a /Game path, /Script/Module.Class path or " + ", ".join(PARENTS))
