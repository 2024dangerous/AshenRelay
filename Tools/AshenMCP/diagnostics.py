"""Host-side checks. Keep polling and filesystem scans off Unreal's game thread."""
from collections import Counter
from pathlib import Path
import math
import time
import uuid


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


def _enemy_checks(action, samples, issues):
    def wait(label, predicate, timeout=5):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            rows = action()
            samples[label] = rows
            if len(rows) != 3:
                continue
            for group in rows.values():
                enemies = [p for p in group if "enemy" in p]
                players = {p["slot"]: p for p in group if "slot" in p}
                if (len(enemies) != 1 or not enemies[0]["asc_owner"] or set(players) != {0, 1}
                        or not predicate(enemies[0], players)):
                    break
            else:
                return True
        issues.append(label + ": expected replicated state not observed in all three worlds")
        return False

    action("enemy")
    if not wait("chase", lambda e,p: e["focus"] == 0 and e["action"] == "Chase"
                and e["hp"] == 100 and math.dist(e["pos"], p[0]["pos"]) > 200):
        return
    wait("jab", lambda e,p: e["action"] == "Jab" and e["phase"] == 1
         and math.dist(e["pos"], p[0]["pos"]) < 170)
    if not wait("jab_hit", lambda e,p: e["landed"] == 1 and p[0]["hp"] == 90 and p[1]["hp"] == 100):
        return
    action("combo")
    if not wait("stagger", lambda e,p: e["action"] == "Stagger" and e["phase"] == 2 and e["hp"] == 30):
        return
    wait("heavy", lambda e,p: e["action"] == "Heavy" and e["focus"] == 0)
    if not wait("heavy_hit", lambda e,p: e["landed"] == 2 and p[0]["hp"] == 72 and p[1]["hp"] == 100):
        return
    for label, minimum in (("jab_hit", 1), ("stagger", 2), ("heavy_hit", 3)):
        counts = [p["cues"] for group in samples[label].values() for p in group if "enemy" in p and not p["server"]]
        if len(counts) != 2 or min(counts) < minimum:
            issues.append(f"{label}: client montage starts {counts}, expected at least {minimum}")
    action("lock")
    wait("locked", lambda e,p: not p[0]["local"] or p[0]["lock"] == e["enemy"], 0.9)
    action("combo")
    if not wait("dead", lambda e,p: e["action"] == "Dead" and e["dead_tag"] and e["hp"] == 0
                and e["focus"] == -1 and not p[0]["lock"] and e["landed"] == 2):
        return
    time.sleep(1.2)
    wait("no_postmortem_hit", lambda e,p: e["landed"] == 2 and p[0]["hp"] == 72 and p[1]["hp"] == 100, 1)
    deadline = time.monotonic() + 7
    while any("enemy" in p for group in action().values() for p in group):
        if time.monotonic() >= deadline:
            issues.append("corpse did not despawn")
            return
    action("enemy")
    if wait("initial_focus", lambda e,p: e["focus"] == 0):
        action("defeat_player")
        wait("switch", lambda e,p: e["focus"] == 1 and p[0]["hp"] == 0 and p[1]["hp"] == 100, 2.7)


def _hud_issues(huds, rows):
    """D07: compare client HUD snapshots with the replicated state of the same worlds; the server has no HUD."""
    issues = []
    if len(rows) != 3 or len(huds) != 3:
        return ["expected three worlds for HUD check"]
    for world, group in rows.items():
        found = huds.get(world) or []
        players = {p["slot"]: p for p in group if "slot" in p}
        bosses = [p for p in group if p.get("radius") is not None]
        if not players or all(p["server"] for p in players.values()):
            if found:
                issues.append(f"{world}: server world should not have a client HUD")
            continue
        if len(found) != 1:
            issues.append(f"{world}: expected one AAshenRelayHUD, found {len(found)}")
            continue
        h = found[0]
        if not str(h.get("hud_class", "")).startswith("AshenRelayHUD"):
            issues.append(f"{world}: HUD class is {h.get('hud_class')}")
        if h["draw_count"] < 1:
            issues.append(f"{world}: HUD has not drawn")
        if h["player_rows"] != 2:
            issues.append(f"{world}: HUD player rows {h['player_rows']} != 2")
        local_rows = [p for p in players.values() if p["local"]]
        if len(players) != 2 or len(local_rows) != 1:
            issues.append(f"{world}: expected two player rows and one local pawn")
            continue
        local = local_rows[0]
        other = next(p for p in players.values() if p is not local)
        if h["local_slot"] != local["slot"]:
            issues.append(f"{world}: HUD local slot {h['local_slot']} != {local['slot']}")
        for prefix, row in (("local", local), ("teammate", other)):
            for field, key in (("health", "hp"), ("max_health", "max_hp"),
                               ("stamina", "stamina"), ("max_stamina", "max_stamina")):
                got, expected = float(h[f"{prefix}_{field}"]), float(row[key])
                if abs(got - expected) > 0.01:
                    issues.append(f"{world}: HUD {prefix} {field} {got} != {key} {expected}")
            if bool(h[f"{prefix}_dead"]) != bool(row["dead"]):
                issues.append(f"{world}: HUD {prefix} dead {h[f'{prefix}_dead']} != {row['dead']}")
        if h["frame_fps"] <= 0 or h["frame_samples"] < 1 or h["frame_avg_ms"] <= 0:
            issues.append(f"{world}: HUD frame timing missing")
        alive = [b for b in bosses if b["hp"] > 0]
        if alive:
            b = alive[0]
            if not h["boss_visible"]:
                issues.append(f"{world}: HUD Boss bar hidden while Boss hp {b['hp']}")
            else:
                if abs(float(h["boss_health"]) - float(b["hp"])) > 0.01:
                    issues.append(f"{world}: HUD Boss hp {h['boss_health']} != {b['hp']}")
                if abs(float(h["boss_max_health"]) - float(b["max_hp"])) > 0.01:
                    issues.append(f"{world}: HUD Boss max hp {h['boss_max_health']} != {b['max_hp']}")
                if h["boss_action"] != b["action"]:
                    issues.append(f"{world}: HUD Boss action {h['boss_action']} != {b['action']}")
                if h["boss_phase"] != b["phase"]:
                    issues.append(f"{world}: HUD Boss phase {h['boss_phase']} != {b['phase']}")
                if h["boss_break_progress"] != b["break_progress"]:
                    issues.append(f"{world}: HUD break progress {h['boss_break_progress']} != {b['break_progress']}")
                if h["boss_break_count"] != b["break_count"]:
                    issues.append(f"{world}: HUD break count {h['boss_break_count']} != {b['break_count']}")
                if h["boss_break_interrupted"] != b["break_interrupted"]:
                    issues.append(f"{world}: HUD break interrupted {h['boss_break_interrupted']} != {b['break_interrupted']}")
                if bool(h["boss_broken"]) != bool(b["broken"]):
                    issues.append(f"{world}: HUD broken {h['boss_broken']} != {b['broken']}")
                if b["broken"] and not h["boss_broken_seconds"] > 0:
                    issues.append(f"{world}: HUD broken countdown is not positive while Broken")
                if b["radius"] > 0 and b["seconds"] > 0.05 and h["boss_warning_seconds"] <= 0:
                    issues.append(f"{world}: HUD warning countdown is not positive while {b['action']}")
        elif h["boss_visible"]:
            issues.append(f"{world}: HUD Boss bar visible with no living Boss")
    return issues


