"""Host-side checks. Keep polling and filesystem scans off Unreal's game thread."""
from collections import Counter
import math
import time


def network_report(worlds):
    owners = {}
    servers = []
    rows = {}
    slots = {}
    state_classes = {}
    issues = []
    if len(worlds) != 3:
        issues.append("Expected three in-process PIE worlds")
    for world, characters in worlds.items():
        players = [p for p in characters if p["player_id"] is not None]
        by_id = {p["player_id"]:p for p in players}
        rows[world] = by_id
        slots[world] = {pid: p.get("player_slot") for pid, p in by_id.items()}
        state_classes[world] = sorted({str(p.get("player_state")) for p in players})
        if len(players) != 2 or len(by_id) != 2:
            issues.append(f"{world}: expected two distinct player IDs")
            continue
        if all("ROLE_AUTHORITY" in p["role"] and not p["local"] for p in players):
            servers.append(world)
            continue
        local = [p for p in players if p["local"] and "ROLE_AUTONOMOUS_PROXY" in p["role"]]
        remote = [p for p in players if not p["local"] and "ROLE_SIMULATED_PROXY" in p["role"]]
        if len(local) != 1 or len(remote) != 1:
            issues.append(f"{world}: expected one local autonomous and one remote simulated pawn")
            continue
        owners[world] = local[0]["player_id"]
    offsets = {}
    if len(servers) != 1:
        issues.append("Expected one server world with two authority characters")
    else:
        server = rows[servers[0]]
        server_slots = slots[servers[0]]
        if set(owners.values()) != set(server) or len(owners) != 2:
            issues.append("Client owners do not cover both server player IDs")
        for world in owners:
            if rows[world].keys() != server.keys():
                issues.append(f"{world}: replicated IDs differ from server")
                continue
            if any(slot is not None for slot in server_slots.values()) and slots[world] != server_slots:
                issues.append(f"{world}: replicated player slots differ from server")
            offsets[world] = {str(pid):round(math.dist(p["position"], rows[world][pid]["position"]), 3)
                              for pid, p in server.items()}
    return {"passed":not issues, "issues":issues, "server_worlds":servers,
            "local_players":owners, "position_deltas_cm":offsets,
            "player_slots":{world: {str(pid): slot for pid, slot in row.items()} for world, row in slots.items()},
            "player_state_classes":{world: classes for world, classes in state_classes.items()}}


def test_pair(editor_call):
    def request(name):
        return editor_call(name, {} if name in ("pie_snapshot", "dirty_packages") else "")

    status = request("status")
    if status["playing"] or not status["map"] or any(request("dirty_packages").values()):
        raise RuntimeError("Requires a saved map, clean packages and no active PIE")
    request("play")
    deadline = time.monotonic() + 25
    consecutive = 0
    report = {"passed":False, "issues":["PIE did not start"]}
    try:
        while time.monotonic() < deadline:
            worlds = request("pie_snapshot")
            report = network_report(worlds)
            consecutive = consecutive + 1 if report["passed"] else 0
            if consecutive >= 2:
                break
            time.sleep(0.2)
        if consecutive == 1:
            report["issues"].append("Only one successful snapshot before timeout")
            report["passed"] = False
        report["consecutive_matches"] = consecutive
    finally:
        if request("status")["playing"]:
            request("stop")
        deadline = time.monotonic() + 12
        while time.monotonic() < deadline:
            current = request("status")
            if not current["playing"] and current["map"] == status["map"]:
                break
            time.sleep(0.2)
        else:
            raise RuntimeError("Could not verify PIE shutdown and original editor map")
    return {**report, "restored_map":status["map"]}


_RESPAWN_FIELDS = (
    "pawn", "pawn_path", "pawn_class", "role", "local", "slot", "player_state", "player_state_path",
    "asc_pawn", "asc_state", "asc_owner", "asc_avatar", "ps_owner", "has_connection",
    "ability_count", "startup_grant_count", "callback_bind_count", "activation_callback_count",
    "health", "max_health", "stamina", "max_stamina")


def _respawn_rows(worlds):
    """Per-world, per-PlayerId view used to compare pawns and ASC state across respawn rounds."""
    result = {}
    for world, characters in worlds.items():
        result[world] = {
            str(p["player_id"]): {**{key: p.get(key) for key in _RESPAWN_FIELDS}, "slot": p.get("player_slot")}
            for p in characters if p["player_id"] is not None}
    return result


