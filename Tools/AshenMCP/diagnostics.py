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
    "health", "max_health", "stamina", "max_stamina",
    "dead", "dead_tag", "temp_tags", "cooldown_remaining", "active_effects")


def _respawn_rows(worlds):
    """Per-world, per-PlayerId view used to compare pawns and ASC state across respawn rounds."""
    result = {}
    for world, characters in worlds.items():
        result[world] = {
            str(p["player_id"]): {**{key: p.get(key) for key in _RESPAWN_FIELDS}, "slot": p.get("player_slot")}
            for p in characters if p["player_id"] is not None}
    return result


def _asc_ready(rows):
    """True when every player in every world has the bound ASC and the single replicated strike ability."""
    if len(rows) != 3 or any(len(row) != 2 for row in rows.values()):
        return False
    for row in rows.values():
        for entry in row.values():
            if not (entry["asc_state"] and entry["asc_state"] == entry["asc_pawn"]
                    and entry["asc_owner"] == entry["player_state_path"]
                    and entry["asc_avatar"] == entry["pawn_path"]
                    and entry["callback_bind_count"] == 1):
                return False
            # The strike ability is ServerOnly: replicated to the owning client, not to simulated proxies.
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


def _state_problems(rows, report, label, *, health=None, stamina=None, max_health=None, max_stamina=None,
                    dead=None, dead_tag=None, temp_tags=None, active_effects=None, cooldown_range=None,
                    scope="all"):
    """Check replicated attributes (all worlds) and GAS-only fields (scope server/owner) by world and player."""
    issues = []
    server_worlds = set(report.get("server_worlds", []))
    for world, row in rows.items():
        is_server = world in server_worlds
        for pid, entry in row.items():
            role = str(entry.get("role"))
            if scope == "server" and not is_server:
                continue
            if scope == "owner" and not (is_server or "AUTONOMOUS_PROXY" in role):
                continue
            for key, expected in (("health", health), ("max_health", max_health),
                                  ("stamina", stamina), ("max_stamina", max_stamina),
                                  ("temp_tags", temp_tags), ("active_effects", active_effects)):
                if expected is None:
                    continue
                value = entry.get(key)
                if value is None or abs(float(value) - float(expected)) > 0.01:
                    issues.append(f"{label}: {world}: player {pid} {key} {value} != {expected}")
            for key, expected in (("dead", dead), ("dead_tag", dead_tag)):
                if expected is None:
                    continue
                value = entry.get(key)
                if value is None or bool(value) != expected:
                    issues.append(f"{label}: {world}: player {pid} {key} {value} != {expected}")
            if cooldown_range is not None:
                value = entry.get("cooldown_remaining")
                low, high = cooldown_range
                if value is None or not low <= value <= high:
                    issues.append(f"{label}: {world}: player {pid} cooldown_remaining {value} not in [{low}, {high}]")
    return issues


def _activation_problems(previous, rows, report, label, expected_server_delta):
    """Each successful server activation adds one callback on the server and none on clients."""
    issues = []
    server_worlds = set(report.get("server_worlds", []))
    for world, row in rows.items():
        for pid, entry in row.items():
            old = previous.get(world, {}).get(pid) if previous else None
            if old is None:
                issues.append(f"{label}: {world}: player {pid} missing in previous snapshot")
                continue
            delta = (entry["activation_callback_count"] or 0) - (old["activation_callback_count"] or 0)
            wanted = expected_server_delta if world in server_worlds else 0
            if delta != wanted:
                issues.append(f"{label}: {world}: player {pid} activation callback delta {delta}, expected {wanted}")
    return issues


def _trigger_problems(trigger, label, field, expected):
    if not isinstance(trigger, list) or len(trigger) != 2:
        return [f"{label}: expected two server probe rows, got {trigger!r}"]
    problems = []
    for item in trigger:
        if bool(item.get(field)) != expected:
            problems.append(f"{label}: player {item.get('player_id')} {field} {item.get(field)} != {expected}")
    return problems