def _wait_hud(editor_call, action, label, store, issues, timeout=1.5, required=None):
    """Poll until the client HUD matches replicated state; stores the matching snapshot per world."""
    deadline = time.monotonic() + timeout
    last = []
    while time.monotonic() < deadline:
        huds = editor_call("pie_hud", {})
        rows = action()
        last = _hud_issues(huds, rows)
        if not last:
            if required is None or required(rows, huds):
                store[label] = huds
                return True
            last = [f"extra HUD condition failed at {label}"]
        time.sleep(0.08)
    issues.append(f"{label}: HUD mismatch: " + "; ".join(last[:4]))
    return False


def _boss_checks(action, samples, issues, cover, editor_call=None, hud=None):
    def wait(label, predicate, timeout=5):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            rows = samples[label] = action()
            if len(rows) != 3:
                continue
            for group in rows.values():
                bosses = [p for p in group if p.get("radius") is not None]
                players = {p["slot"]: p for p in group if "slot" in p}
                if len(bosses) != 1 or set(players) != {0, 1} or not predicate(bosses[0], players):
                    break
            else:
                if editor_call is not None and hud is not None:
                    if not _wait_hud(editor_call, action, label, hud, issues):
                        return False
                return True
        issues.append(label + ": three-world state did not converge")
        return False

    def warned(b, shape, radius):
        return (b["action"] == shape and b["radius"] == radius and b["seconds"] > 0
                and (b["server"] or b["segments"] == (60 if shape == "Quake" else 22)))

    def resolved(b, players, hits, hp):
        return (b["action"] == "Recover" and b["landed"] == hits and b["segments"] == 0
                and [players[i]["hp"] for i in (0, 1)] == hp)

    action("boss_cover" if cover else "boss")
    if not wait("opening", lambda b,p: warned(b, "Quake", 300) and b["focus"] == 0 and b["hp"] == 240
                and all(math.dist(v["pos"], b["pos"]) < 250 for v in p.values())):
        return
    if cover:
        action("retreat")
        wait("evaded", lambda b,p: resolved(b,p,0,[100,100])
             and math.dist(p[0]["pos"], b["pos"]) > 300 and math.dist(p[1]["pos"], b["pos"]) < 250)
        return
    if not wait("double_hit", lambda b,p: resolved(b,p,2,[84,84])):
        return
    action("combo", 1)
    if not wait("threat", lambda b,p: b["focus"] == 1 and b["hp"] == 170 and warned(b,"Cleave",380)):
        return
    if not wait("behind_safe", lambda b,p: resolved(b,p,3,[84,62])):
        return
    action("combo")
    if not wait("shift", lambda b,p: b["phase"] == 2 and b["action"] == "Shift" and b["hp"] == 100):
        return
    if not wait("rage", lambda b,p: warned(b,"Quake",380) and b["phase"] == 2):
        return
    if not wait("rage_hit", lambda b,p: resolved(b,p,5,[62,40])):
        return
    if not wait("rage_cleave", lambda b,p: warned(b,"Cleave",460) and b["focus"] in (0,1)):
        return
    facing = {v["focus"] for g in samples["rage_cleave"].values() for v in g if "enemy" in v}
    if len(facing) != 1:
        issues.append("phase two: focus mismatch")
        return
    victim = facing.pop()
    expected = [62, 40]
    expected[victim] -= 28
    if not wait("rage_cleave_hit", lambda b,p: resolved(b,p,6,expected)):
        return
    # Let the hit player's brief attack lock expire before asking both owners to attack.
    time.sleep(0.35)
    action("combo")
    action("combo", 1)
    wait("dead", lambda b,p: b["dead_tag"] and b["action"] == "Dead" and b["focus"] == -1
         and b["hp"] == 0 and b["segments"] == 0 and b["landed"] == 6)


def test_boss(editor_call):
    rounds = {name: test_actions(editor_call, boss=name) for name in ("duel", "cover")}
    issues = [name + ": " + issue for name, result in rounds.items() for issue in result["issues"]]
    return {"passed": not issues, "issues": issues, "rounds": rounds}


def _break_checks(action, samples, issues, mode):
    """D06 co-op break: two distinct players interrupt a warning; single hit fails, a downed contributor stops it."""
    def wait(label, predicate, timeout=5):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            rows = samples[label] = action()
            if len(rows) != 3:
                continue
            for group in rows.values():
                bosses = [p for p in group if p.get("radius") is not None]
                players = {p["slot"]: p for p in group if "slot" in p}
                if len(bosses) != 1 or set(players) != {0, 1} or not predicate(bosses[0], players):
                    break
            else:
                return True
        issues.append(label + ": three-world state did not converge")
        return False

    def warned(b, shape, radius):
        return (b["action"] == shape and b["radius"] == radius and b["seconds"] > 0
                and (b["server"] or b["segments"] == (60 if shape == "Quake" else 22)))

    def idle(b):
        return (b["break_progress"] == 0 and b["break_count"] == 0 and b["break_interrupted"] == 0
                and not b["broken"] and b["broken_seconds"] == 0)

    action("boss")
    if not wait("opening", lambda b, p: warned(b, "Quake", 300) and b["focus"] == 0 and b["hp"] == 240 and idle(b)):
        return
    action("attack", 0)
    if not wait("progress_one", lambda b, p: b["action"] == "Quake" and b["hp"] == 220 and b["break_progress"] == 1
                and b["break_count"] == 0 and b["break_interrupted"] == 0 and not b["broken"]
                and p[0]["hp"] == 100 and p[1]["hp"] == 100):
        return
    if mode == "failure":
        # One contributor cannot break: the warning still resolves and deals its damage, then progress clears.
        wait("resolved", lambda b, p: b["action"] == "Recover" and b["landed"] == 2 and b["hp"] == 220
             and not b["broken"] and b["break_progress"] == 0 and b["break_count"] == 0
             and b["break_interrupted"] == 0 and p[0]["hp"] == 84 and p[1]["hp"] == 84)
        return
    if mode == "interrupt":
        # The contributor goes down mid-warning: its progress is pruned, the warning still resolves on the survivor.
        # The interrupted counter persists past the warning, so the assertion does not race its short remainder.
        action("defeat_player")
        if not wait("interrupted", lambda b, p: not b["broken"] and b["break_progress"] == 0
                    and b["break_count"] == 0 and b["break_interrupted"] == 1 and b["hp"] == 220
                    and p[0]["hp"] == 0, 3.0):
            return
        wait("resolved", lambda b, p: b["action"] == "Recover" and b["landed"] == 1 and b["hp"] == 220
             and not b["broken"] and b["break_progress"] == 0 and b["break_count"] == 0
             and b["break_interrupted"] == 1 and p[1]["hp"] == 84)
        return
    # success: the second distinct player completes the break and interrupts the warning.
    action("attack", 1)
    if not wait("broken", lambda b, p: b["action"] == "Broken" and b["broken"] and b["radius"] == 0
                and b["segments"] == 0 and b["broken_seconds"] > 0 and b["hp"] == 200
                and b["landed"] == 0 and b["break_progress"] == 0 and b["break_count"] == 1
                and b["break_interrupted"] == 0 and p[0]["hp"] == 100 and p[1]["hp"] == 100
                and (not p[0]["server"] or p[0]["step"] == 0)):
        return
    # Inside the Broken window the same light strike deals 20 * 1.5 = 30.
    action("attack", 0)
    if not wait("bonus_hit", lambda b, p: b["action"] == "Broken" and b["broken"] and b["hp"] == 170
                and b["break_progress"] == 0 and b["break_count"] == 1, 2.4):
        return
    wait("recovered", lambda b, p: not b["broken"] and b["broken_seconds"] == 0 and b["action"] == "Recover"
         and b["hp"] == 170 and b["break_progress"] == 0 and b["break_count"] == 1
         and b["break_interrupted"] == 0, 3.6)


