"""AshenRelay project-local MCP server. UTF-8 JSON-RPC over stdio."""
import json
from pathlib import Path
import sys
import time
import uuid

ROOT = Path(__file__).resolve().parents[2]
sys.dont_write_bytecode = True
sys.path.append(str(Path(__file__).resolve().parent))
import diagnostics
sys.path.append(str(ROOT / "Content" / "Python"))
from ashen_reload import ModuleSet

modules = ModuleSet(lambda message: print("[AshenMCP] " + message, file=sys.stderr, flush=True))
QUEUE = ROOT / "Saved" / "AshenMCP" / "v1_1"
TOOLS = {
    "pie_test_demo": "D08: validate the clean environment first, then capture client viewport screenshots (baseline, Boss warning, co-op break, phase 2, victory) and a PNG frame sequence into new per-run directories during one scripted two-client Boss fight; never clears old captures; stops and verifies restoration.",
    "pie_test_round_edges": "Isolated two-client PIE. Simulate seat changes, a death during reconnect, same-frame Last Ember and grace timeout via server fixtures. No socket disconnect.",
    "pie_test_rounds": "Run three consecutive official rounds with two PIE clients via ready, cancel, rematch, normal movement and attacks. No debug spawn, teleport, damage or healing.",
    "pie_test_lock": "D02-01: run one clean two-client PIE round verifying lock-on priority: with no Lockable target the living teammate is the fallback; with two Lockable targets (a second farther than the teammate) lock and cycle stay on targets and skip the teammate, turn the local camera, and keep control rotation and the other client unchanged; stops and verifies restoration.",
    "pie_test_battle": "D07: run two consecutive complete Boss battles in one clean two-client PIE session, verifying client HUD snapshots, game frame timing, ping and cross-world position deltas, then stop and verify restoration.",
    "pie_test_break": "Run three clean three-world PIE rounds for D06 co-op break: interrupt a Boss warning with both players, one-player failure, downed-contributor interruption, damage window and recovery.",
    "pie_test_boss": "Run two clean three-world PIE rounds for Boss threat, attacks, warnings, phase shift, death, retreat and cover.",
    "pie_test_enemy": "Run D05 three-world chase, damage, phase, death and retarget checks on clean L_ProvingGround.",
    "pie_test_actions": "Run two-client move, dodge, camera isolation and repeated melee checks on L_ProvingGround, then stop PIE.",
    "pie_test_combo": "Check D04 buffered attacks, finisher, dodge interruption and client reactions in clean two-client PIE.",
    "pie_check": "Check an active in-process pair against server player IDs, roles and position deltas.",
    "pie_test_pair": "Start PIE with current settings on a clean map, require two matching snapshots of two clients and one server, then stop and verify restoration.",
    "pie_test_respawn": "Start a clean pair PIE, verify ASC identity/avatar/interface/grant/delegate, D03 strike cost/cooldown/damage, death replication and auto respawn, temporary-state cleanup and cooldown ticking during death, expiry by the 5s automatic respawn and retention across client/server manual respawns, then stop and verify restoration. Covers D01-01, D01-02 and D03 acceptance.",
    "asset_sizes": "Rank saved Content .uasset/.umap sizes, excluding external packages. Optional relative filename filter.",
    "log_summary": "Count severity lines in the last 2 MB of editor log with optional substring filter.",
    "assets": "Search up to 100 project asset/map paths by substring, even offline.",
    "logs": "Read up to 100 matching recent AshenRelay log lines. Defaults to [PIE Net].",
    "status": "Inspect the open map, PIE state and selected actors.",
    "actors": "List loaded editor actors by label or class substring, up to 100.",
    "select_actor": "Select one loaded editor actor by exact object path from actors.",
    "play": "Request PIE with current editor play settings. Check status afterwards.",
    "stop": "Request ending the current PIE session. Check status afterwards.",
    "players": "Inspect characters and local roles in each in-process PIE world.",
}


def schema(name):
    fields = {}
    if name in ("assets", "logs", "actors", "select_actor", "asset_sizes", "log_summary"):
        fields["query"] = {"type": "string", "maxLength": 1024}
    return {"name": name, "description": TOOLS[name], "inputSchema": {
        "type": "object", "properties": fields, "additionalProperties": False,
        "required": ["query"] if name == "select_actor" else []}}


def queue_io(operation):
    # Windows can briefly deny access to a newly renamed response. Never replay
    # the command itself: it may already have mutated the PIE world.
    for attempt in range(6):
        try:
            return operation()
        except PermissionError:
            if attempt == 5:
                raise
            time.sleep(0.02 * (attempt + 1))


def editor_call(name, query):
    QUEUE.mkdir(parents=True, exist_ok=True)
    key = uuid.uuid4().hex
    temp = QUEUE / (key + ".tmp")
    request = QUEUE / (key + ".req")
    reply = QUEUE / (key + ".out")
    try:
        # PIE start/stop can stall the editor tick for more than 6 seconds (first map load, teardown).
        # Keep the request valid long enough that it is not dropped while the editor is busy.
        temp.write_text(json.dumps({"name": name, "query": query,
                                    "expires": time.time() + 30}), encoding="utf-8")
        temp.replace(request)
        deadline = time.monotonic() + 45
        while time.monotonic() < deadline:
            if reply.exists():
                result = json.loads(queue_io(reply.read_bytes))
                if "error" in result:
                    raise RuntimeError(result["error"])
                return result["data"]
            time.sleep(0.08)
        raise TimeoutError("Editor unavailable or busy. Open AshenRelay and check [AshenMCP]. Check state before retrying.")
    finally:
        for path in (request, temp, reply):
            queue_io(lambda: path.unlink(missing_ok=True))


