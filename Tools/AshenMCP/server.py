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
    "pie_test_skill": "D12-01..D12-08: requires clean L_ProvingGround and inactive PIE. Starts two-client PIE; with the default login gate the suite registers and signs in one account per client, with -AshenNoLogin it uses the pre-seated lobby. suite=main (default) checks HUD first-skill and second-skill name/cost/ready, casts slot 0 Ember Nova (AoE 30 stamina/5 s; applies a 6 s Ember Mark) and slot 1 Cinder Lance (lane 25 stamina/4 s; Ember Mark resonance deals 60 instead of 40, consumes the mark and triggers Ember Echo: +10 stamina to both living seated players) to damage the Boss and complete the co-op break, verifies replicated cues, Ember Echo stamina, Ember Mark in Boss rows/HUD, cooldown and low-stamina rejections, then an unmarked Cinder Lance for base 40 without Ember Echo; checks the Q skills: slot 0 Ember Mend (self + 520 cm teammate restore 30 stamina, cost 20, 8 s cooldown) and its Ember Ward (4 s -30% incoming damage, verified by a 20 probe dropping to 14 and expiring back to 20, with replicated Ember Ward state and HUD Ward x.xs on both local/teammate panels, clearing on expiry), slot 1 Cinder Flare (520 cm / +-70 degree cone deals 20 to an unmarked target, cost 15, 6 s cooldown), their HUD fields, cooldown/low-stamina rejections and cue counters; finally reapplies Ember Mark and checks Cinder Flare resonance (deals 30, consumes the mark, triggers Ember Echo +10 each, 80/95 stamina and HUD). suite=edges starts a fresh PIE session and covers: E/Q and skill/skill2 casts rejected while Downed/Stunned/Combo tags or dead (no cost, cue or cooldown); manual respawn clearing temporary tags and Ember Ward while keeping E/Q cooldowns (HUD + GAS active effect counts) and rejecting casts still on cooldown; auto respawn after death clearing Ember Ward, keeping the remaining Ember Mend cooldown and rejecting a recast; stamina caps on Ember Mend/Ember Echo heals (95 + 10 stays at 100); ordinary melee enemy trades (Nova 30 + mark, Ember Mend ward reducing its Jab from 10 to 7, marked Lance 60 + Ember Echo, lethal marked Lance with no Ember Echo, unmarked Flare 20 and Lance 40); and key_e/key_q injected through the owning PlayerController input stack driving the real E/Q bindings; finally Boss Broken x resonance stacking (Nova 45, marked Lance 90 while Ember Ward is active and does not weaken outgoing damage). suite=all runs main then edges. Stops and verifies restoration.",
    "pie_test_grip": "D14-01/D14-02: requires clean L_ProvingGround and inactive PIE. Starts four two-client PIE sessions (auto register/login under the default gate, or the -AshenNoLogin seats). Each session drives the Boss to phase two (opening Quake resolve, seat 1 combo -> Cleave resolve, seat 0 combo -> Shift at 100 HP) while seat 1 retreats far and seat 0 stays in melee range, then expects a 2.2 s Ember Grip warning on seat 1 (action Grip, 160 radius, 24-segment client ring, focus 1, no Break counters, dedicated GripStart 14 cue on clients only while authority stays sfx 0 / kind -1). Scenario success: seat 0's basic hit rescues seat 1 (Recover, grip_rescued 1, grip_failed/interrupted 0, Boss -20, victim undamaged, break_count/progress/interrupted 0, GripEnd 15 cue on clients only). Scenario failure: both clients HUD show boss_action Grip, radius 160, cone false, local_in_boss_warning true; both client viewports are captured during the Grip banner and after it clears and their red-banner pixel ratios must be >= 0.25 and <= 0.05; the warning expires into Recover with grip_failed 1, landed +1, seat 1 taking 30 BossAttack damage and the GripEnd 15 cue. Scenario interrupt: defeat_player seat 0 mid-warning sets grip_interrupted 1, then resolves with victim taking 30 damage, GripEnd 15 on clients only, grip_failed 0. Scenario latency: applies 60 ms NetEmulation.PktLag before the setup and still expects a single rescue (grip_rescued 1, Boss -20, victim undamaged, GripEnd 15), then resets emulation. Stops PIE, verifies map restoration and clean packages.",
    "pie_test_lag": "D11-05: requires clean L_ProvingGround and inactive PIE. Starts two-client PIE (auto register/login under the default gate, or the -AshenNoLogin seats), applies engine packet emulation on all three PIE worlds via pie_net_emulation, and checks under 60 ms latency: Ember Requiem (energy probe 100, stamina probe 40) spends 100 energy once (100->0), heals caster 40->80, wards both seats, plays its Kind 4 FX exactly once (cue count 1 on clients, 0 on authority) and clears the FX after 0.35 s with no damage floater; then under 120 ms latency + 5% packet loss: a basic attack on the probe target (action target) deals 20 once (100->80), charges +10 Ember Energy once (0->10), delivers exactly one reliable PlayerBasic 20 floater to both clients and never duplicates or leaves FX after settling. Resets emulation, stops PIE and verifies restoration.",
    "pie_test_ultimate": "D12-09/D12-11/D11-02: requires clean L_ProvingGround, inactive PIE and -AshenAllowManualRespawn (Boss fixture). Starts two-client PIE (auto register/login under the default gate, or the -AshenNoLogin seats) and verifies 4 granted abilities per seat; Ember Energy 0..100 replication, pie_asc_energy probe setting/clamping (150 -> 100), HUD energy fields, ultimate name/cost/cooldown/ready for both seats, rejections while dead and after auto-respawn clearing Ember Energy to 0; then on the Boss checks basic attack +10, Ember Nova hit +15 (25/100) and rejection of the R ultimate at 25 energy; refills to 100/100, lowers stamina to 40/50 and injects the real R key: Ember Requiem (slot 0) deals 40 (190->150), applies a 6 s Ember Mark, heals +40 stamina and grants 4 s Ember Ward to both seats, spends 100 Ember Energy (0), starts its 12 s cooldown, plays Kind 4 FX (112 ring instances) on both clients only and shows PlayerUltimate Kind 5 40 floaters; waits for the 4 s Ember Ward to expire before the Ember Mark (Boss rows and HUD Wards off while the mark is still active); then Cinder Cataclysm (slot 1 via ultimate action) deals 90 to the marked Boss (150->60), consumes the mark, triggers Ember Echo (+10 stamina 90/100 and +10 Ember Energy 10/10), spends 100 Ember Energy, starts its 10 s cooldown, plays Kind 5 FX (46 cone instances) and shows Kind 5 90 floaters; rejects the R key at 100 Ember Energy while on cooldown; re-marks a 30 HP Boss with Ember Nova and waits for the natural 6 s Ember Mark expiry (Boss rows and HUD mark cleared); starts a fresh PIE session, probes energy 40/100 before the Boss, breaks the Boss with basic attacks (Broken), then casts Ember Nova (200->155, mark) and Cinder Cataclysm while Broken and marked: 60 x 1.5 x 1.5 = 135 (155->20), Broken cleared into Shift, Ember Echo +10 stamina/+10 energy on both seats and matching HUD floaters/energy/stamina/cooldown. Stops PIE, verifies restoration and clean packages.",
    "pie_test_feedback": "D11-01/D11-03/D11-04: requires clean L_ProvingGround and inactive PIE. Starts two-client PIE (auto register/login under the default gate, or the -AshenNoLogin seats) and checks authoritative hit feedback, animation cues, sound cues and camera shake on both clients: basic attack on a probe target (20, PlayerBasic), Ember Nova skill hit (30, PlayerSkill), pie_asc_damage probe (8, Debug), an ordinary enemy Jab on a player (10, EnemyMelee), an enraged Heavy after Nova+Lance (18, EnemyMelee, Stagger/Heavy cues) and a Boss Quake on both staged players (16, BossAttack). Each floater appears once on both clients HUD snapshots (hit_feedback_total increments once, last_amount/last_kind match, active count >= 1) and expires after about 1.1 s without residue; client-only sound cue counters and kinds (PlayerSwing/PlayerSkill/PlayerHit/EnemySwing/EnemyHeavy/BossWarning/BossImpact) are asserted on clients while authority worlds stay 0; each damaged local pawn plays a hit reaction clip and a local camera shake with sticky peak > 0.03 (non-local pawns do not shake, shake decays back to 0); the Boss warning snapshot (radius 300, cone false, local danger, 60-segment ring) clears after impact. Requires -AshenAllowManualRespawn for the enemy and Boss fixtures.",
    "pie_test_login": "D10-01/D12-11: requires clean L_ProvingGround and default login requirement (no -AshenNoLogin). Two clients start unsigned spectators; registers accounts, checks salted store without plaintext, wrong password/duplicate register/active duplicate rejection, ready+combat, then before the leave both seats approach the Boss, slot 1 casts Cinder Flare after stamina (65) and energy (60) probes and slot 0 casts Ember Mend (Ember Ward on both seats, stamina 100/80); seat leave, fresh-identity replace, then same-account login restoring the saved seat/PlayerState inside grace with its Q cooldown, stamina 80, energy 60 and 4 s Ember Ward still active and matching on the HUD of both clients; stops and verifies restoration.",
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
    if name == "pie_test_skill":
        fields["suite"] = {"type": "string", "enum": ["main", "edges", "all"]}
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
    if name == "pie_test_login":
        return diagnostics.test_login(editor_call)
    if name == "pie_test_skill":
        suite = args.get("suite", "main")
        if suite not in ("main", "edges", "all"):
            raise ValueError("Invalid suite")
        return diagnostics.test_skill(editor_call, suite=suite)
    if name == "pie_test_feedback":
        return diagnostics.test_feedback(editor_call)
    if name == "pie_test_ultimate":
        return diagnostics.test_ultimate(editor_call)
    if name == "pie_test_lag":
        return diagnostics.test_lag(editor_call)
    if name == "pie_test_grip":
        return diagnostics.test_grip(editor_call)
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
                  "serverInfo": {"name": "ashenrelay", "version": "2.0.0-beta.41"}}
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