def test_break(editor_call):
    rounds = {name: test_actions(editor_call, break_round=name) for name in ("success", "failure", "interrupt")}
    issues = [name + ": " + issue for name, result in rounds.items() for issue in result["issues"]]
    return {"passed": not issues, "issues": issues, "rounds": rounds}


def test_battle(editor_call):
    """D07: two consecutive complete Boss battles in one PIE session, checking client HUD and frame/perf data."""
    initial = editor_call("status", "")
    if (initial["playing"] or not (initial["map"] or "").endswith("/L_ProvingGround.L_ProvingGround")
            or any(editor_call("dirty_packages", {}).values())):
        raise RuntimeError("Requires clean L_ProvingGround and inactive PIE")
    issues, rounds = [], {}

    def action(name="read", slot=0):
        return editor_call("pie_action", {"action": name, "slot": slot})

    def hud_ready(rows, huds):
        if len(rows) != 3 or len(huds) != 3:
            return False
        for world, group in rows.items():
            found = huds.get(world) or []
            players = [p for p in group if "slot" in p]
            if not players:
                return False
            if all(p["server"] for p in players):
                if found:
                    return False
                continue
            if len(found) != 1:
                return False
            h = found[0]
            if h["draw_count"] < 1 or h["frame_samples"] < 1 or h["player_rows"] != 2 or h["boss_visible"]:
                return False
        return True

    editor_call("play", "")
    try:
        deadline = time.monotonic() + 30
        while not network_report(editor_call("pie_snapshot", {}))["passed"]:
            if time.monotonic() >= deadline:
                raise RuntimeError("Three-world network baseline unavailable")
            time.sleep(0.25)
        base_hud = {}
        _wait_hud(editor_call, action, "baseline", base_hud, issues, timeout=6.0, required=hud_ready)
        rounds["baseline_hud"] = base_hud

        for round_name in ("first", "second"):
            if round_name == "second":
                # The first Boss corpse lingers 5 s; wait for it to clear before spawning the next encounter.
                corpse_deadline = time.monotonic() + 10
                while time.monotonic() < corpse_deadline:
                    rows = action()
                    if len(rows) == 3 and all(not any("enemy" in p for p in group) for group in rows.values()):
                        break
                    time.sleep(0.25)
                else:
                    issues.append("second: first Boss corpse did not clear within 10s")
                    break
                editor_call("pie_asc_health", {"health": 100})
                editor_call("pie_asc_stamina", {"stamina": 100})
                heal_deadline = time.monotonic() + 5
                while time.monotonic() < heal_deadline:
                    rows = action()
                    if len(rows) == 3 and all(
                            len([p for p in group if "slot" in p]) == 2
                            and all(p["hp"] == 100 and p["stamina"] == 100
                                    for p in group if "slot" in p)
                            for group in rows.values()):
                        break
                    time.sleep(0.2)
                else:
                    issues.append("second: players did not restore to 100 HP / 100 stamina between rounds")
                    break

            stats_reset = editor_call("pie_frame_stats", {"reset": True})
            if len(stats_reset) != 3 or any(row is None for row in stats_reset.values()):
                issues.append(f"{round_name}: frame stats unavailable before round")

            samples, hud_samples, round_issues = {}, {}, []
            try:
                _boss_checks(action, samples, round_issues, False, editor_call=editor_call, hud=hud_samples)
            except Exception as exc:
                round_issues.append(f"{type(exc).__name__}: {exc}")
            frame_stats = editor_call("pie_frame_stats", {})
            ping_values = sorted(p["ping_ms"] for group in samples.values()
                                 for player_rows in group.values() for p in player_rows
                                 if "slot" in p and not p["server"] and p.get("ping_ms"))
            deltas = {}
            for label, rows in samples.items():
                if len(rows) != 3:
                    continue
                server = next((w for w, g in rows.items()
                               if g and all(p["server"] for p in g if "slot" in p)), None)
                if not server:
                    continue
                for world, group in rows.items():
                    if world == server:
                        continue
                    for p in group:
                        if "slot" not in p:
                            continue
                        match = next((q for q in rows[server] if q.get("slot") == p["slot"]), None)
                        if match is None:
                            continue
                        key = f"{world}:{p['slot']}"
                        deltas[key] = max(deltas.get(key, 0.0), math.dist(match["pos"], p["pos"]))
            hud_ping = {}
            for label_huds in hud_samples.values():
                for world, huds in label_huds.items():
                    for h in huds:
                        hud_ping[world] = max(hud_ping.get(world, 0.0), round(float(h["ping_ms"]), 1))
            rounds[round_name] = {
                "issues": round_issues,
                "samples": samples,
                "hud": hud_samples,
                "frame_stats": frame_stats,
                "ping_ms": {"min": ping_values[0] if ping_values else None,
                            "max": ping_values[-1] if ping_values else None,
                            "avg": round(sum(ping_values) / len(ping_values), 2) if ping_values else None},
                "hud_ping_ms": hud_ping,
                "max_position_delta_cm": {key: round(value, 2) for key, value in deltas.items()},
            }
            issues.extend(f"{round_name}: {issue}" for issue in round_issues)
            if round_issues:
                break
    finally:
        if editor_call("status", "")["playing"]:
            editor_call("stop", "")
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            final = editor_call("status", "")
            if not final["playing"] and final["map"] == initial["map"]:
                break
            time.sleep(0.25)
        else:
            raise RuntimeError("Failed to restore editor world")

    perf = {}
    for round_name in ("first", "second"):
        stats = rounds.get(round_name, {}).get("frame_stats") or {}
        for world, row in stats.items():
            if row:
                perf[world] = row
    return {"passed": not issues, "issues": issues, "rounds": rounds,
            "frame_stats": perf, "restored_map": final["map"]}


