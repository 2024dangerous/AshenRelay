"""Commandlet smoke test for the native UHT binding and graph traversal."""
import json
from pathlib import Path
import re
import unreal


def verify():
    args = unreal.SystemLibrary.get_command_line()
    marker = re.search(r"-AshenMarker=[^\r\n]*?bridge-([a-f0-9]{32})\.ok", args)
    if not marker:
        raise ValueError("Missing bridge test token")
    bp = unreal.EditorAssetLibrary.load_asset("/Game/AshenMCP_Test/BP_GraphProbe")
    graph = unreal.BlueprintEditorLibrary.find_graph(bp, "TestReturn")
    result = json.loads(unreal.AshenBridgeLibrary.audit_graph(graph))
    if result["backend"] != "native" or result["graph"] != graph.get_path_name() or result["links"] < 1:
        raise RuntimeError("Unexpected native graph result: " + str(result))
    folder = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())) / "AshenMCP"
    folder.mkdir(exist_ok=True, parents=True)
    (folder / f"bridge-{marker[1]}.ok").write_text(json.dumps(result), encoding="utf-8")


verify()