def _first_server_respawn(editor_call, server_world, previous_rows, deadline):
    """Poll until the server shows new, alive, full-health pawns; returns (rows, report) or None."""
    old_pawns = {pid: entry["pawn"] for pid, entry in previous_rows.get(server_world, {}).items()}
    while time.monotonic() < deadline:
        worlds = editor_call("pie_snapshot", {})
        report = network_report(worlds)
        rows = _respawn_rows(worlds)
        server_rows = rows.get(server_world, {})
        if report["passed"] and len(server_rows) == 2 and old_pawns:
            if all(server_rows[pid]["pawn"] != old_pawns.get(pid)
                   and server_rows[pid]["dead"] is False
                   and abs((server_rows[pid]["health"] or 0) - 100.0) < 0.01
                   for pid in server_rows if pid in old_pawns):
                return rows, report
        time.sleep(0.15)
    return None


def test_respawn(editor_call):
    """D01-01/D01-02/D03 acceptance: strike cost/cooldown/damage, death replication, respawn cleanup rules."""
    def request(name, args=None):
        return editor_call(name, args if args is not None else {})

    status = request("status")
    if status["playing"] or not status["map"] or any(request("dirty_packages").values()):
        raise RuntimeError("Requires a saved map, clean packages and no active PIE")

    issues = []
    rounds = {}

    def snap():
        worlds = request("pie_snapshot")
        report = network_report(worlds)
        return worlds, report, _respawn_rows(worlds)

    def wait_state(label, seconds, **expect):
        deadline = time.monotonic() + seconds
        last = None
        while time.monotonic() < deadline:
            worlds, report, rows = snap()
            last = (worlds, report, rows)
            if report["passed"] and not _state_problems(rows, report, label, **expect):
                return rows, report, True
            time.sleep(0.2)
        if last:
            _, report, rows = last
            issues.extend(_state_problems(rows, report, label, **expect))
            if not report["passed"]:
                issues.extend(f"{label}: {issue}" for issue in report["issues"])
        else:
            issues.append(f"{label}: no snapshot")
        return (last[2] if last else {}), (last[1] if last else {}), False

    try:
        request("play")
        base, ok = _wait_respawn(editor_call, None, time.monotonic() + 25, False)
        if not ok:
            _, base_report, _ = base if base else ({}, {"passed": False, "issues": ["No snapshot"]}, {})
            issues.extend(["baseline: " + issue for issue in base_report["issues"]] or ["baseline: PIE pair did not stabilise"])
            return {"passed": False, "issues": issues, "restored_map": status["map"], "rounds": rounds}
        _, base_report, base_rows = base
        rounds["baseline"] = {"rows": base_rows, "report": base_report}
        issues.extend(_respawn_round_issues(base_rows, base_rows, base_report, "baseline"))
        issues.extend(_state_problems(base_rows, base_report, "baseline", health=100, stamina=100,
                                      max_health=100, max_stamina=100, dead=False, dead_tag=False,
                                      temp_tags=0, active_effects=0, cooldown_range=(0, 0.01)))
        previous = base_rows

        # --- Phase 1: D03 strike cost, cooldown and damage ---
        request("pie_asc_stamina", {"stamina": 10})
        previous, base_report, _ = wait_state("stamina_low_setup", 8, health=100, stamina=10, max_health=100,
                                              max_stamina=100, dead=False, dead_tag=False, temp_tags=0,
                                              active_effects=0, cooldown_range=(0, 0.01))
        trigger = request("pie_asc_activate")
        rounds["stamina_low"] = {"triggered": trigger}
        issues.extend(_trigger_problems(trigger, "stamina_low", "activated", False))
        rows, report, _ = wait_state("stamina_low", 4, health=100, stamina=10, max_health=100, max_stamina=100,
                                     dead=False, dead_tag=False, temp_tags=0, active_effects=0,
                                     cooldown_range=(0, 0.01))
        issues.extend(_activation_problems(previous, rows, report, "stamina_low", 0))
        previous = rows

        request("pie_asc_stamina", {"stamina": 25})
        pre_strike, _, _ = wait_state("strike_setup", 8, health=100, stamina=25, max_health=100, max_stamina=100,
                                      dead=False, dead_tag=False, temp_tags=0, active_effects=0,
                                      cooldown_range=(0, 0.01))
        trigger = request("pie_asc_activate")
        rounds["first_strike"] = {"triggered": trigger}
        issues.extend(_trigger_problems(trigger, "first_strike", "activated", True))
        for item in trigger:
            if item.get("target") is None:
                issues.append(f"first_strike: player {item.get('player_id')} had no target")
            if abs((item.get("stamina") or 0) - 5) > 0.01:
                issues.append(f"first_strike: player {item.get('player_id')} stamina {item.get('stamina')} != 5")
            if (item.get("cooldown_remaining") or 0) < 4.5:
                issues.append(f"first_strike: player {item.get('player_id')} cooldown {item.get('cooldown_remaining')} < 4.5")
        rows, report, _ = wait_state("first_strike", 8, health=60, stamina=5, max_health=100, max_stamina=100,
                                     dead=False, dead_tag=False, temp_tags=0)
        issues.extend(_state_problems(rows, report, "first_strike_server", scope="server",
                                      active_effects=1, cooldown_range=(1.0, 5.05)))
        issues.extend(_activation_problems(pre_strike, rows, report, "first_strike", 1))
        issues.extend(_respawn_round_issues(pre_strike, rows, report, "first_strike"))
        previous = rows

        request("pie_asc_stamina", {"stamina": 50})
        rows, report, _ = wait_state("cooldown_setup", 8, health=60, stamina=50, max_health=100, max_stamina=100,
                                     dead=False, dead_tag=False, temp_tags=0)
        cooldown_before = {pid: entry["cooldown_remaining"]
                           for world, row in rows.items() if world in set(report.get("server_worlds", []))
                           for pid, entry in row.items()}
        trigger = request("pie_asc_activate")
        rounds["cooldown_reject"] = {"triggered": trigger}
        issues.extend(_trigger_problems(trigger, "cooldown_reject", "activated", False))
        for item in trigger:
            before = cooldown_before.get(str(item.get("player_id")))
            if before is not None and (item.get("cooldown_remaining") or 0) > before + 0.2:
                issues.append(f"cooldown_reject: player {item.get('player_id')} cooldown reset {before} -> {item.get('cooldown_remaining')}")
            if abs((item.get("stamina") or 0) - 50) > 0.01:
                issues.append(f"cooldown_reject: player {item.get('player_id')} stamina changed to {item.get('stamina')}")
            if item.get("after") != item.get("before"):
                issues.append(f"cooldown_reject: player {item.get('player_id')} activation callback {item.get('before')} -> {item.get('after')}")
        rows, report, _ = wait_state("cooldown_reject", 4, health=60, stamina=50, max_health=100, max_stamina=100,
                                     dead=False, dead_tag=False, temp_tags=0)
        issues.extend(_state_problems(rows, report, "cooldown_reject_server", scope="server", active_effects=1))
        issues.extend(_activation_problems(previous, rows, report, "cooldown_reject", 0))

        rows, report, _ = wait_state("cooldown_expire", 8, health=60, stamina=50, dead=False, dead_tag=False,
                                     temp_tags=0, scope="server", active_effects=0, cooldown_range=(0, 0.01))
        issues.extend(_respawn_round_issues(previous, rows, report, "cooldown_expire"))
        previous = rows

        # --- Phase 2: temporary combat state + buff, death, auto respawn cleanup ---
        trigger = request("pie_asc_temp_state")
        rounds["temp_state"] = {"triggered": trigger}
        issues.extend(_trigger_problems(trigger, "temp_state", "applied", True))
        for item in trigger:
            if item.get("temp_tags") != 3:
                issues.append(f"temp_state: player {item.get('player_id')} temp_tags {item.get('temp_tags')} != 3")
            if abs((item.get("max_stamina") or 0) - 120) > 0.01:
                issues.append(f"temp_state: player {item.get('player_id')} max_stamina {item.get('max_stamina')} != 120")
        rows, report, _ = wait_state("temp_state", 8, health=60, stamina=50, max_health=100, max_stamina=120,
                                     dead=False, dead_tag=False, temp_tags=3)
        issues.extend(_state_problems(rows, report, "temp_state_server", scope="server",
                                      active_effects=2, cooldown_range=(0, 0.01)))
        issues.extend(_respawn_round_issues(previous, rows, report, "temp_state"))
        previous = rows

        trigger = request("pie_asc_activate")
        rounds["temp_state_block"] = {"triggered": trigger}
        issues.extend(_trigger_problems(trigger, "temp_state_block", "activated", False))
        for item in trigger:
            if abs((item.get("health") or 0) - 60) > 0.01 or abs((item.get("stamina") or 0) - 50) > 0.01:
                issues.append(f"temp_state_block: player {item.get('player_id')} state changed {item.get('health')}/{item.get('stamina')}")
            if (item.get("cooldown_remaining") or 0) > 0.01:
                issues.append(f"temp_state_block: player {item.get('player_id')} started cooldown")
            if item.get("after") != item.get("before"):
                issues.append(f"temp_state_block: player {item.get('player_id')} activation callback changed")
        rows, report, _ = wait_state("temp_state_block", 4, health=60, stamina=50, max_health=100,
                                     max_stamina=120, dead=False, dead_tag=False, temp_tags=3)
        issues.extend(_activation_problems(previous, rows, report, "temp_state_block", 0))
        previous = rows

        trigger = request("pie_asc_damage", {"amount": 200})
        rounds["death"] = {"triggered": trigger}
        issues.extend(_trigger_problems(trigger, "death", "applied", True))
        for item in trigger:
            if not item.get("dead") or not item.get("dead_tag") or abs((item.get("health") or 0)) > 0.01:
                issues.append(f"death: player {item.get('player_id')} dead={item.get('dead')} dead_tag={item.get('dead_tag')} health={item.get('health')}")
        death_rows, death_report, _ = wait_state("death", 2.6, health=0, stamina=50, max_health=100,
                                                 max_stamina=120, dead=True, dead_tag=True, temp_tags=3)
        issues.extend(_state_problems(death_rows, death_report, "death_server", scope="server", active_effects=3))

        trigger = request("pie_asc_activate")
        rounds["dead_activate"] = {"triggered": trigger}
        issues.extend(_trigger_problems(trigger, "dead_activate", "activated", False))
        for item in trigger:
            if item.get("after") != item.get("before"):
                issues.append(f"dead_activate: player {item.get('player_id')} activation callback changed")
            if abs((item.get("health") or 0)) > 0.01:
                issues.append(f"dead_activate: player {item.get('player_id')} health {item.get('health')} != 0")
        trigger = request("pie_asc_damage", {"amount": 10})
        rounds["dead_damage"] = {"triggered": trigger}
        issues.extend(_trigger_problems(trigger, "dead_damage", "applied", False))
        for item in trigger:
            if not item.get("dead") or abs((item.get("health") or 0)) > 0.01:
                issues.append(f"dead_damage: player {item.get('player_id')} dead={item.get('dead')} health={item.get('health')}")

        result, ok = _wait_respawn(editor_call, death_rows, time.monotonic() + 10, True)
        if not ok:
            _, rr, rrows = result if result else ({}, {"passed": False, "issues": ["No snapshot"]}, {})
            issues.append("auto_respawn: new pawns did not stabilise")
            issues.extend(f"auto_respawn: {issue}" for issue in rr["issues"])
            rounds["auto_respawn"] = {"rows": rrows, "report": rr}
            return {"passed": False, "issues": issues, "restored_map": status["map"], "rounds": rounds}
        _, rr, rrows = result
        rounds["auto_respawn"] = {"rows": rrows, "report": rr}
        issues.extend(_respawn_round_issues(death_rows, rrows, rr, "auto_respawn"))
        issues.extend(_state_problems(rrows, rr, "auto_respawn", health=100, stamina=100, max_health=100,
                                      max_stamina=100, dead=False, dead_tag=False, temp_tags=0))
        issues.extend(_state_problems(rrows, rr, "auto_respawn_server", scope="server",
                                      active_effects=0, cooldown_range=(0, 0.01)))
        previous = rrows

        # --- Phase 3: cooldown persists across death and auto respawn ---
        trigger = request("pie_asc_activate")
        rounds["respawn_cooldown_strike"] = {"triggered": trigger}
        issues.extend(_trigger_problems(trigger, "respawn_cooldown_strike", "activated", True))
        for item in trigger:
            if (item.get("cooldown_remaining") or 0) < 4.5 or abs((item.get("stamina") or 0) - 80) > 0.01:
                issues.append(f"respawn_cooldown_strike: player {item.get('player_id')} cooldown={item.get('cooldown_remaining')} stamina={item.get('stamina')}")
        trigger = request("pie_asc_damage", {"amount": 200})
        rounds["respawn_cooldown_death"] = {"triggered": trigger}
        issues.extend(_trigger_problems(trigger, "respawn_cooldown_death", "applied", True))
        server_world = next(iter(rr.get("server_worlds", [])), None)
        first = _first_server_respawn(editor_call, server_world, previous, time.monotonic() + 9)
        if first is None:
            issues.append("respawn_cooldown: server did not respawn after second death")
            return {"passed": False, "issues": issues, "restored_map": status["map"], "rounds": rounds}
        first_rows, first_report = first
        cooldowns = {pid: entry["cooldown_remaining"] for pid, entry in first_rows.get(server_world, {}).items()}
        rounds["respawn_cooldown_snapshot"] = {"server_cooldown_remaining": cooldowns}
        for pid, cd in cooldowns.items():
            if cd is None or not 0.2 < cd < 4.5:
                issues.append(f"respawn_cooldown: server player {pid} cooldown {cd} not kept in (0.2, 4.5)")
        result, ok = _wait_respawn(editor_call, previous, time.monotonic() + 10, True)
        if not ok:
            _, rr2, rrows2 = result if result else ({}, {"passed": False, "issues": ["No snapshot"]}, {})
            issues.append("respawn_cooldown: pair did not stabilise")
            issues.extend(f"respawn_cooldown: {issue}" for issue in rr2["issues"])
            return {"passed": False, "issues": issues, "restored_map": status["map"], "rounds": rounds}
        _, rr2, rrows2 = result
        rounds["respawn_cooldown"] = {"rows": rrows2, "report": rr2, "first_server": first_rows}
        issues.extend(_respawn_round_issues(previous, rrows2, rr2, "respawn_cooldown"))
        issues.extend(_state_problems(rrows2, rr2, "respawn_cooldown", health=100, stamina=100, max_health=100,
                                      max_stamina=100, dead=False, dead_tag=False, temp_tags=0))
        issues.extend(_activation_problems(previous, rrows2, rr2, "respawn_cooldown_strike", 1))

        rows, report, _ = wait_state("respawn_cooldown_expire", 8, health=100, stamina=100, dead=False,
                                     dead_tag=False, temp_tags=0, scope="server", cooldown_range=(0, 0.01))
        previous = rows

        # --- Phase 4: ability still usable after respawn; manual respawns clear temp state and keep cooldown ---
        trigger = request("pie_asc_activate")
        rounds["post_respawn_strike"] = {"triggered": trigger}
        issues.extend(_trigger_problems(trigger, "post_respawn_strike", "activated", True))
        for item in trigger:
            if (item.get("cooldown_remaining") or 0) < 4.5:
                issues.append(f"post_respawn_strike: player {item.get('player_id')} cooldown {item.get('cooldown_remaining')}")
        trigger = request("pie_asc_temp_state")
        rounds["client_respawn_temp"] = {"triggered": trigger}
        issues.extend(_trigger_problems(trigger, "client_respawn_temp", "applied", True))
        for item in trigger:
            if item.get("temp_tags") != 3 or abs((item.get("max_stamina") or 0) - 120) > 0.01:
                issues.append(f"client_respawn_temp: player {item.get('player_id')} temp={item.get('temp_tags')} max_stamina={item.get('max_stamina')}")
            if abs((item.get("health") or 0) - 60) > 0.01 or abs((item.get("stamina") or 0) - 80) > 0.01:
                issues.append(f"client_respawn_temp: player {item.get('player_id')} health={item.get('health')} stamina={item.get('stamina')}")

        client_trigger = request("pie_respawn", {"source": "client"})
        rounds["client_respawn"] = {"triggered": client_trigger}
        if len(client_trigger) != 2:
            issues.append(f"client_respawn: expected two triggered controllers, got {len(client_trigger)}")
        first = _first_server_respawn(editor_call, server_world, previous, time.monotonic() + 8)
        if first is None:
            issues.append("client_respawn: server did not respawn")
            return {"passed": False, "issues": issues, "restored_map": status["map"], "rounds": rounds}
        first_rows, first_report = first
        issues.extend(_state_problems(first_rows, first_report, "client_respawn_server", scope="server",
                                      health=100, stamina=100, max_health=100, max_stamina=100, dead=False,
                                      dead_tag=False, temp_tags=0, active_effects=1, cooldown_range=(0.2, 4.6)))
        result, ok = _wait_respawn(editor_call, previous, time.monotonic() + 10, True)
        if not ok:
            _, rr3, rrows3 = result if result else ({}, {"passed": False, "issues": ["No snapshot"]}, {})
            issues.append("client_respawn: pair did not stabilise")
            issues.extend(f"client_respawn: {issue}" for issue in rr3["issues"])
            rounds["client_respawn"].update({"rows": rrows3, "report": rr3})
            return {"passed": False, "issues": issues, "restored_map": status["map"], "rounds": rounds}
        _, rr3, rrows3 = result
        rounds["client_respawn"].update({"rows": rrows3, "report": rr3})
        issues.extend(_respawn_round_issues(previous, rrows3, rr3, "client_respawn"))
        issues.extend(_state_problems(rrows3, rr3, "client_respawn", health=100, stamina=100, max_health=100,
                                      max_stamina=100, dead=False, dead_tag=False, temp_tags=0))
        issues.extend(_activation_problems(previous, rrows3, rr3, "post_respawn_strike", 1))

        rows, report, _ = wait_state("server_respawn_setup", 8, health=100, stamina=100, max_health=100,
                                     max_stamina=100, dead=False, dead_tag=False, temp_tags=0,
                                     scope="server", active_effects=0, cooldown_range=(0, 0.01))
        previous = rows
        trigger = request("pie_asc_activate")
        rounds["server_respawn_strike"] = {"triggered": trigger}
        issues.extend(_trigger_problems(trigger, "server_respawn_strike", "activated", True))
        trigger = request("pie_asc_temp_state")
        rounds["server_respawn_temp"] = {"triggered": trigger}
        issues.extend(_trigger_problems(trigger, "server_respawn_temp", "applied", True))
        for item in trigger:
            if item.get("temp_tags") != 3 or abs((item.get("max_stamina") or 0) - 120) > 0.01:
                issues.append(f"server_respawn_temp: player {item.get('player_id')} temp={item.get('temp_tags')} max_stamina={item.get('max_stamina')}")

        server_trigger = request("pie_respawn", {"source": "server"})
        rounds["server_respawn"] = {"triggered": server_trigger}
        if len(server_trigger) != 2:
            issues.append(f"server_respawn: expected two triggered controllers, got {len(server_trigger)}")
        first = _first_server_respawn(editor_call, server_world, previous, time.monotonic() + 8)
        if first is None:
            issues.append("server_respawn: server did not respawn")
            return {"passed": False, "issues": issues, "restored_map": status["map"], "rounds": rounds}
        first_rows, first_report = first
        issues.extend(_state_problems(first_rows, first_report, "server_respawn_server", scope="server",
                                      health=100, stamina=100, max_health=100, max_stamina=100, dead=False,
                                      dead_tag=False, temp_tags=0, active_effects=1, cooldown_range=(0.2, 4.8)))
        result, ok = _wait_respawn(editor_call, previous, time.monotonic() + 10, True)
        if not ok:
            _, rr4, rrows4 = result if result else ({}, {"passed": False, "issues": ["No snapshot"]}, {})
            issues.append("server_respawn: pair did not stabilise")
            issues.extend(f"server_respawn: {issue}" for issue in rr4["issues"])
            rounds["server_respawn"].update({"rows": rrows4, "report": rr4})
        else:
            _, rr4, rrows4 = result
            rounds["server_respawn"].update({"rows": rrows4, "report": rr4})
            issues.extend(_respawn_round_issues(previous, rrows4, rr4, "server_respawn"))
            issues.extend(_state_problems(rrows4, rr4, "server_respawn", health=100, stamina=100, max_health=100,
                                          max_stamina=100, dead=False, dead_tag=False, temp_tags=0))
            issues.extend(_activation_problems(previous, rrows4, rr4, "server_respawn_strike", 1))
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