def test_actions(editor_call, combo=False, enemy=False, boss=None, break_round=None):
    """Test production action handlers, not physical keyboard mapping."""
    initial = editor_call("status", "")
    if (initial["playing"] or not (initial["map"] or "").endswith("/L_ProvingGround.L_ProvingGround")
            or any(editor_call("dirty_packages", {}).values())):
        raise RuntimeError("Requires clean L_ProvingGround and inactive PIE")
    issues, samples = [], {}

    def action(name="read", slot=0):
        return editor_call("pie_action", {"action": name, "slot": slot})

    def sample(label, delay=0.8):
        time.sleep(delay)
        rows = samples[label] = action()
        if len(rows) != 3 or any(sorted(p["slot"] for p in group if "slot" in p) != [0, 1]
                                 for group in rows.values()):
            raise RuntimeError(f"{label}: missing worlds or players")
        return rows

    def player(rows, slot):
        return {w: next(p for p in group if p.get("slot") == slot) for w, group in rows.items()}

    def local(rows, slot):
        owners = [p for p in player(rows, slot).values() if p["local"]]
        if len(owners) != 1:
            raise RuntimeError("Ambiguous local player")
        return owners[0]

    def yaw_delta(a, b):
        return abs((a - b + 180) % 360 - 180)

    editor_call("play", "")
    try:
        deadline = time.monotonic() + 30
        while not network_report(editor_call("pie_snapshot", {}))["passed"]:
            if time.monotonic() >= deadline:
                raise RuntimeError("Three-world network baseline unavailable")
            time.sleep(0.25)
        current = sample("baseline")
        if boss:
            _boss_checks(action, samples, issues, boss == "cover")
            return {"passed": not issues, "issues": issues, "samples": samples, "restored_map": initial["map"]}
        if break_round:
            _break_checks(action, samples, issues, break_round)
            return {"passed": not issues, "issues": issues, "samples": samples, "restored_map": initial["map"]}
        if enemy:
            _enemy_checks(action, samples, issues)
            return {"passed": not issues, "issues": issues, "samples": samples, "restored_map": initial["map"]}
        if combo:
            action("target")
            sample("fixture")
            for name, expected_hp, count in (("combo", 30, 3), ("cancel", 10, 4)):
                action(name)
                rows = sample(name, 2.1)
                for world, group in rows.items():
                    attacker = player(rows, 0)[world]
                    targets = [p for p in group if "target" in p]
                    if len(targets) != 1 or targets[0]["hp"] != expected_hp:
                        issues.append(f"{name} {world}: expected target hp {expected_hp}")
                    if attacker["server"]:
                        if attacker["step"] or attacker["swings"] != count or attacker["temp"]:
                            issues.append(f"{name} {world}: unexpected swing count or stale combo")
                    elif (attacker["clips"] != count or not targets or targets[0]["reactions"] != count):
                        issues.append(f"{name} {world}: playback or hit reaction mismatch")
                    if any(p["hp"] != 100 for p in group if "slot" in p):
                        issues.append(f"{name} {world}: player damaged")
            action("attack")
            damage = editor_call("pie_asc_damage", {"amount": 5})
            if len(damage) != 2 or any(not d["applied"] or d["temp_tags"] for d in damage):
                issues.append("hit: damage failed or combo tag survived damage")
            rows = sample("hit", 1.1)
            for world, group in rows.items():
                attacker = player(rows, 0)[world]
                if attacker["server"] and (attacker["swings"] != 5 or attacker["step"]):
                    issues.append("hit: attack not started or still active")
                for p in group:
                    if "slot" in p and (p["hp"] != 95 or (not p["server"] and p["hits"] != 1)):
                        issues.append(f"hit {world}: expected 95 hp and client recoil")
            return {"passed": not issues, "issues": issues, "samples": samples, "restored_map": initial["map"]}
        for slot in (0, 1):
            for name in ("move", "dodge"):
                before = player(current, slot)
                action(name, slot)
                current = sample(f"{name}_{slot}", 1.3)
                after = player(current, slot)
                server = next(p for p in after.values() if p["server"])
                for world, p in after.items():
                    distance = math.dist(before[world]["pos"][:2], p["pos"][:2])
                    if distance < 100 or math.dist(server["pos"], p["pos"]) > 15:
                        issues.append(f"{name} slot {slot} {world}: distance={distance:.1f} or position divergence")

        # D02-01: with no Lockable target in range, lock falls back to the living teammate; enemy priority
        # and multi-target cycling are covered by pie_test_lock (a single probe target is the only enemy here).
        action("lock")
        rows = sample("lock_teammate")
        owner = local(rows, 0)
        teammate_names = {p["pawn"] for group in rows.values() for p in group if "slot" in p and p["slot"] == 1}
        if not owner["lock"] or owner["lock"] not in teammate_names:
            issues.append(f"lock_teammate: expected the living teammate, got {owner['lock']}")
        if any(p.get("lock") for group in rows.values() for p in group
               if not (p.get("local") and p.get("slot") == 0)):
            issues.append("lock_teammate: non-owner lock")
        action("lock")
        rows = sample("unlock_teammate")
        if local(rows, 0)["lock"]:
            issues.append("unlock_teammate: teammate lock not released")
        action("target")
        baseline = sample("fixture")
        for name in ("lock", "cycle", "unlock"):
            action("lock" if name == "unlock" else name)
            rows = sample(name)
            owner = local(rows, 0)
            if bool(owner["lock"]) != (name != "unlock"):
                issues.append(f"{name}: wrong lock state")
            if name != "unlock" and owner["lock"] not in {p["target"] for group in rows.values() for p in group if "target" in p}:
                issues.append(f"{name}: expected the probe target, got {owner['lock']}")
            if name == "cycle" and owner["lock"] != local(samples["lock"], 0)["lock"]:
                issues.append("cycle: single Lockable target should not switch to the teammate")
            if any(p.get("lock") for group in rows.values() for p in group
                   if not (p.get("local") and p.get("slot") == 0)):
                issues.append(f"{name}: non-owner lock")
            if (yaw_delta(owner["control"], local(baseline, 0)["control"]) > 1
                    or yaw_delta(local(rows, 1)["camera"], local(baseline, 1)["camera"]) > 1):
                issues.append(f"{name}: control or other camera changed")
        for label, hp in (("fixture", 100), ("first_hit", 80), ("second_hit", 60)):
            if label != "fixture":
                action("attack")
                sample(label, 1.2)
            for world, group in samples[label].items():
                if [p["hp"] for p in group if "target" in p] != [hp]:
                    issues.append(f"{label}: {world} expected target health {hp}")
                if any(p["hp"] != 100 for p in group if "slot" in p):
                    issues.append(f"{label}: player damaged")
    finally:
        if editor_call("status", "")["playing"]:
            editor_call("stop", "")
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            final = editor_call("status", "")
            if not final["playing"] and final["map"] == initial["map"]:
                break
            time.sleep(0.25)
        else:
            raise RuntimeError("Failed to restore editor world")
    return {"passed": not issues, "issues": issues, "samples": samples, "restored_map": final["map"]}


