"""Project data assets, data tables and curves."""
import json
import math
import re
import unreal
from ashen_blueprints import ASSETS, load_bp, project_asset
from ashen_commands import PATH


def call(method, *args):
    library = unreal.get_default_object(unreal.DataTableFunctionLibrary)
    return library.call_method(method, args)


def create(path, cls, factory):
    if ASSETS.does_asset_exist(path):
        raise ValueError("Destination already exists")
    folder, label = path.rsplit("/", 1)
    asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(label, folder, cls, factory)
    if not asset:
        raise RuntimeError("Creation failed")
    return asset


def check_name(row):
    if not isinstance(row, str) or not row.strip() or row.strip().casefold() == "none" or len(row) > 512:
        raise ValueError("Invalid row name")


def table_info(table):
    return {"structure":table.get_row_struct().get_path_name(),
            "columns":list(map(str, table.get_column_export_names())),
            "rows":list(map(str, table.get_row_names()))}


def table_action(name, args):
    path = args["path"]
    if name == "data_table_create":
        source = args["structure"]
        if source == "GameplayTagTableRow":
            struct = unreal.load_object(None, "/Script/GameplayTags.GameplayTagTableRow")
        elif re.fullmatch(PATH["pattern"], source):
            struct = project_asset(source, unreal.UserDefinedStruct)
        else:
            raise ValueError("Expected GameplayTagTableRow or a project structure")
        if not struct:
            raise ValueError("Missing row structure")
        factory = unreal.DataTableFactory()
        factory.set_editor_property("struct", struct)
        return table_info(create(path, unreal.DataTable, factory))
    table = project_asset(path, unreal.DataTable)
    info = table_info(table)
    if name == "data_table_inspect":
        return info
    if name == "data_table_read":
        if args["row"] not in info["rows"]:
            raise ValueError("Unknown row")
        index = info["rows"].index(args["row"])
        return {label:table.get_column_as_string(column)[index]
                for label,column in zip(info["columns"], table.get_column_names())}
    if info["rows"] or table.get_class() != unreal.DataTable.static_class():
        raise ValueError("Only empty ordinary DataTables can be populated")
    rows = json.loads(args["rows"])
    if not isinstance(rows,list) or not rows:
        raise ValueError("Expected a nonempty JSON array")
    names = set()
    for row in rows:
        if not isinstance(row,dict) or set(row) != {"Name", *info["columns"]}:
            raise ValueError("Supply Name and all export columns")
        check_name(row["Name"])
        key = row["Name"].casefold()
        if info["structure"] == "/Script/GameplayTags.GameplayTagTableRow":
            if not isinstance(row["Tag"], str) or not isinstance(row["DevComment"], str):
                raise ValueError("Tag and DevComment must be strings")
            if not all(part.strip() for part in row["Tag"].split(".")):
                raise ValueError("Empty gameplay tag segment")
        if key in names:
            raise ValueError("Duplicate row name")
        names.add(key)
    payload = json.dumps(rows, allow_nan=False, ensure_ascii=False)
    with unreal.ScopedEditorTransaction("AshenMCP populate DataTable"):
        table.modify()
        try:
            ok = table.fill_from_json_string(payload, table.get_row_struct())
            info = table_info(table)
            if not ok or {n.casefold() for n in info["rows"]} != names:
                raise ValueError("UE rejected the table import")
        except Exception:
            for row in list(table.get_row_names()):
                call("RemoveDataTableRow", table, row)
            raise
    return info


def asset_action(name, args):
    path = args["path"]
    if name == "data_asset_create":
        cls = load_bp(args["parent"]).generated_class()
        if not isinstance(unreal.get_default_object(cls), unreal.PrimaryDataAsset):
            raise ValueError("Expected a PrimaryDataAsset Blueprint")
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", cls)
        return create(path, cls, factory).get_path_name()
    asset = project_asset(path, unreal.DataAsset)
    key = args["property"]
    old = asset.get_editor_property(key)
    if name == "data_asset_read":
        return old if type(old) in (bool,int,float,str) else str(old)
    value = json.loads(args["literal"])
    if type(old) is float and type(value) is int:
        value = float(value)
    if type(old) not in (bool,int,float,str) or type(old) != type(value):
        raise ValueError("Expected scalar type " + type(old).__name__)
    if type(value) is float and (not math.isfinite(value) or abs(value) > 3.4e38):
        raise ValueError("Invalid float")
    with unreal.ScopedEditorTransaction("AshenMCP edit DataAsset"):
        asset.modify()
        asset.set_editor_property(key, value)
    return {"before":old,"after":asset.get_editor_property(key)}


def curve_action(name, args):
    path = args["path"]
    row = args.get("row")
    if name == "data_curve_create":
        table = create(path, unreal.CurveTable, unreal.CurveTableFactory())
        if row != "Curve":
            call("RenameCurveTableRow", table, "Curve", row)
    else:
        table = project_asset(path, unreal.CurveTable)
    names = list(map(str, call("GetCurveTableRowNames", table)))
    if row and row not in names:
        raise ValueError("Unknown curve row")
    if name == "data_curve_key":
        if table.get_class() != unreal.CurveTable.static_class():
            raise ValueError("Expected ordinary CurveTable")
        exported = json.loads(call("CurveTableToJson", table))
        entry = next(item for item in exported if item["Name"] == row)
        if any(math.isclose(float(k),args["time"],rel_tol=1e-7,abs_tol=1e-6) for k in entry if k != "Name"):
            raise ValueError("Key time already occupied")
        with unreal.ScopedEditorTransaction("AshenMCP add curve key"):
            table.modify()
            if not call("AddCurveTableKey", table, row, args["time"], args["value"]):
                raise ValueError("Could not add key")
    if name == "data_curve_eval":
        status,value = call("EvaluateCurveTableRow", table, row, args["time"], "AshenMCP")
        return {"value":value,"status":str(status)}
    return {"rows":names,"json":call("CurveTableToJson", table)}


def execute(name, args):
    if "row" in args:
        check_name(args["row"])
    if name.startswith("data_table_"):
        return table_action(name,args)
    if name.startswith("data_asset_"):
        return asset_action(name,args)
    if name.startswith("data_curve_"):
        return curve_action(name,args)
    asset = project_asset(args["path"], (unreal.DataTable, unreal.CurveTable, unreal.DataAsset))
    if not ASSETS.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError("Save failed")
    return asset.get_path_name()