def _asc_ready(rows):
    """True when every player in every world has the bound ASC and the single replicated starter ability."""
    if len(rows) != 3 or any(len(row) != 2 for row in rows.values()):
        return False
    for row in rows.values():
        for entry in row.values():
            if not (entry["asc_state"] and entry["asc_state"] == entry["asc_pawn"]
                    and entry["asc_owner"] == entry["player_state_path"]
                    and entry["asc_avatar"] == entry["pawn_path"]
                    and entry["callback_bind_count"] == 1):
                return False
            # The starter ability is ServerOnly: replicated to the owning client, not to simulated proxies.
            if "ROLE_SIMULATED_PROXY" in entry["role"]:
                if entry["ability_count"] not in (0, 1):
                    return False
            elif entry["ability_count"] != 1:
                return False
    return True


def _wait_respawn(editor_call, previous, deadline, require_new_pawn):
    """Poll until the pair is valid twice in a row, optionally requiring every pawn to be replaced."""
    last = None
    consecutive = 0
    while time.monotonic() < deadline:
        worlds = editor_call("pie_snapshot", {})
        report = network_report(worlds)
        rows = _respawn_rows(worlds)
        if require_new_pawn and report["passed"]:
            for world, row in rows.items():
                for pid, entry in row.items():
                    old = previous.get(world, {}).get(pid) if previous else None
                    if old is None or old["pawn"] == entry["pawn"]:
                        report["issues"].append(f"{world}: player {pid} does not have a new pawn")
            report["passed"] = not report["issues"]
        if report["passed"] and not _asc_ready(rows):
            report["issues"].append("ASC binding/ability replication not ready on every world")
            report["passed"] = False
        consecutive = consecutive + 1 if report["passed"] else 0
        last = (worlds, report, rows)
        if consecutive >= 2:
            return last, True
        time.sleep(0.2)
    return last, False


def _respawn_round_issues(previous, rows, report, label):
    issues = [f"{label}: {issue}" for issue in report["issues"]]
    server_worlds = set(report.get("server_worlds", []))
    for world, row in rows.items():
        for pid, entry in row.items():
            old = previous.get(world, {}).get(pid) if previous else None
            if old is None:
                issues.append(f"{label}: {world}: player {pid} missing in previous snapshot")
                continue
            if old["slot"] != entry["slot"]:
                issues.append(f"{label}: {world}: player {pid} slot changed {old['slot']} -> {entry['slot']}")
            if "AshenRelayPlayerState" not in str(entry["player_state"]):
                issues.append(f"{label}: {world}: player {pid} PlayerState is {entry['player_state']}")
            if "AshenRelayCharacter" not in str(entry["pawn_class"]):
                issues.append(f"{label}: {world}: player {pid} Pawn is {entry['pawn_class']}")
            if entry["slot"] in (None, -1):
                issues.append(f"{label}: {world}: player {pid} has no PlayerSlot")

            # D01-02: one persistent ASC per player, owned by PlayerState, acting through the current avatar,
            # reachable through both IAbilitySystemInterface implementations, with a single grant/bind.
            if not entry["asc_state"] or entry["asc_state"] != entry["asc_pawn"]:
                issues.append(f"{label}: {world}: player {pid} ASC interfaces differ pawn={entry['asc_pawn']} state={entry['asc_state']}")
            if entry["asc_owner"] != entry["player_state_path"]:
                issues.append(f"{label}: {world}: player {pid} ASC owner {entry['asc_owner']} != {entry['player_state_path']}")
            if entry["asc_avatar"] != entry["pawn_path"]:
                issues.append(f"{label}: {world}: player {pid} ASC avatar {entry['asc_avatar']} != pawn {entry['pawn_path']}")
            simulated = "ROLE_SIMULATED_PROXY" in entry["role"]
            # Only the local owner PlayerState on each client has a PlayerController owner + connection; remote
            # PlayerStates are replicated without an owner chain (Mixed replication only needs it for the owner).
            if not simulated:
                if "PlayerController" not in str(entry["ps_owner"]):
                    issues.append(f"{label}: {world}: player {pid} PlayerState owner is {entry['ps_owner']}")
                if not entry["has_connection"]:
                    issues.append(f"{label}: {world}: player {pid} owning PlayerController has no net connection")
            if simulated:
                if entry["ability_count"] not in (0, 1):
                    issues.append(f"{label}: {world}: player {pid} granted ability count {entry['ability_count']}")
            elif entry["ability_count"] != 1:
                issues.append(f"{label}: {world}: player {pid} granted ability count {entry['ability_count']}")
            if entry["callback_bind_count"] != 1:
                issues.append(f"{label}: {world}: player {pid} ability callback bind count {entry['callback_bind_count']}")
            if world in server_worlds:
                if entry["startup_grant_count"] != 1:
                    issues.append(f"{label}: {world}: player {pid} startup grant count {entry['startup_grant_count']}")
            elif entry["startup_grant_count"] != 0:
                issues.append(f"{label}: {world}: client player {pid} ran the grant path ({entry['startup_grant_count']})")
            if old["asc_state"] != entry["asc_state"]:
                issues.append(f"{label}: {world}: player {pid} ASC instance changed {old['asc_state']} -> {entry['asc_state']}")
            if old["activation_callback_count"] > entry["activation_callback_count"]:
                issues.append(f"{label}: {world}: player {pid} activation callback count went backwards")
    return issues