def test_lock(editor_call):
    """D02-01: Lockable non-player targets are preferred; living teammates are locked only when no enemy is in range."""
    initial = editor_call("status", "")
    if (initial["playing"] or not (initial["map"] or "").endswith("/L_ProvingGround.L_ProvingGround")
            or any(editor_call("dirty_packages", {}).values())):
        raise RuntimeError("Requires clean L_ProvingGround and inactive PIE")
    issues, samples = [], {}

    def action(name="read", slot=0):
        return editor_call("pie_action", {"action": name, "slot": slot})

    def yaw_delta(a, b):
        return abs((a - b + 180) % 360 - 180)

    def local(rows, slot):
        owners = [p for group in rows.values() for p in group if p.get("slot") == slot and p.get("local")]
        if len(owners) != 1:
            raise RuntimeError(f"Expected one local player for slot {slot}")
        return owners[0]

    def sample(label, delay=0.8):
        time.sleep(delay)
        rows = samples[label] = action("read")
        if len(rows) != 3 or any(sorted(p["slot"] for p in group if "slot" in p) != [0, 1] for group in rows.values()):
            raise RuntimeError(f"{label}: missing worlds or players")
        return rows

    def target_names(rows):
        return {p["target"] for group in rows.values() for p in group if "target" in p}

    def teammate_names(rows):
        return {p["pawn"] for group in rows.values() for p in group if "slot" in p and p["slot"] == 1}

    def non_owner_locked(rows):
        return any(p.get("lock") for group in rows.values() for p in group
                   if not (p.get("local") and p.get("slot") == 0))

    def wait_for(label, predicate, timeout=2.5):
        deadline = time.monotonic() + timeout
        rows = None
        while time.monotonic() < deadline:
            rows = samples[label] = action("read")
            if len(rows) == 3 and predicate(rows):
                return rows
            time.sleep(0.08)
        issues.append(label + ": expected lock state not observed")
        return rows

    editor_call("play", "")
    try:
        deadline = time.monotonic() + 30
        while True:
            rows = action("read")
            if (len(rows) == 3
                    and all(sorted(p["slot"] for p in group if "slot" in p) == [0, 1] for group in rows.values())
                    and all(p["hp"] == 100 for group in rows.values() for p in group if "slot" in p)):
                break
            if time.monotonic() >= deadline:
                raise RuntimeError("Three-world network baseline unavailable")
            time.sleep(0.25)
        baseline = sample("baseline", 0.4)

        # 1) No enemy or probe target in range: lock falls back to the living teammate; camera stays local.
        action("lock")
        rows = wait_for("teammate_fallback", lambda r: bool(local(r, 0)["lock"]) and not target_names(r)
                        and not any("enemy" in p for group in r.values() for p in group))
        owner = local(rows, 0)
        if owner["lock"] not in teammate_names(rows):
            issues.append(f"teammate_fallback: expected the living teammate, got {owner['lock']}")
        if non_owner_locked(rows):
            issues.append("teammate_fallback: non-owner lock")
        if (yaw_delta(owner["control"], local(baseline, 0)["control"]) > 1
                or yaw_delta(local(rows, 1)["camera"], local(baseline, 1)["camera"]) > 1):
            issues.append("teammate_fallback: control or other camera changed")

        action("lock")
        rows = wait_for("teammate_release", lambda r: not local(r, 0)["lock"])
        if local(rows, 0)["lock"]:
            issues.append("teammate_release: teammate lock not released")

        # 2) Two Lockable targets; target_side is farther from slot 0 than the teammate (~447 cm vs ~470 cm),
        #    so a distance-only cycle would select the teammate. Enemy priority must cycle only between targets.
        action("target")
        action("target_side")
        rows = wait_for("two_targets", lambda r: len(target_names(r)) == 2, 3.0)
        names = target_names(rows)
        if len(names) != 2:
            issues.append("fixtures: expected two Lockable targets")
            return {"passed": False, "issues": issues, "samples": samples, "restored_map": initial["map"]}
        baseline_t = sample("target_baseline", 0.4)

        action("lock")
        lock_rows = wait_for("lock_target", lambda r: local(r, 0)["lock"] in target_names(r) and target_names(r) == names)
        owner_lock = local(lock_rows, 0)
        first_target = owner_lock["lock"]
        if first_target not in names:
            issues.append(f"lock_target: expected a Lockable target, got {first_target}")
        if non_owner_locked(lock_rows):
            issues.append("lock_target: non-owner lock")
        if (yaw_delta(owner_lock["control"], local(baseline_t, 0)["control"]) > 1
                or yaw_delta(local(lock_rows, 1)["camera"], local(baseline_t, 1)["camera"]) > 1):
            issues.append("lock_target: control or other camera changed")

        action("cycle")
        cycle_rows = wait_for("cycle_target", lambda r: local(r, 0)["lock"] in target_names(r)
                              and local(r, 0)["lock"] != first_target)
        owner_cycle = local(cycle_rows, 0)
        if owner_cycle["lock"] == first_target or owner_cycle["lock"] not in names:
            issues.append(f"cycle_target: expected the other Lockable target (teammate must be skipped), got {owner_cycle['lock']}")
        if owner_cycle["lock"] in teammate_names(cycle_rows):
            issues.append("cycle_target: locked the teammate while enemies were in range")
        if yaw_delta(owner_lock["camera"], owner_cycle["camera"]) < 2:
            issues.append("cycle_target: camera did not turn on cycle")
        if non_owner_locked(cycle_rows):
            issues.append("cycle_target: non-owner lock")
        if (yaw_delta(owner_cycle["control"], local(baseline_t, 0)["control"]) > 1
                or yaw_delta(local(cycle_rows, 1)["camera"], local(baseline_t, 1)["camera"]) > 1):
            issues.append("cycle_target: control or other camera changed")

        action("cycle")
        wrap_rows = wait_for("cycle_wrap", lambda r: local(r, 0)["lock"] == first_target)
        if local(wrap_rows, 0)["lock"] != first_target:
            issues.append("cycle_wrap: expected cycle to wrap between the two Lockable targets")
        if non_owner_locked(wrap_rows):
            issues.append("cycle_wrap: non-owner lock")

        action("lock")
        unlock_rows = wait_for("unlock", lambda r: not local(r, 0)["lock"])
        if local(unlock_rows, 0)["lock"]:
            issues.append("unlock: lock not released")
        if non_owner_locked(unlock_rows):
            issues.append("unlock: non-owner lock")
        if (yaw_delta(local(unlock_rows, 0)["control"], local(baseline_t, 0)["control"]) > 1
                or yaw_delta(local(unlock_rows, 1)["camera"], local(baseline_t, 1)["camera"]) > 1):
            issues.append("unlock: control or other camera changed")
    finally:
        if editor_call("status", "")["playing"]:
            editor_call("stop", "")
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            final = editor_call("status", "")
            if not final["playing"] and final["map"] == initial["map"]:
                break
            time.sleep(0.25)
        else:
            raise RuntimeError("Failed to restore editor world")
    return {"passed": not issues, "issues": issues, "samples": samples, "restored_map": final["map"]}