def test_suite(folder, budget_ms):
    checks = {"performance": editor_call("perf_budget", {"budget_ms": budget_ms})}
    for test in ("test_dependencies", "test_blueprints"):
        checks[test] = editor_call(test, {"folder": folder})
    passed = all(check["passed"] for check in checks.values())
    output = QUEUE.parent / "Reports" / (uuid.uuid4().hex + ".json")
    output.parent.mkdir(parents=True, exist_ok=True)
    report = {"passed": passed, "report": str(output), "folder": folder, "checks": checks}
    temp = output.with_suffix(".tmp")
    temp.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    temp.replace(output)
    return report


def call(name, args):
    import ashen_commands
    import ashen_spec
    if name in ashen_commands.COMMANDS:
        ashen_commands.validate(name, args)
        if name == "test_suite":
            return test_suite(**args)
        return editor_call(name, args)
    if name in ashen_spec.SPECS:
        ashen_spec.validate(name, args)
        return editor_call(name, args)
    spec = schema(name)["inputSchema"]
    if not isinstance(args, dict) or args.keys() - spec["properties"].keys():
        raise ValueError("Invalid arguments")
    query = args.get("query", "[PIE Net]" if name == "logs" else "")
    if not isinstance(query, str) or len(query) > 1024 or (name == "select_actor" and not query):
        raise ValueError("Invalid query")
    if name == "pie_check":
        return diagnostics.network_report(editor_call("pie_snapshot", {}))
    if name == "pie_test_pair":
        return diagnostics.test_pair(editor_call)
    if name == "pie_test_actions":
        return diagnostics.test_actions(editor_call)
    if name == "pie_test_combo":
        return diagnostics.test_actions(editor_call, combo=True)
    if name == "pie_test_enemy":
        return diagnostics.test_actions(editor_call, enemy=True)
    if name == "pie_test_boss":
        return diagnostics.test_boss(editor_call)
    if name == "pie_test_break":
        return diagnostics.test_break(editor_call)
    if name == "pie_test_battle":
        return diagnostics.test_battle(editor_call)
    if name == "pie_test_demo":
        return diagnostics.test_demo(editor_call)
    if name == "pie_test_round_edges":
        return diagnostics.test_round_edges(editor_call)
    if name == "pie_test_rounds":
        return diagnostics.test_rounds(editor_call)
    if name == "pie_test_lock":
        return diagnostics.test_lock(editor_call)
    if name == "pie_test_respawn":
        return diagnostics.test_respawn(editor_call)
    if name == "asset_sizes":
        return diagnostics.asset_sizes(ROOT / "Content", query)
    if name == "log_summary":
        return diagnostics.log_summary(ROOT / "Saved/Logs/AshenRelay.log", query)
    if name == "assets":
        matches = []
        for path in (ROOT / "Content").rglob("*"):
            if path.suffix.lower() not in (".umap", ".uasset"):
                continue
            relative = path.relative_to(ROOT / "Content")
            if relative.parts[0].startswith("__"):
                continue
            asset = "/Game/" + relative.with_suffix("").as_posix()
            if query.casefold() in asset.casefold():
                matches.append(asset)
            if len(matches) == 100:
                break
        return matches
    if name == "logs":
        with (ROOT / "Saved/Logs/AshenRelay.log").open("rb") as log:
            log.seek(max(0, log.seek(0, 2) - 2_000_000))
            lines = log.read().decode("utf-8", "replace").splitlines()
        return [line[:800] for line in lines if query.casefold() in line.casefold()][-100:]
    return editor_call(name, query)


def handle(message):
    if "id" not in message:
        return
    response = {"jsonrpc": "2.0", "id": message["id"]}
    method = message.get("method")
    params = message.get("params") or {}
    if method in ("tools/list", "tools/call"):
        try:
            modules.refresh()
            import ashen_commands
            import ashen_spec
        except Exception as exc:
            return {**response, "error": {"code": -32603, "message": str(exc)}}
    if method == "initialize":
        versions = ("2024-11-05", "2025-03-26", "2025-06-18", "2025-11-25")
        version = params.get("protocolVersion")
        result = {"protocolVersion": version if version in versions else versions[-1],
                  "capabilities": {"tools": {}},
                  "serverInfo": {"name": "ashenrelay", "version": "2.0.0-beta.26"}}
    elif method == "ping":
        result = {}
    elif method == "tools/list":
        result = {"tools": [schema(name) for name in TOOLS] +
                           [ashen_spec.spec(name) for name in ashen_spec.SPECS] +
                           [ashen_commands.spec(name) for name in ashen_commands.COMMANDS]}
    elif method == "tools/call":
        try:
            data = call(params["name"], params.get("arguments", {}))
            result = {"content": [{"type": "text", "text": json.dumps(data, ensure_ascii=False)}]}
        except Exception as exc:
            result = {"isError": True, "content": [{"type": "text", "text": str(exc)}]}
    else:
        return {**response, "error": {"code": -32601, "message": "Unknown method"}}
    return {**response, "result": result}


if __name__ == "__main__":
    for line in sys.stdin.buffer:
        try:
            response = handle(json.loads(line))
        except (ValueError, TypeError, AttributeError):
            response = {"jsonrpc": "2.0", "id": None,
                        "error": {"code": -32600, "message": "Invalid request"}}
        if response:
            print(json.dumps(response), flush=True)