def _health_issues(rows, expected, label):
    issues = []
    for world, row in rows.items():
        for pid, entry in row.items():
            if entry["health"] is None or abs(entry["health"] - expected) > 0.01:
                issues.append(f"{label}: {world}: player {pid} health {entry['health']} != {expected}")
            if entry["max_health"] is None or abs(entry["max_health"] - 100.0) > 0.01:
                issues.append(f"{label}: {world}: player {pid} max health {entry['max_health']}")
            if entry["stamina"] is None or abs(entry["stamina"] - 100.0) > 0.01:
                issues.append(f"{label}: {world}: player {pid} stamina {entry['stamina']}")
    return issues


def _wait_health(editor_call, expected, deadline):
    """Wait until every world reports the probed Health while MaxHealth/Stamina stay at their defaults."""
    last = None
    consecutive = 0
    while time.monotonic() < deadline:
        worlds = editor_call("pie_snapshot", {})
        rows = _respawn_rows(worlds)
        last = rows
        ok = len(rows) == 3 and all(len(row) == 2 for row in rows.values()) and not _health_issues(rows, expected, "probe")
        consecutive = consecutive + 1 if ok else 0
        if consecutive >= 2:
            return rows, True
        time.sleep(0.2)
    return last, False


def _activation_issues(rows, previous, report, label, trigger):
    """One server activation per player must add exactly one callback on the server and none on clients."""
    issues = []
    if len(trigger) != 2 or not all(item.get("activated") for item in trigger):
        issues.append(f"{label}: expected two successful activations, got {trigger}")
    server_worlds = set(report.get("server_worlds", []))
    for world, row in rows.items():
        for pid, entry in row.items():
            old = previous.get(world, {}).get(pid) if previous else None
            if old is None:
                issues.append(f"{label}: {world}: player {pid} missing in previous snapshot")
                continue
            delta = (entry["activation_callback_count"] or 0) - (old["activation_callback_count"] or 0)
            if world in server_worlds and delta != 1:
                issues.append(f"{label}: {world}: player {pid} activation callback delta {delta}, expected 1")
            if world not in server_worlds and delta != 0:
                issues.append(f"{label}: {world}: client player {pid} activation callback delta {delta}, expected 0")
    return issues


def _activate_and_validate(editor_call, previous, label, rounds, issues):
    """Activate the starter ability once per player and return the validated snapshot rows."""
    trigger = editor_call("pie_asc_activate", {})
    time.sleep(0.25)
    worlds = editor_call("pie_snapshot", {})
    report = network_report(worlds)
    rows = _respawn_rows(worlds)
    rounds[label] = {"triggered": trigger, "rows": rows, "report": report}
    issues.extend(_activation_issues(rows, previous, report, label, trigger))
    issues.extend(_respawn_round_issues(previous, rows, report, label))
    return rows