def test_round_edges(editor_call):
    """D09 boundary fixtures. Separate from the three normal rounds."""
    initial = editor_call("status", "")
    if (initial["playing"] or not (initial["map"] or "").endswith("/L_ProvingGround.L_ProvingGround")
            or any(editor_call("dirty_packages", {}).values())):
        raise RuntimeError("Requires clean L_ProvingGround and inactive PIE")
    samples, issues = {}, []

    def send(match, action):
        for slot in (0, 1):
            editor_call("pie_round", {"slot": slot, "action": action, "match_id": match})

    def fixture(scenario, slot=1):
        editor_call("pie_round_fixture", {"slot": slot, "scenario": scenario})

    def wait(label, phase, count, predicate=lambda r: True, timeout=6):
        deadline = time.monotonic() + timeout
        while True:
            worlds = editor_call("pie_lobby", {})
            rows = list(worlds.values())
            if (len(rows) == 3 and sum(r["server"] for r in rows) == 1
                    and all(r["phase"] == phase and r["combatants"] == count
                            and all(r[k] == rows[0][k] for k in ("match_id", "seats", "result", "special"))
                            and predicate(r) for r in rows)):
                samples[label] = worlds
                return rows[0]
            if time.monotonic() >= deadline:
                samples[label] = worlds
                raise RuntimeError(label + ": three-world state mismatch")
            time.sleep(0.12)

    def hp(label, expected, timeout):
        deadline = time.monotonic() + timeout
        while True:
            worlds = editor_call("pie_action", {"action": "read", "slot": 1})
            if len(worlds) == 3 and all([p["hp"] for p in g if p.get("slot") == 1] == [expected]
                                         for g in worlds.values()):
                samples[label] = worlds
                return
            if time.monotonic() >= deadline:
                raise RuntimeError(label + ": player health mismatch")
            time.sleep(0.15)

    editor_call("play", "")
    try:
        deadline = time.monotonic() + 30
        while not network_report(editor_call("pie_snapshot", {}))["passed"]:
            if time.monotonic() >= deadline:
                raise RuntimeError("Pair baseline unavailable")
            time.sleep(0.25)
        start = wait("start", "PREPARING", 2)
        original = next(p["id"] for p in start["players"] if p["slot"] == 1)
        send(1, "ready")
        wait("countdown", "COUNTDOWN", 2)
        fixture("leave")
        wait("cancel", "WAITING_FOR_PLAYERS", 1,
             lambda r: r["seats"][1]["away"] > 0 and not any(s["ready"] for s in r["seats"]))
        fixture("return")
        wait("rejoined", "PREPARING", 2, lambda r: any(
            p["slot"] == 1 and p["id"] == original and p["character"] for p in r["players"]))
        send(1, "ready")
        wait("combat", "IN_COMBAT", 2)
        editor_call("pie_action", {"slot": 1, "action": "defeat_player"})
        fixture("leave")
        wait("death_reserved", "IN_COMBAT", 1, lambda r: r["seats"][1]["deaths"] == 1)
        fixture("return")
        wait("rejoin_dead", "IN_COMBAT", 2)
        hp("still_dead", 0, 2)
        hp("auto_respawn", 100, 7)
        fixture("tie")
        last = wait("last_ember", "VICTORY", 2, lambda r: r["special"] and r["result"] == "VICTORY"
                    and [s["deaths"] for s in r["seats"]] == [1, 2])
        editor_call("pie_round", {"slot": 1, "action": "ready", "match_id": 1})
        time.sleep(0.4)
        wait("latched", "VICTORY", 2, lambda r: r["special"] and r["seats"] == last["seats"])
        send(1, "rematch")
        wait("reset", "PREPARING", 2, lambda r: r["match_id"] == 2 and not r["special"])
        fixture("leave")
        wait("vacant", "WAITING_FOR_PLAYERS", 1)
        fixture("replace")
        wait("replacement", "PREPARING", 2, lambda r: any(
            p["slot"] == 1 and p["id"] != original and p["character"] for p in r["players"]))
        send(2, "ready")
        wait("combat_again", "IN_COMBAT", 2)
        start_time = time.monotonic()
        fixture("leave", 0)
        fixture("replace", 0)
        wait("spectator", "IN_COMBAT", 1, lambda r: any(
            p["slot"] == -1 and not p["character"] for p in r["players"]))
        wait("timeout", "DEFEAT", 1, lambda r: r["result"] == "DEFEAT" and not r["special"]
             and not r["seats"][0]["away"], timeout=14)
        samples["timeout_seconds"] = time.monotonic() - start_time
        if samples["timeout_seconds"] < 9.8:
            issues.append("Grace ended too early")
    except Exception as exc:
        issues.append(str(exc))
    finally:
        if editor_call("status", "")["playing"]:
            editor_call("stop", "")
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            restored = editor_call("status", "")
            if not restored["playing"] and restored["map"] == initial["map"]:
                break
            time.sleep(0.2)
        else:
            issues.append("Editor not restored")
        if any(editor_call("dirty_packages", {}).values()):
            issues.append("Dirty packages after PIE")
    return {"passed": not issues, "issues": issues, "samples": samples, "restored_map": restored["map"]}


def test_rounds(editor_call):
    """D09: exercise the official RPCs and owning-client movement/attack inputs only."""
    initial = editor_call("status", "")
    if (initial["playing"] or not (initial["map"] or "").endswith("/L_ProvingGround.L_ProvingGround")
            or any(editor_call("dirty_packages", {}).values())):
        raise RuntimeError("Requires clean L_ProvingGround and inactive PIE")
    samples, issues = {}, []

    def wait(label, phase, match, check=lambda row: True, timeout=6):
        deadline = time.monotonic() + timeout
        while True:
            worlds = editor_call("pie_lobby", {})
            rows = list(worlds.values())
            if (len(rows) == 3 and sum(r["server"] for r in rows) == 1
                    and all(r["phase"] == phase and r["match_id"] == match and r["combatants"] == 2
                            and r["capacity"] == 2 and len(r["seats"]) == 2
                            and sorted(p["slot"] for p in r["players"] if p["character"]) == [0, 1]
                            and all(r[k] == rows[0][k] for k in ("result", "special", "deadline", "seats"))
                            and check(r) for r in rows)):
                samples[label] = worlds
                return rows[0]
            if time.monotonic() >= deadline:
                samples[label] = worlds
                raise RuntimeError(f"{label}: {phase} did not converge on all three worlds")
            time.sleep(0.1)

    def send(match, slot, action):
        editor_call("pie_round", {"match_id": match, "slot": slot, "action": action})

    def action(name="read", slot=0):
        return editor_call("pie_action", {"slot": slot, "action": name})

    def clean(r):
        return (r["result"] == "NONE" and not r["special"] and not r["deadline"]
                and all(not any(s.values()) for s in r["seats"]))

    editor_call("play", "")
    try:
        deadline = time.monotonic() + 30
        while not network_report(editor_call("pie_snapshot", {}))["passed"]:
            if time.monotonic() >= deadline:
                raise RuntimeError("Pair baseline unavailable")
            time.sleep(0.25)
        start = wait("initial", "PREPARING", 1, clean)
        identities = [(p["id"], p["slot"]) for p in start["players"]]
        send(1, 0, "ready")
        send(1, 0, "ready")
        wait("one_ready", "PREPARING", 1, lambda r: [s["ready"] for s in r["seats"]] == [True, False])
        send(1, 1, "ready")
        wait("countdown", "COUNTDOWN", 1, lambda r: r["deadline"] > 0)
        send(1, 0, "cancel")
        wait("cancelled", "PREPARING", 1, clean)
        for match, outcome in enumerate(("VICTORY", "DEFEAT", "VICTORY"), 1):
            prefix = str(match) + "_"
            if match > 1:
                send(match - 1, 0, "ready")
                time.sleep(0.35)
            current = wait(prefix + "clean", "PREPARING", match, clean)
            if [(p["id"], p["slot"]) for p in current["players"]] != identities:
                raise RuntimeError(prefix + "player identities changed")
            if any("enemy" in p or p["hp"] != 100 for group in action().values() for p in group):
                raise RuntimeError(prefix + "stale enemy or player health")
            send(match, 0, "ready")
            send(match, 1, "ready")
            wait(prefix + "countdown", "COUNTDOWN", match, lambda r: r["deadline"] > 0)
            wait(prefix + "combat", "IN_COMBAT", match, lambda r: r["deadline"] == 0)
            # Both players move into the attack arc through CharacterMovement.
            action("approach", 1)
            time.sleep(0.3)
            opening = action()
            if len(opening) != 3 or any(sum("enemy" in p for p in g) != 1 for g in opening.values()):
                raise RuntimeError(prefix + "expected exactly one replicated Boss")
            samples[prefix + "boss"] = opening
            if outcome == "VICTORY":
                deadline = time.monotonic() + 35
                while time.monotonic() < deadline:
                    rows = editor_call("pie_lobby", {})
                    if any(r["result"] != "NONE" for r in rows.values()):
                        break
                    for slot in (0, 1):
                        action("combo", slot)
                    time.sleep(1.75)
            # Round two: both players deliberately stay in range and take the attacks.
            final = wait(prefix + "result", outcome, match,
                         lambda r: r["result"] == outcome and not r["special"], timeout=45)
            if outcome == "VICTORY" and sum(s["damage"] for s in final["seats"]) != 240:
                raise RuntimeError(prefix + "damage does not match actual HP lost")
            if outcome == "DEFEAT" and not all(s["deaths"] >= 1 for s in final["seats"]):
                raise RuntimeError(prefix + "defeat without a wipe")
            if match < 3:
                send(match, 0, "rematch")
                send(match, 0, "rematch")
                wait(prefix + "one_rematch", outcome, match,
                     lambda r: [s["rematch"] for s in r["seats"]] == [True, False])
                send(match, 1, "rematch")
                wait(prefix + "reset", "PREPARING", match + 1, clean)
    except Exception as exc:
        issues.append(str(exc))
    finally:
        if editor_call("status", "")["playing"]:
            editor_call("stop", "")
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            restored = editor_call("status", "")
            if not restored["playing"] and restored["map"] == initial["map"]:
                break
            time.sleep(0.2)
        else:
            issues.append("Editor not restored")
        if any(editor_call("dirty_packages", {}).values()):
            issues.append("Dirty packages after PIE")
    return {"passed": not issues, "issues": issues, "samples": samples, "restored_map": restored["map"]}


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

        # --- Phase 3: a 5 s cooldown ticks while dead and expires by the 5 s auto respawn. ---
        trigger = request("pie_asc_activate")
        rounds["respawn_cooldown_strike"] = {"triggered": trigger}
        issues.extend(_trigger_problems(trigger, "respawn_cooldown_strike", "activated", True))
        for item in trigger:
            if (item.get("cooldown_remaining") or 0) < 4.5 or abs((item.get("stamina") or 0) - 80) > 0.01:
                issues.append(f"respawn_cooldown_strike: player {item.get('player_id')} cooldown={item.get('cooldown_remaining')} stamina={item.get('stamina')}")
        death_start = time.monotonic()
        trigger = request("pie_asc_damage", {"amount": 200})
        rounds["respawn_cooldown_death"] = {"triggered": trigger}
        issues.extend(_trigger_problems(trigger, "respawn_cooldown_death", "applied", True))
        server_world = next(iter(rr.get("server_worlds", [])), None)
        # Check the cooldown before it can expire naturally. Manual respawn tests below
        # still require a positive remaining cooldown after replacing a live pawn.
        time.sleep(2.0)
        mid, mid_report, _ = wait_state("cooldown_while_dead", 1, scope="server",
                                        dead=True, health=0, cooldown_range=(0.2, 3.5))
        rounds["cooldown_while_dead"] = {"rows": mid, "report": mid_report}
        first = _first_server_respawn(editor_call, server_world, previous, death_start + 9)
        if first is None:
            issues.append("respawn_cooldown: server did not respawn after second death")
            return {"passed": False, "issues": issues, "restored_map": status["map"], "rounds": rounds}
        first_rows, first_report = first
        cooldowns = {pid: entry["cooldown_remaining"] for pid, entry in first_rows.get(server_world, {}).items()}
        elapsed = time.monotonic() - death_start
        rounds["respawn_cooldown_snapshot"] = {"server_cooldown_remaining": cooldowns,
                                                "observed_seconds": elapsed}
        if elapsed < 4.8:
            issues.append(f"respawn_cooldown: observed replacement too early at {elapsed:.2f}s")
        for pid, cd in cooldowns.items():
            if cd is None or not 0 <= cd <= 0.01:
                issues.append(f"respawn_cooldown: server player {pid} cooldown {cd} not expired")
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