def test_respawn(editor_call):
    """D01-01/D01-02 acceptance: pair PIE, client/server respawns, ASC identity/avatar/interface/grant/delegate/attribute checks."""
    def request(name, args=None):
        return editor_call(name, args if args is not None else {})

    status = request("status")
    if status["playing"] or not status["map"] or any(request("dirty_packages").values()):
        raise RuntimeError("Requires a saved map, clean packages and no active PIE")

    issues = []
    rounds = {}
    try:
        request("play")
        base, ok = _wait_respawn(editor_call, None, time.monotonic() + 25, False)
        if not ok:
            _, base_report, _ = base if base else ({}, {"passed": False, "issues": ["No snapshot"]}, {})
            issues.extend(["baseline: " + issue for issue in base_report["issues"]] or ["baseline: PIE pair did not stabilise"])
            return {"passed": False, "issues": issues}
        _, base_report, base_rows = base
        rounds["baseline"] = {"rows": base_rows, "report": base_report}
        issues.extend(_respawn_round_issues(base_rows, base_rows, base_report, "baseline"))
        issues.extend(_health_issues(base_rows, 100.0, "baseline"))

        # Attribute replication + RepNotify probe: lowering Health on the server must reach both clients.
        health_trigger = request("pie_asc_health", {"health": 77.0})
        rounds["health_probe"] = {"triggered": health_trigger}
        health_rows, health_ok = _wait_health(editor_call, 77.0, time.monotonic() + 8)
        if not health_ok:
            issues.append("health_probe: clients did not converge to Health=77")
        if health_rows:
            issues.extend(_health_issues(health_rows, 77.0, "health_probe"))
            probe_worlds = request("pie_snapshot", {})
            issues.extend(_respawn_round_issues(base_rows, _respawn_rows(probe_worlds), network_report(probe_worlds), "health_probe"))
        previous = health_rows or base_rows

        # Activation 0 -> client-triggered respawn -> activation 1 -> server-triggered respawn -> activation 2.
        # Each activation must add exactly one callback on the server and none on clients.
        previous = _activate_and_validate(editor_call, previous, "activation_0", rounds, issues)

        triggered = request("pie_respawn", {"source": "client"})
        rounds["client_respawn"] = {"triggered": triggered}
        if len(triggered) != 2:
            issues.append(f"client_respawn: expected two triggered controllers, got {len(triggered)}")
        result, ok = _wait_respawn(editor_call, previous, time.monotonic() + 20, True)
        if not ok:
            _, round_report, rows = result if result else ({}, {"passed": False, "issues": ["No snapshot"]}, {})
            issues.append("client_respawn: pair with new pawns did not stabilise")
            issues.extend(f"client_respawn: {issue}" for issue in round_report["issues"])
            rounds["client_respawn"].update({"rows": rows, "report": round_report})
            previous = None
        else:
            _, round_report, rows = result
            rounds["client_respawn"].update({"rows": rows, "report": round_report})
            issues.extend(_respawn_round_issues(previous, rows, round_report, "client_respawn"))
            issues.extend(_health_issues(rows, 77.0, "client_respawn"))
            previous = _activate_and_validate(editor_call, rows, "activation_1", rounds, issues)

        if previous is not None:
            triggered = request("pie_respawn", {"source": "server"})
            rounds["server_respawn"] = {"triggered": triggered}
            if len(triggered) != 2:
                issues.append(f"server_respawn: expected two triggered controllers, got {len(triggered)}")
            result, ok = _wait_respawn(editor_call, previous, time.monotonic() + 20, True)
            if not ok:
                _, round_report, rows = result if result else ({}, {"passed": False, "issues": ["No snapshot"]}, {})
                issues.append("server_respawn: pair with new pawns did not stabilise")
                issues.extend(f"server_respawn: {issue}" for issue in round_report["issues"])
                rounds["server_respawn"].update({"rows": rows, "report": round_report})
            else:
                _, round_report, rows = result
                rounds["server_respawn"].update({"rows": rows, "report": round_report})
                issues.extend(_respawn_round_issues(previous, rows, round_report, "server_respawn"))
                issues.extend(_health_issues(rows, 77.0, "server_respawn"))
                _activate_and_validate(editor_call, rows, "activation_2", rounds, issues)
    finally:
        if request("status")["playing"]:
            request("stop")
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            current = request("status")
            if not current["playing"] and current["map"] == status["map"]:
                break
            time.sleep(0.2)
        else:
            issues.append("Could not verify PIE shutdown and original editor map")

    return {"passed": not issues, "issues": issues, "restored_map": status["map"],
            "source_order": ["client", "server"], "rounds": rounds}


def asset_sizes(content, query):
    files = []
    skipped = 0
    for path in content.rglob("*"):
        if path.suffix.lower() not in (".uasset", ".umap"):
            continue
        relative = path.relative_to(content)
        if relative.parts[0].startswith("__") or query.casefold() not in relative.as_posix().casefold():
            continue
        try:
            size = path.stat().st_size
        except OSError:
            skipped += 1
            continue
        files.append((size, relative.as_posix()))
    files.sort(reverse=True)
    return {"count":len(files), "skipped":skipped, "total_bytes":sum(size for size, _ in files),
            "largest":[{"file":name, "bytes":size} for size, name in files[:25]]}


def log_summary(path, query):
    with path.open("rb") as log:
        log.seek(max(0, log.seek(0, 2) - 2_000_000))
        lines = log.read().decode("utf-8", "replace").splitlines()
    counts = Counter()
    examples = []
    for line in lines:
        if query.casefold() not in line.casefold():
            continue
        for severity in ("Fatal", "Error", "Warning"):
            if ": " + severity + ":" in line:
                counts[severity] += 1
                examples.append(line[:500])
                break
    return {"counts":dict(counts), "recent":examples[-15:]}