def test_demo(editor_call, root=None):
    """D08: capture clean client viewport screenshots and a PNG sequence during one scripted two-client Boss fight.
    Validates the environment first and writes every run to fresh directories; existing captures are never cleared."""
    root = Path(root) if root is not None else Path(__file__).resolve().parents[2]
    shots_base = root / "Saved" / "Screenshots" / "WindowsEditor"
    sequence_base = root / "Saved" / "Screenshots" / "Sequence"
    sequence_name = "battle"
    initial = editor_call("status", "")
    if (initial["playing"] or not (initial["map"] or "").endswith("/L_ProvingGround.L_ProvingGround")
            or any(editor_call("dirty_packages", {}).values())):
        raise RuntimeError("Requires clean L_ProvingGround and inactive PIE")
    while True:
        run = f"demo_{time.strftime('%Y%m%d-%H%M%S')}-{uuid.uuid4().hex[:6]}"
        run_shots_dir = shots_base / run
        sequence_dir = sequence_base / sequence_name / run
        if not run_shots_dir.exists() and not sequence_dir.exists():
            break
    issues, events, screens, samples = [], [], {}, {}
    record = None

    def action(name="read", slot=0):
        return editor_call("pie_action", {"action": name, "slot": slot})

    def wait_file(path, timeout=4.0):
        path = Path(path)
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if path.exists():
                return True
            time.sleep(0.05)
        return False

    def shot(tag, slot=1):
        arguments = {"name": "demo_" + tag, "run": run}
        if slot is not None:
            arguments["slot"] = slot
        result = editor_call("pie_screenshot", arguments)
        files = []
        for row in result:
            expected = run_shots_dir / f"demo_{tag}_slot{row['slot']}.png"
            if Path(row["file"]).resolve() != expected.resolve() or row.get("slot") != slot:
                issues.append(f"{tag}: screenshot path outside this run: {row['file']}")
            if wait_file(row["file"]):
                files.append(row["file"])
            else:
                issues.append(f"{tag}: screenshot file not written: {row['file']}")
        if not files:
            issues.append(f"{tag}: no screenshot captured")
        screens[f"{tag}_slot{slot}"] = {"tag": tag, "slot": slot, "files": files}
        events.append({"event": "screenshot", "tag": tag, "slot": slot, "run": run,
                       "files": [Path(f).name for f in files]})
        return files

    def boss_view(rows):
        if len(rows) != 3:
            return None, None
        bosses, players = {}, {}
        for world, group in rows.items():
            found = [p for p in group if p.get("radius") is not None]
            if len(found) != 1:
                return None, None
            bosses[world] = found[0]
            players[world] = {p["slot"]: p for p in group if "slot" in p}
        return bosses, players

    def all_match(bosses, predicate):
        return bosses is not None and len(bosses) == 3 and all(predicate(b) for b in bosses.values())

    def wait_state(label, predicate, timeout=6.0, record=True):
        deadline = time.monotonic() + timeout
        last = None
        while time.monotonic() < deadline:
            rows = action("read")
            bosses, _ = boss_view(rows)
            last = rows
            if all_match(bosses, predicate):
                if record:
                    samples[label] = rows
                return rows
            time.sleep(0.1)
        issues.append(f"{label}: state not observed within {timeout}s")
        return last

    final = initial
    try:
        editor_call("play", "")
        deadline = time.monotonic() + 30
        while not network_report(editor_call("pie_snapshot", {}))["passed"]:
            if time.monotonic() >= deadline:
                raise RuntimeError("Three-world network baseline unavailable")
            time.sleep(0.25)
        baseline_deadline = time.monotonic() + 6
        while time.monotonic() < baseline_deadline:
            huds = editor_call("pie_hud", {})
            if len(huds) == 3:
                empty = [world for world, rows in huds.items() if not rows]
                ready = [world for world, rows in huds.items()
                         if len(rows) == 1 and rows[0]["draw_count"] >= 1 and rows[0]["player_rows"] == 2
                         and not rows[0]["boss_visible"]]
                if len(empty) == 1 and len(ready) == 2:
                    break
            time.sleep(0.2)
        else:
            issues.append("baseline HUD not ready")
        shot("baseline", slot=0)
        shot("baseline", slot=1)
        record = editor_call("pie_record", {"slot": 1, "name": sequence_name, "interval": 0.12, "frames": 180,
                                            "run": run})
        if (Path(record["directory"]).resolve() != sequence_dir.resolve()
                or record.get("run") != run or record.get("prefix") != sequence_name):
            issues.append(f"record_start: sequence directory outside this run: {record.get('directory')}")
        events.append({"event": "record_start", "frames": record["frames"], "interval": record["interval"],
                       "run": run, "directory": record["directory"]})
        action("boss")
        wait_state("opening", lambda b: b["action"] == "Quake" and b["radius"] == 300 and b["seconds"] > 0, timeout=6)
        shot("boss_warning", slot=1)
        action("attack", 0)
        action("attack", 1)
        wait_state("broken", lambda b: bool(b["broken"]) and b["action"] == "Broken"
                   and b["break_progress"] == 0 and b["break_count"] >= 1, timeout=4)
        shot("coop_break", slot=1)
        wait_state("recovered", lambda b: not b["broken"] and b["action"] != "Broken", timeout=6)
        phase2 = False
        dead = False
        deadline = time.monotonic() + 35
        next_combo = 0.0
        while time.monotonic() < deadline:
            rows = action("read")
            bosses, players = boss_view(rows)
            if bosses is None:
                time.sleep(0.1)
                continue
            if all_match(bosses, lambda b: bool(b["dead_tag"]) and b["hp"] == 0):
                samples["victory"] = rows
                dead = True
                break
            if not phase2 and all_match(bosses, lambda b: b["phase"] >= 2):
                phase2 = True
                events.append({"event": "phase2", "sample": rows})
                shot("phase2", slot=1)
                continue
            if not any(any(not p["dead"] for p in group.values() if "slot" in p) for group in players.values()):
                issues.append("all players down during demo fight")
                break
            if time.monotonic() >= next_combo:
                action("combo", 0)
                action("combo", 1)
                next_combo = time.monotonic() + 1.05
            time.sleep(0.08)
        if dead:
            shot("victory", slot=1)
            time.sleep(0.6)
        else:
            issues.append("boss not defeated within demo window")
        time.sleep(0.8)
    except Exception as exc:
        issues.append(f"{type(exc).__name__}: {exc}")
    finally:
        if editor_call("status", "")["playing"]:
            editor_call("stop", "")
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            final = editor_call("status", "")
            if not final["playing"] and final["map"] == initial["map"]:
                break
            time.sleep(0.25)
        else:
            issues.append("editor map was not restored after PIE")
    frames = sorted(p.name for p in sequence_dir.glob(f"{sequence_name}_*.png")) if sequence_dir.exists() else []
    if not frames:
        issues.append("no sequence frames were written")
    return {"passed": not issues, "issues": issues, "events": events, "run": run,
            "screenshots_directory": str(run_shots_dir), "screenshots": screens,
            "sequence": {"run": run, "directory": str(sequence_dir),
                         "requested": record["frames"] if record else None, "count": len(frames),
                         "first": frames[0] if frames else None, "last": frames[-1] if frames else None,
                         "interval": 0.12},
            "samples": samples, "restored_map": final["map"]}
