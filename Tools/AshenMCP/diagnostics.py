"""Host-side checks. Keep polling and filesystem scans off Unreal's game thread."""
from collections import Counter
from pathlib import Path
import json
import math
import time
import uuid
import zlib


def _warning_banner_ratio(path):
    """D11-05: fraction of red banner pixels in the top-center HUD strip of an 8-bit RGB/RGBA PNG capture.
    AshenRelayHUD::DrawWarningBanner draws its panel at y 2..24 in that strip while the local player is in a Boss warning."""
    data = Path(path).read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG file")
    pos, width, height, bit_depth, color_type, interlace = 8, 0, 0, 0, 0, 1
    idat = bytearray()
    while pos + 12 <= len(data):
        length = int.from_bytes(data[pos:pos + 4], "big")
        kind = data[pos + 4:pos + 8]
        chunk = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if kind == b"IHDR":
            width = int.from_bytes(chunk[0:4], "big")
            height = int.from_bytes(chunk[4:8], "big")
            bit_depth, color_type, interlace = chunk[8], chunk[9], chunk[12]
        elif kind == b"IDAT":
            idat += chunk
        elif kind == b"IEND":
            break
    if bit_depth != 8 or color_type not in (2, 6) or interlace != 0 or width <= 0:
        raise ValueError(f"unsupported PNG format depth={bit_depth} color={color_type} interlace={interlace}")
    bpp = 3 if color_type == 2 else 4
    stride = width * bpp
    raw = zlib.decompress(bytes(idat))
    if len(raw) < stride + 1:
        raise ValueError("truncated PNG data")
    x0, x1 = max(0, int(width * 0.18)), min(width, max(int(width * 0.18) + 1, int(width * 0.82)))
    rows_to_scan = min(height, 26)
    previous = bytearray(stride)
    cursor = 0
    red = total = 0
    for y in range(rows_to_scan):
        if cursor + 1 + stride > len(raw):
            raise ValueError("truncated PNG scanline")
        method = raw[cursor]
        cursor += 1
        row = bytearray(raw[cursor:cursor + stride])
        cursor += stride
        if method == 1:
            for x in range(bpp, stride):
                row[x] = (row[x] + row[x - bpp]) & 255
        elif method == 2:
            for x in range(stride):
                row[x] = (row[x] + previous[x]) & 255
        elif method == 3:
            for x in range(stride):
                left = row[x - bpp] if x >= bpp else 0
                row[x] = (row[x] + ((left + previous[x]) >> 1)) & 255
        elif method == 4:
            for x in range(stride):
                left = row[x - bpp] if x >= bpp else 0
                up = previous[x]
                up_left = previous[x - bpp] if x >= bpp else 0
                estimate = left + up - up_left
                da, db, dc = abs(estimate - left), abs(estimate - up), abs(estimate - up_left)
                predict = left if (da <= db and da <= dc) else (up if db <= dc else up_left)
                row[x] = (row[x] + predict) & 255
        elif method != 0:
            raise ValueError(f"unsupported PNG filter {method}")
        if y >= 2:
            for x in range(x0, x1):
                r, g, b = row[x * bpp], row[x * bpp + 1], row[x * bpp + 2]
                total += 1
                if 110 <= r <= 210 and 35 <= g <= 105 and 35 <= b <= 105 and r - g >= 50 and r - b >= 50:
                    red += 1
        previous = row
    return red / total if total else 0.0


def _request_viewport_shots(editor_call, name, issues):
    try:
        return editor_call("pie_screenshot", {"name": name})
    except Exception as exc:
        issues.append(f"banner_capture: pie_screenshot failed ({type(exc).__name__}: {exc})")
        return None


def _capture_banner_ratios(shots, label, issues):
    """Wait for both client captures and return {slot: warning-banner pixel ratio}, or None on failure."""
    if not isinstance(shots, list) or len(shots) != 2:
        issues.append(f"{label}: expected two client viewport captures, got {shots!r}")
        return None
    ratios = {}
    for shot in shots:
        if not isinstance(shot, dict) or "file" not in shot or "slot" not in shot:
            issues.append(f"{label}: malformed capture entry")
            return None
        path = Path(shot["file"])
        deadline = time.monotonic() + 4.0
        while time.monotonic() < deadline and (not path.exists() or path.stat().st_size == 0):
            time.sleep(0.05)
        if not path.exists() or path.stat().st_size == 0:
            issues.append(f"{label}: capture file for slot {shot['slot']} was not written")
            return None
        try:
            ratios[shot["slot"]] = round(_warning_banner_ratio(path), 3)
        except Exception as exc:
            issues.append(f"{label}: cannot decode slot {shot['slot']} capture ({type(exc).__name__}: {exc})")
            return None
    return ratios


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
             and not r["seats"][0]["away"], timeout=21)
        samples["timeout_seconds"] = time.monotonic() - start_time
        if samples["timeout_seconds"] < 14.8:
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


def test_login(editor_call):
    """D10-01/D12-11: default login gate, salted account store, seat assignment, duplicate login and account-based seat restore; before the simulated departure seat 0 casts Ember Mend (Q) to ward both seats and seat 1 casts Cinder Flare (Q) with probe stamina 65 and Ember Energy 60, then after the account-based restore inside the grace window seat 1 keeps the Q cooldown, 80 stamina, 60 Ember Energy and the 4 s Ember Ward with matching HUD state on both clients."""
    initial = editor_call("status", "")
    if (initial["playing"] or not (initial["map"] or "").endswith("/L_ProvingGround.L_ProvingGround")
            or any(editor_call("dirty_packages", {}).values())):
        raise RuntimeError("Requires clean L_ProvingGround and inactive PIE")
    samples, issues = {}, []
    suffix = time.strftime("%H%M%S") + f"{int(time.time() * 1000) % 1000:03d}"
    account_a, account_b, password = "pa" + suffix, "pb" + suffix, "Relay12345"

    def rows_now():
        worlds = editor_call("pie_lobby", {})
        return worlds, list(worlds.values())

    def common(rows):
        if len(rows) != 3 or sum(r["server"] for r in rows) != 1:
            return False
        base = rows[0]
        signature = [(p["id"], p["slot"], bool(p["character"]), p["account"], p["logged_in"]) for p in base["players"]]
        return all(r["match_id"] == base["match_id"] and r["phase"] == base["phase"]
                   and r["combatants"] == base["combatants"] and r["login_required"] == base["login_required"]
                   and r["seats"] == base["seats"]
                   and [(p["id"], p["slot"], bool(p["character"]), p["account"], p["logged_in"])
                        for p in r["players"]] == signature for r in rows)

    def wait_lobby(label, predicate, timeout=8):
        deadline = time.monotonic() + timeout
        while True:
            worlds, rows = rows_now()
            if common(rows) and predicate(rows[0], rows):
                samples[label] = worlds
                return rows[0]
            if time.monotonic() >= deadline:
                samples[label + "_timeout"] = worlds
                raise RuntimeError(label + ": lobby state did not converge on all worlds")
            time.sleep(0.12)

    def wait_hud(label, predicate, timeout=6):
        deadline = time.monotonic() + timeout
        while True:
            huds = editor_call("pie_hud", {})
            rows = [row for group in huds.values() for row in group]
            if len(rows) == 2 and predicate(rows):
                samples[label] = rows
                return rows
            if time.monotonic() >= deadline:
                samples[label + "_timeout"] = rows
                raise RuntimeError(label + ": HUD snapshot did not converge")
            time.sleep(0.12)

    def login(slot, action, account, pwd):
        editor_call("pie_login", {"slot": slot, "action": action, "account": account, "password": pwd})

    def player_of(row, account):
        return next((p for p in row["players"] if p["account"] == account), None)

    def action(name="read", slot=0):
        return editor_call("pie_action", {"action": name, "slot": slot})

    def players_by_world(data):
        return {world: {p["slot"]: p for p in group if "slot" in p} for world, group in data.items()}

    def wait_read(label, predicate, timeout=4.0):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            data = action("read", 0)
            samples[label] = data
            if isinstance(data, dict) and len(data) == 3:
                rows = players_by_world(data)
                if all(set(players) == {0, 1} for players in rows.values()) and predicate(rows, data):
                    return rows
            time.sleep(0.05)
        return None

    def near_boss(rows, data):
        for world, group in data.items():
            boss = next((e for e in group if e.get("radius") is not None), None)
            if boss is None:
                return False
            for slot in (0, 1):
                pos = rows[world][slot]["pos"]
                if math.hypot(pos[0] - boss["pos"][0], pos[1] - boss["pos"][1]) > 210.0:
                    return False
        return True

    editor_call("play", "")
    try:
        deadline = time.monotonic() + 35
        worlds = {}
        while time.monotonic() < deadline:
            try:
                worlds, rows = rows_now()
            except RuntimeError:
                # During PIE startup a transient /Temp world can exist before the three relay worlds load.
                time.sleep(0.2)
                continue
            if len(rows) == 3 and sum(r["server"] for r in rows) == 1 and all(r["login_required"] for r in rows) \
                    and all(len(r["players"]) == 2 for r in rows):
                break
            time.sleep(0.2)
        else:
            samples["start_timeout"] = worlds
            raise RuntimeError("PIE three worlds with default login gate did not start")
        if not common(rows):
            raise RuntimeError("Initial worlds disagree")
        start = rows[0]
        if start["phase"] != "WAITING_FOR_PLAYERS" or start["combatants"] != 0:
            issues.append(f"unsigned lobby should wait with 0 combatants: {start['phase']} {start['combatants']}")
        if any(p["slot"] != -1 or p["character"] or p["logged_in"] or p["account"] for p in start["players"]):
            issues.append(f"unsigned players should be unseated spectators: {start['players']}")
        samples["initial"] = worlds
        wait_hud("initial_hud", lambda hs: all(h["login_required"] and h["login_ui_active"]
                                               and not h["local_logged_in"] for h in hs))
        shots = editor_call("pie_screenshot", {})
        samples["login_screenshot"] = shots
        # 截图在下一渲染帧异步落盘，注册返回后文件可能尚未写出，需轮询等待。
        def shot_written(path, timeout=4.0):
            path = Path(path)
            deadline = time.monotonic() + timeout
            while time.monotonic() < deadline:
                if path.exists() and path.stat().st_size > 0:
                    return True
                time.sleep(0.05)
            return False
        if len(shots) != 2 or any(not shot_written(s["file"]) for s in shots):
            issues.append("login screenshot not produced")

        login(0, "type_register", account_a, password)
        row = wait_lobby("register_a", lambda r, rs: player_of(r, account_a) is not None
                         and player_of(r, account_a)["slot"] == 0 and player_of(r, account_a)["logged_in"]
                         and bool(player_of(r, account_a)["character"]) and r["combatants"] == 1
                         and r["phase"] == "WAITING_FOR_PLAYERS")
        id_a = player_of(row, account_a)["id"]
        wait_hud("hud_a", lambda hs: any(h["local_account"] == account_a and h["local_logged_in"]
                                         and not h["login_ui_active"] and h["local_slot"] == 0 for h in hs)
                 and sum(bool(h["local_logged_in"]) for h in hs) == 1)

        store = Path(__file__).resolve().parents[2] / "Saved/AshenRelay/Accounts.json"
        if not store.exists():
            issues.append("account store file missing")
        else:
            text = store.read_text(encoding="utf-8")
            entry = next((a for a in json.loads(text).get("accounts", []) if a.get("name") == account_a), None)
            samples["store_entry"] = entry
            if not entry or not entry.get("salt") or not entry.get("hash") or entry.get("hash") == password or password in text:
                issues.append("account store must keep a salted hash and no plaintext password")

        login(1, "register", account_a, password)
        wait_hud("hud_duplicate_register", lambda hs: any(h["login_code"] == 4 and not h["local_logged_in"] for h in hs))
        wait_lobby("after_duplicate_register", lambda r, rs: r["combatants"] == 1
                   and player_of(r, account_a)["slot"] == 0)
        login(1, "login", account_a, "Wrong999")
        wait_hud("hud_bad_credentials", lambda hs: any(h["login_code"] == 5 and not h["local_logged_in"]
                                                       and h["login_status"] for h in hs))
        wait_lobby("after_bad_credentials", lambda r, rs: r["combatants"] == 1
                   and all(p["slot"] != 1 for p in r["players"]))

        login(1, "register", account_b, password)
        row = wait_lobby("register_b", lambda r, rs: player_of(r, account_b) is not None
                         and player_of(r, account_b)["slot"] == 1 and player_of(r, account_b)["logged_in"]
                         and bool(player_of(r, account_b)["character"]) and r["combatants"] == 2
                         and r["phase"] == "PREPARING")
        id_b = player_of(row, account_b)["id"]
        wait_hud("hud_b", lambda hs: all(h["local_logged_in"] and not h["login_ui_active"] for h in hs)
                 and sorted(h["local_account"] for h in hs) == sorted([account_a, account_b]))

        login(1, "login", account_a, password)
        wait_hud("hud_duplicate_active", lambda hs: any(h["local_slot"] == 1 and h["login_code"] == 6 for h in hs))
        row = wait_lobby("after_duplicate_active", lambda r, rs: player_of(r, account_a)["slot"] == 0
                         and player_of(r, account_b)["slot"] == 1 and r["combatants"] == 2)

        match_id = row["match_id"]
        editor_call("pie_round", {"slot": 0, "action": "ready", "match_id": match_id})
        editor_call("pie_round", {"slot": 1, "action": "ready", "match_id": match_id})
        wait_lobby("countdown", lambda r, rs: r["phase"] == "COUNTDOWN", timeout=10)
        wait_lobby("combat", lambda r, rs: r["phase"] == "IN_COMBAT", timeout=8)
        # D12-11: create persistent seat state right before leaving: seat 1 Q cooldown/stamina/energy and a 4 s Ward on both seats.
        # Both players walk into Ember Mend range of each other (and the Boss) before casting.
        action("approach", 0)
        action("approach", 1)
        if wait_read("grace_approach", near_boss, timeout=4.5) is None:
            issues.append("grace_approach: both players did not approach the round Boss close enough for Ember Mend range before leaving")
        editor_call("pie_asc_stamina", {"stamina": 65, "slot": 1})
        if wait_read("grace_stamina_setup", lambda rows, data: all(abs(ps[1]["stamina"] - 65) < 0.01 for ps in rows.values())) is None:
            issues.append("grace_stamina_setup: seat 1 stamina probe 65 did not replicate before the login-grace casts")
        action("skill2", 1)
        if wait_read("grace_flare", lambda rows, data: all(abs(ps[1]["stamina"] - 50) < 0.01 for ps in rows.values())) is None:
            issues.append("grace_flare: seat 1 Cinder Flare (Q) did not spend 15 stamina (65 -> 50) before leaving")
        probe = editor_call("pie_asc_energy", {"energy": 60, "slot": 1})
        samples["grace_energy_probe"] = probe
        if not isinstance(probe, list) or len(probe) != 1 or abs(probe[0].get("ember_energy", -1) - 60) > 0.01:
            issues.append("grace_energy_probe: pie_asc_energy did not set seat 1 Ember Energy to 60 before the login-grace casts")
        action("skill2", 0)
        if wait_read("grace_mend", lambda rows, data: all(
                ps[0]["ember_ward"] is True and ps[1]["ember_ward"] is True
                and ps[0]["ember_ward_seconds"] > 0 and ps[1]["ember_ward_seconds"] > 0
                and abs(ps[0]["stamina"] - 100) < 0.01 and abs(ps[1]["stamina"] - 80) < 0.01
                and abs(ps[1]["ember_energy"] - 60) < 0.01 for ps in rows.values()), timeout=3.0) is None:
            issues.append("grace_mend: Ember Mend (Q) did not ward both seats, restore seat 1 stamina to 80 or keep its 60 Ember Energy before leaving")
        # D11-05: anchor the 4 s Ember Ward lifetime for the restore checks below.
        grace_mend_time = time.monotonic()
        editor_call("pie_round_fixture", {"slot": 1, "scenario": "leave"})
        wait_lobby("seat_reserved", lambda r, rs: r["seats"][1]["away"] > 0 and r["combatants"] == 1, timeout=5)
        editor_call("pie_round_fixture", {"slot": 1, "scenario": "replace"})
        wait_lobby("fresh_identity", lambda r, rs: any(p["slot"] == -1 and not p["character"]
                                                       and not p["logged_in"] and p["id"] != id_b for p in r["players"]), timeout=5)
        login(1, "login", account_b, password)
        restored = wait_lobby("account_restore", lambda r, rs: player_of(r, account_b) is not None
                              and player_of(r, account_b)["slot"] == 1 and bool(player_of(r, account_b)["character"])
                              and r["combatants"] == 2 and r["seats"][1]["away"] == 0 and r["phase"] == "IN_COMBAT"
                              and all(p["slot"] >= 0 for p in r["players"]), timeout=8)
        if player_of(restored, account_b)["id"] != id_b or player_of(restored, account_a)["id"] != id_a:
            issues.append("account restore did not preserve the original PlayerState identity")
        # D12-11/D11-05: the restored seat keeps its cooldown, stamina and Ember Energy; the 4 s Ember Ward is still
        # running unless the reconnect round trips outlasted its natural lifetime (elapsed-time check avoids slow-host flakes).
        grace_want_ward = (time.monotonic() - grace_mend_time) < 3.0
        samples["grace_restore_elapsed"] = round(time.monotonic() - grace_mend_time, 3)
        samples["grace_restore_expects_ward"] = grace_want_ward

        def restored_ok(rows):
            for ps in rows.values():
                ward_active = (ps[1]["ember_ward"] is True and ps[1]["ember_ward_seconds"] > 0
                               and ps[0]["ember_ward"] is True and ps[0]["ember_ward_seconds"] > 0)
                ward_expired = (ps[1]["ember_ward"] is False and ps[1]["ember_ward_seconds"] == 0
                                and ps[0]["ember_ward"] is False and ps[0]["ember_ward_seconds"] == 0)
                if grace_want_ward and not ward_active:
                    return False
                if not grace_want_ward and not (ward_active or ward_expired):
                    return False
                if not (abs(ps[1]["stamina"] - 80) < 0.01 and abs(ps[0]["stamina"] - 100) < 0.01
                        and abs(ps[1]["ember_energy"] - 60) < 0.01 and abs(ps[0]["ember_energy"]) < 0.01
                        and abs(ps[1]["ember_energy_max"] - 100) < 0.01
                        and not ps[0]["dead"] and not ps[1]["dead"]):
                    return False
            return True

        grace_state = wait_read("grace_restored_state", lambda rows, data: restored_ok(rows), timeout=2.5)
        if grace_state is None:
            issues.append("grace_restored_state: restored seat 1 did not keep 80 stamina, 60 Ember Energy or a consistent 4 s Ember Ward on every world")
        wait_hud("hud_restored", lambda hs: any(h["local_slot"] == 1 and h["local_account"] == account_b
                                                and h["local_logged_in"] and not h["login_ui_active"] for h in hs))
        hud_want_ward = (time.monotonic() - grace_mend_time) < 3.0
        samples["hud_restore_elapsed"] = round(time.monotonic() - grace_mend_time, 3)
        samples["hud_restore_expects_ward"] = hud_want_ward

        def restored_hud_ok(hs):
            by_slot = {h["local_slot"]: h for h in hs}
            if 0 not in by_slot or 1 not in by_slot:
                return False
            ward_flags = [by_slot[0]["local_ember_ward"], by_slot[0]["teammate_ember_ward"],
                          by_slot[1]["local_ember_ward"], by_slot[1]["teammate_ember_ward"]]
            ward_ok = all(flag is True for flag in ward_flags) if hud_want_ward else (
                all(flag is True for flag in ward_flags) or all(flag is False for flag in ward_flags))
            return (ward_ok
                    and by_slot[1]["local_skill2_cooldown"] > 0 and by_slot[1]["local_skill2_ready"] is False
                    and abs(by_slot[1]["local_stamina"] - 80) < 0.1 and abs(by_slot[1]["teammate_stamina"] - 100) < 0.1
                    and abs(by_slot[1]["local_ember_energy"] - 60) < 0.1 and abs(by_slot[1]["teammate_ember_energy"]) < 0.1
                    and by_slot[1]["local_ultimate_ready"] is False
                    and by_slot[0]["local_skill2_cooldown"] > 0 and by_slot[0]["local_skill2_ready"] is False
                    and abs(by_slot[0]["local_stamina"] - 100) < 0.1 and abs(by_slot[0]["teammate_stamina"] - 80) < 0.1
                    and abs(by_slot[0]["local_ember_energy"]) < 0.1 and abs(by_slot[0]["teammate_ember_energy"] - 60) < 0.1
                    and by_slot[0]["local_ultimate_ready"] is False)

        if wait_hud("hud_restored_state", lambda hs: restored_hud_ok(hs), timeout=2.0) is None:
            issues.append("hud_restored_state: HUD after the login-grace restore did not show the preserved Q cooldowns, 80/100 stamina, 60 Ember Energy or Ember Ward on both seats")
    except Exception as exc:
        issues.append(str(exc))
    finally:
        if editor_call("status", "")["playing"]:
            editor_call("stop", "")
        deadline = time.monotonic() + 15
        restored_status = editor_call("status", "")
        while time.monotonic() < deadline:
            restored_status = editor_call("status", "")
            if not restored_status["playing"] and restored_status["map"] == initial["map"]:
                break
            time.sleep(0.2)
        else:
            issues.append("Editor not restored")
        if any(editor_call("dirty_packages", {}).values()):
            issues.append("Dirty packages after PIE")
    return {"passed": not issues, "issues": issues, "samples": samples,
            "accounts": [account_a, account_b], "restored_map": restored_status["map"]}


def _skill_pie_start(editor_call, samples):
    """Start the two-client PIE session and seat both clients: auto register/login under the default gate, or use the -AshenNoLogin seats."""
    editor_call("play", "")
    deadline = time.monotonic() + 35
    rows = []
    worlds = {}
    while time.monotonic() < deadline:
        try:
            worlds = editor_call("pie_lobby", {})
        except RuntimeError:
            # During PIE startup a transient /Temp world can exist before the three relay worlds load.
            time.sleep(0.2)
            continue
        rows = list(worlds.values())
        if len(rows) == 3 and sum(r["server"] for r in rows) == 1 and all(len(r["players"]) == 2 for r in rows):
            def lobby_signature(r):
                return (r["match_id"], r["phase"], r["combatants"], r["login_required"],
                        [(p["id"], p["slot"], bool(p["character"]), p["account"], p["logged_in"]) for p in r["players"]])
            if all(lobby_signature(r) == lobby_signature(rows[0]) for r in rows):
                break
        time.sleep(0.2)
    else:
        samples["skill_start_timeout"] = worlds
        raise RuntimeError("PIE three worlds did not start consistently")
    accounts = {}
    if rows[0]["login_required"]:
        suffix = time.strftime("%H%M%S") + f"{int(time.time() * 1000) % 1000:03d}"
        accounts = {"account_a": "sa" + suffix, "account_b": "sb" + suffix, "password": "Relay12345"}
        for slot, key in ((0, "account_a"), (1, "account_b")):
            editor_call("pie_login", {"slot": slot, "action": "register",
                                      "account": accounts[key], "password": accounts["password"]})
    deadline = time.monotonic() + 15
    while time.monotonic() < deadline:
        worlds = editor_call("pie_lobby", {})
        rows = list(worlds.values())
        if (len(rows) == 3 and sum(r["server"] for r in rows) == 1
                and all(r["phase"] == "PREPARING" and r["combatants"] == 2
                        and all(p["slot"] in (0, 1) and bool(p["character"])
                                and (p["logged_in"] or not r["login_required"]) for p in r["players"])
                        for r in rows)):
            break
        time.sleep(0.15)
    else:
        samples["skill_seat_timeout"] = worlds
        raise RuntimeError("PIE clients did not reach PREPARING with two seated characters")
    samples["lobby_login_required"] = bool(rows[0]["login_required"])
    if accounts:
        samples["accounts"] = accounts
    deadline = time.monotonic() + 30
    while not network_report(editor_call("pie_snapshot", {}))["passed"]:
        if time.monotonic() >= deadline:
            raise RuntimeError("Three-world PIE baseline unavailable")
        time.sleep(0.25)


def _run_skill_main(editor_call, initial):
    """D12-01..D12-07: both seat skill sets via GAS: HUD, cost/cooldown, co-op break, Ember Mark resonance, Ember Echo team stamina refund, rejections, restoration, second (Q) skills Ember Mend / Cinder Flare, Cinder Flare resonance with a fresh Ember Mark (x1.5, consumes mark, triggers Ember Echo), and Ember Mend's Ember Ward (4 s -30% incoming damage, expiring back to full damage) with replicated state and HUD feedback (Ward remaining on local and teammate panels)."""
    samples, issues = {}, []

    def action(name="read", slot=0):
        return editor_call("pie_action", {"action": name, "slot": slot})

    def players_of(group):
        return {p["slot"]: p for p in group if "slot" in p}

    def boss_of(group):
        found = [p for p in group if p.get("radius") is not None]
        return found[0] if len(found) == 1 else None

    def wait_rows(label, predicate, timeout=6.0):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            data = action("read", 0)
            samples[label] = data
            if isinstance(data, dict) and len(data) == 3:
                for group in data.values():
                    boss, players = boss_of(group), players_of(group)
                    if boss is None or set(players) != {0, 1} or not predicate(boss, players):
                        break
                else:
                    return data
            time.sleep(0.15)
        return None

    def wait_hud(label, predicate, timeout=6.0):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            data = editor_call("pie_hud", {})
            samples[label] = data
            flat = [row for group in data.values() for row in group]
            if len(flat) == 2 and {row["local_slot"] for row in flat} == {0, 1}:
                by_slot = {row["local_slot"]: row for row in flat}
                if predicate(by_slot):
                    return by_slot
            time.sleep(0.15)
        return None

    def cue_ok(p, slot, client_value):
        # Server world skips the cosmetic cue; both client worlds (owning + simulated proxy) must play it once.
        return p[slot].get("skills") == (0 if p[slot]["server"] else client_value)

    def cue2_ok(p, slot, client_value):
        # D12-03 second-skill cue counters follow the same server/client split as the first skill.
        return p[slot].get("skills2") == (0 if p[slot]["server"] else client_value)

    def probe_health_ok(amount, expected, attempts=6):
        # Heal both server players to 100, apply `amount` through the damage pipeline, and succeed when both
        # land on `expected`. Retries tolerate the Boss's discrete Quake/Cleave damage hitting in the same window.
        for _ in range(attempts):
            editor_call("pie_asc_health", {"health": 100})
            result = editor_call("pie_asc_damage", {"amount": amount})
            if isinstance(result, list) and len(result) == 2 and all(abs(e.get("health", 0) - expected) < 0.5 for e in result):
                return True
        return False

    try:
        _skill_pie_start(editor_call, samples)
        action("boss", 0)
        opening = wait_rows("opening", lambda b, p: b["action"] == "Quake" and b["radius"] == 300 and b["seconds"] > 0
                            and b["focus"] == 0 and b["hp"] == 240 and b["break_progress"] == 0
                            and b["break_count"] == 0 and not b["broken"] and b["break_interrupted"] == 0
                            and b["ember_mark"] is False and b["ember_mark_seconds"] == 0
                            and b["landed"] == 0 and p[0]["hp"] == 100 and p[1]["hp"] == 100
                            and p[0]["stamina"] == 100 and p[1]["stamina"] == 100, timeout=5)
        if opening is None:
            issues.append("opening: Boss Quake warning did not start consistently on all three worlds")
        else:
            hud = wait_hud("hud_ready", lambda hs: hs[0]["local_skill_name"] == "Ember Nova"
                           and hs[1]["local_skill_name"] == "Cinder Lance"
                           and hs[0]["local_skill_cost"] == 30 and hs[1]["local_skill_cost"] == 25
                           and all(h["local_skill_cooldown"] == 0 and h["local_skill_ready"] for h in hs.values())
                           and hs[0]["local_skill2_name"] == "Ember Mend" and hs[1]["local_skill2_name"] == "Cinder Flare"
                           and hs[0]["local_skill2_cost"] == 20 and hs[1]["local_skill2_cost"] == 15
                           and all(h["local_skill2_cooldown"] == 0 and h["local_skill2_ready"] for h in hs.values())
                           and hs[0]["boss_ember_marked"] is False and hs[0]["boss_ember_mark_seconds"] == 0)
            if hud is None:
                issues.append("hud_ready: local seat skill/second-skill name/cost/ready not shown on both clients")

            # Ember Nova (slot 0): close-range AoE, 30 stamina, 5 s cooldown, 30 damage -> progress 1/2,
            # and marks the surviving Boss with a 6 s Ember Mark.
            action("skill", 0)
            nova = wait_rows("nova_hit", lambda b, p: b["action"] == "Quake" and b["hp"] == 210
                             and b["break_progress"] == 1 and b["break_count"] == 0 and not b["broken"]
                             and b["ember_mark"] is True and 2.0 < b["ember_mark_seconds"] <= 6.01
                             and b["landed"] == 0 and p[0]["stamina"] == 70 and p[1]["stamina"] == 100
                             and p[0]["hp"] == 100 and p[1]["hp"] == 100
                             and cue_ok(p, 0, 1) and cue_ok(p, 1, 0), timeout=3)
            if nova is None:
                issues.append("nova_hit: Ember Nova did not deal 30, spend 30 stamina, apply Ember Mark, replicate its cue and advance break to 1/2")
            else:
                hud = wait_hud("hud_nova", lambda hs: hs[0]["local_skill_cooldown"] > 0.5
                               and not hs[0]["local_skill_ready"] and abs(hs[0]["local_stamina"] - 70) < 0.1
                               and hs[1]["local_skill_cooldown"] == 0 and hs[1]["local_skill_ready"]
                               and abs(hs[1]["local_stamina"] - 100) < 0.1
                               and hs[0]["boss_ember_marked"] is True and hs[0]["boss_ember_mark_seconds"] > 0)
                if hud is None:
                    issues.append("hud_nova: local cooldown/stamina/ready did not update for slot 0 only or Ember Mark was not shown")

            # Cinder Lance (slot 1): forward lane, 25 stamina, 4 s cooldown; Ember Mark resonance deals 60
            # instead of 40 and consumes the mark while completing the co-op break (240 - 30 - 60 = 150).
            # D12-04 Ember Echo: consuming the mark restores 10 stamina to both living seated players
            # (slot 0 70 -> 80, slot 1 100 - 25 -> 75 + 10 = 85).
            action("skill", 1)
            broken = wait_rows("broken", lambda b, p: b["action"] == "Broken" and b["broken"] and b["radius"] == 0
                               and b["segments"] == 0 and b["broken_seconds"] > 0 and b["hp"] == 150
                               and b["ember_mark"] is False and b["ember_mark_seconds"] == 0
                               and b["landed"] == 0 and b["break_progress"] == 0 and b["break_count"] == 1
                               and b["break_interrupted"] == 0 and p[0]["stamina"] == 80 and p[1]["stamina"] == 85
                               and p[0]["hp"] == 100 and p[1]["hp"] == 100
                               and cue_ok(p, 0, 1) and cue_ok(p, 1, 1), timeout=3)
            if broken is None:
                issues.append("broken: Cinder Lance did not deal 60 with Ember Mark resonance, consume the mark, trigger Ember Echo (+10 stamina to both seats), spend 25 stamina, replicate its cue or complete the co-op break")
            else:
                hud = wait_hud("hud_broken", lambda hs: hs[0]["local_skill_cooldown"] > 0.5
                               and hs[1]["local_skill_cooldown"] > 0.5
                               and not hs[0]["local_skill_ready"] and not hs[1]["local_skill_ready"]
                               and abs(hs[0]["local_stamina"] - 80) < 0.1 and abs(hs[1]["local_stamina"] - 85) < 0.1
                               and hs[0]["boss_ember_marked"] is False and hs[0]["boss_ember_mark_seconds"] == 0)
                if hud is None:
                    issues.append("hud_broken: both seat cooldowns were not shown to their owning clients, Ember Echo stamina was not shown, or Ember Mark was not cleared")

            # Cooldown rejection: recasting Nova during its cooldown consumes nothing and deals no damage/cue.
            action("skill", 0)
            time.sleep(0.45)
            recast = action("read", 0)
            samples["after_cooldown_reject"] = recast
            for group in recast.values():
                boss, players = boss_of(group), players_of(group)
                if (boss is None or set(players) != {0, 1} or boss["hp"] != 150 or boss["break_count"] != 1
                        or players[0]["stamina"] != 80 or not cue_ok(players, 0, 1)):
                    issues.append("after_cooldown_reject: recast during cooldown changed state or sent a cue")
                    break

            # Wait for Nova's 5 s cooldown to expire, then drain stamina to 10: cast must be rejected without side effects.
            deadline = time.monotonic() + 7.5
            while time.monotonic() < deadline:
                flat = [row for group in editor_call("pie_hud", {}).values() for row in group]
                local0 = next((row for row in flat if row.get("local_slot") == 0), None)
                if local0 is not None and local0["local_skill_cooldown"] == 0:
                    break
                time.sleep(0.15)
            else:
                issues.append("cooldown_expiry: slot 0 skill cooldown did not expire within 7.5 s")
            editor_call("pie_asc_stamina", {"stamina": 10})
            low = wait_rows("low_stamina", lambda b, p: p[0]["stamina"] == 10 and p[1]["stamina"] == 10, timeout=3)
            if low is None:
                issues.append("low_stamina: server stamina setup did not replicate to all worlds")
            action("skill", 0)
            time.sleep(0.45)
            rejected = action("read", 0)
            samples["after_low_stamina_reject"] = rejected
            for group in rejected.values():
                boss, players = boss_of(group), players_of(group)
                if (boss is None or set(players) != {0, 1} or boss["hp"] != 150 or players[0]["stamina"] != 10
                        or not cue_ok(players, 0, 1)):
                    issues.append("after_low_stamina_reject: cast without enough stamina changed state or sent a cue")
                    break
            hud = wait_hud("hud_low_stamina", lambda hs: hs[0]["local_skill_name"] == "Ember Nova"
                           and hs[0]["local_skill_cooldown"] == 0 and not hs[0]["local_skill_ready"]
                           and hs[0]["local_stamina"] == 10 and hs[0]["local_skill_cost"] == 30)
            if hud is None:
                issues.append("hud_low_stamina: HUD did not show the equipped skill as not ready at 10 stamina")

            # The resonance hit consumed the mark: restore stamina and verify an unmarked Cinder Lance
            # (its 4 s cooldown has already elapsed) deals its base 40 damage (150 - 40 = 110) and triggers
            # no Ember Echo (slot 1 stays at 100 - 25 = 75, slot 0 stays at 100).
            editor_call("pie_asc_stamina", {"stamina": 100})
            restored = wait_rows("stamina_restored", lambda b, p: p[0]["stamina"] == 100 and p[1]["stamina"] == 100
                                 and b["ember_mark"] is False, timeout=3)
            if restored is None:
                issues.append("stamina_restored: stamina reset to 100 did not replicate to all worlds")
            action("skill", 1)
            base_lance = wait_rows("unmarked_lance", lambda b, p: b["hp"] == 110 and b["ember_mark"] is False
                                   and b["ember_mark_seconds"] == 0 and p[0]["stamina"] == 100 and p[1]["stamina"] == 75
                                   and cue_ok(p, 0, 1) and cue_ok(p, 1, 2), timeout=3)
            if base_lance is None:
                issues.append("unmarked_lance: Cinder Lance without Ember Mark did not deal base 40 or cue counts mismatched")

            # D12-03 second skills (Q): slot 0 Ember Mend restores 30 stamina to self and the living teammate
            # within 520 cm for a 20 stamina cost and 8 s cooldown; slot 1 Cinder Flare deals 20 in a forward
            # 520 cm / +-70 degree cone for 15 stamina and a 6 s cooldown.
            editor_call("pie_asc_health", {"health": 100})
            editor_call("pie_asc_stamina", {"stamina": 40, "slot": 0})
            editor_call("pie_asc_stamina", {"stamina": 30, "slot": 1})
            mend_setup = wait_rows("mend_setup", lambda b, p: b["hp"] == 110 and p[0]["stamina"] == 40
                                   and p[1]["stamina"] == 30, timeout=3)
            if mend_setup is None:
                issues.append("mend_setup: per-seat stamina setup (40/30) did not replicate")
            hud = wait_hud("hud_mend_ready", lambda hs: hs[0]["local_skill2_name"] == "Ember Mend"
                           and hs[0]["local_skill2_cost"] == 20 and hs[0]["local_skill2_cooldown"] == 0
                           and hs[0]["local_skill2_ready"] and abs(hs[0]["local_stamina"] - 40) < 0.1
                           and hs[1]["local_skill2_name"] == "Cinder Flare" and hs[1]["local_skill2_cost"] == 15
                           and hs[1]["local_skill2_cooldown"] == 0 and hs[1]["local_skill2_ready"]
                           and abs(hs[1]["local_stamina"] - 30) < 0.1)
            if hud is None:
                issues.append("hud_mend_ready: second-skill name/cost/cooldown/readiness not shown for both seats")
            action("skill2", 0)
            mend = wait_rows("ember_mend", lambda b, p: b["hp"] == 110 and p[0]["stamina"] == 50
                             and p[1]["stamina"] == 60 and cue2_ok(p, 0, 1) and cue2_ok(p, 1, 0), timeout=3)
            if mend is None:
                issues.append("ember_mend: Ember Mend did not spend 20 and restore 30 stamina to self (40->50) and teammate (30->60) or cue counts mismatched")
            else:
                hud = wait_hud("hud_mend", lambda hs: hs[0]["local_skill2_cooldown"] > 0.5
                               and not hs[0]["local_skill2_ready"] and abs(hs[0]["local_stamina"] - 50) < 0.1
                               and hs[1]["local_skill2_cooldown"] == 0 and hs[1]["local_skill2_ready"]
                               and abs(hs[1]["local_stamina"] - 60) < 0.1)
                if hud is None:
                    issues.append("hud_mend: Ember Mend cooldown/stamina/readiness did not update correctly")

            # Ember Mend cooldown rejection: recasting during its 8 s cooldown consumes nothing and sends no cue.
            action("skill2", 0)
            time.sleep(0.45)
            rejected = action("read", 0)
            samples["after_mend_cooldown_reject"] = rejected
            for group in rejected.values():
                boss, players = boss_of(group), players_of(group)
                if (boss is None or set(players) != {0, 1} or boss["hp"] != 110
                        or players[0]["stamina"] != 50 or players[1]["stamina"] != 60
                        or not cue2_ok(players, 0, 1) or not cue2_ok(players, 1, 0)):
                    issues.append("after_mend_cooldown_reject: Ember Mend recast during cooldown changed state or sent a cue")
                    break

            # Cinder Flare (slot 1): forward cone, 20 damage to the non-Broken, unmarked Boss (110 -> 90),
            # 15 stamina, 6 s cooldown; without Ember Mark no 1.5x resonance or Ember Echo applies
            # (D12-05 adds the marked resonance case at the end).
            editor_call("pie_asc_health", {"health": 100})
            editor_call("pie_asc_stamina", {"stamina": 100, "slot": 1})
            flare_setup = wait_rows("flare_setup", lambda b, p: b["hp"] == 110 and b["action"] != "Broken"
                                    and p[0]["stamina"] == 50 and p[1]["stamina"] == 100, timeout=3)
            if flare_setup is None:
                issues.append("flare_setup: slot 1 stamina 100 did not replicate or Boss was not ready")
            action("skill2", 1)
            flare = wait_rows("cinder_flare", lambda b, p: b["hp"] == 90 and b["action"] != "Broken"
                              and p[0]["stamina"] == 50 and p[1]["stamina"] == 85
                              and cue2_ok(p, 0, 1) and cue2_ok(p, 1, 1), timeout=3)
            if flare is None:
                issues.append("cinder_flare: Cinder Flare did not deal 20 (Boss 110->90), spend 15 stamina or replicate its cue")
            else:
                hud = wait_hud("hud_flare", lambda hs: hs[1]["local_skill2_cooldown"] > 0.5
                               and not hs[1]["local_skill2_ready"] and abs(hs[1]["local_stamina"] - 85) < 0.1
                               and abs(hs[0]["local_stamina"] - 50) < 0.1)
                if hud is None:
                    issues.append("hud_flare: Cinder Flare cooldown/stamina/readiness did not update for slot 1")

            # Cinder Flare cooldown rejection: recasting during its 6 s cooldown has no side effects.
            action("skill2", 1)
            time.sleep(0.45)
            rejected = action("read", 0)
            samples["after_flare_cooldown_reject"] = rejected
            for group in rejected.values():
                boss, players = boss_of(group), players_of(group)
                if (boss is None or set(players) != {0, 1} or boss["hp"] != 90
                        or players[0]["stamina"] != 50 or players[1]["stamina"] != 85
                        or not cue2_ok(players, 0, 1) or not cue2_ok(players, 1, 1)):
                    issues.append("after_flare_cooldown_reject: Cinder Flare recast during cooldown changed state or sent a cue")
                    break

            # Wait for Cinder Flare's 6 s cooldown then drain slot 1 to 10 stamina: the cast must be rejected
            # (no damage, no cost, no cue) and the HUD must show it as not ready.
            deadline = time.monotonic() + 8.0
            last_heal = 0.0
            while time.monotonic() < deadline:
                flat = [row for group in editor_call("pie_hud", {}).values() for row in group]
                if any(row.get("local_health", 100) < 100 for row in flat) and time.monotonic() - last_heal > 0.8:
                    editor_call("pie_asc_health", {"health": 100})
                    last_heal = time.monotonic()
                local1 = next((row for row in flat if row.get("local_slot") == 1), None)
                if local1 is not None and local1["local_skill2_cooldown"] == 0:
                    break
                time.sleep(0.15)
            else:
                issues.append("flare_cooldown_expiry: slot 1 second-skill cooldown did not expire within 8 s")
            editor_call("pie_asc_stamina", {"stamina": 10, "slot": 1})
            flare_low = wait_rows("flare_low_stamina", lambda b, p: b["hp"] == 90
                                  and p[0]["stamina"] == 50 and p[1]["stamina"] == 10, timeout=3)
            if flare_low is None:
                issues.append("flare_low_stamina: slot 1 stamina 10 did not replicate")
            action("skill2", 1)
            time.sleep(0.45)
            rejected = action("read", 0)
            samples["after_flare_low_stamina_reject"] = rejected
            for group in rejected.values():
                boss, players = boss_of(group), players_of(group)
                if (boss is None or set(players) != {0, 1} or boss["hp"] != 90
                        or players[0]["stamina"] != 50 or players[1]["stamina"] != 10
                        or not cue2_ok(players, 0, 1) or not cue2_ok(players, 1, 1)):
                    issues.append("after_flare_low_stamina_reject: Cinder Flare without enough stamina changed state or sent a cue")
                    break
            hud = wait_hud("hud_flare_low_stamina", lambda hs: hs[1]["local_skill2_name"] == "Cinder Flare"
                           and hs[1]["local_skill2_cooldown"] == 0 and not hs[1]["local_skill2_ready"]
                           and hs[1]["local_stamina"] == 10 and hs[1]["local_skill2_cost"] == 15)
            if hud is None:
                issues.append("hud_flare_low_stamina: HUD did not show Cinder Flare as not ready at 10 stamina")

            # Wait for Ember Mend's 8 s cooldown then drain slot 0 to 10 stamina: the cast must be rejected.
            deadline = time.monotonic() + 9.0
            last_heal = 0.0
            while time.monotonic() < deadline:
                flat = [row for group in editor_call("pie_hud", {}).values() for row in group]
                if any(row.get("local_health", 100) < 100 for row in flat) and time.monotonic() - last_heal > 0.8:
                    editor_call("pie_asc_health", {"health": 100})
                    last_heal = time.monotonic()
                local0 = next((row for row in flat if row.get("local_slot") == 0), None)
                if local0 is not None and local0["local_skill2_cooldown"] == 0:
                    break
                time.sleep(0.15)
            else:
                issues.append("mend_cooldown_expiry: slot 0 second-skill cooldown did not expire within 9 s")
            editor_call("pie_asc_stamina", {"stamina": 10, "slot": 0})
            mend_low = wait_rows("mend_low_stamina", lambda b, p: b["hp"] == 90
                                 and p[0]["stamina"] == 10 and p[1]["stamina"] == 10, timeout=3)
            if mend_low is None:
                issues.append("mend_low_stamina: slot 0 stamina 10 did not replicate")
            action("skill2", 0)
            time.sleep(0.45)
            rejected = action("read", 0)
            samples["after_mend_low_stamina_reject"] = rejected
            for group in rejected.values():
                boss, players = boss_of(group), players_of(group)
                if (boss is None or set(players) != {0, 1} or boss["hp"] != 90
                        or players[0]["stamina"] != 10 or players[1]["stamina"] != 10
                        or not cue2_ok(players, 0, 1) or not cue2_ok(players, 1, 1)):
                    issues.append("after_mend_low_stamina_reject: Ember Mend without enough stamina changed state or sent a cue")
                    break
            hud = wait_hud("hud_mend_low_stamina", lambda hs: hs[0]["local_skill2_name"] == "Ember Mend"
                           and hs[0]["local_skill2_cooldown"] == 0 and not hs[0]["local_skill2_ready"]
                           and hs[0]["local_stamina"] == 10 and hs[0]["local_skill2_cost"] == 20)
            if hud is None:
                issues.append("hud_mend_low_stamina: HUD did not show Ember Mend as not ready at 10 stamina")

            # D12-05 Cinder Flare resonance: a fresh Ember Mark (Nova 90 -> 60, slot 0 stamina 70) makes
            # Cinder Flare deal 30 (20 x 1.5) to the Boss (60 -> 30), consume the mark and trigger Ember Echo
            # (slot 0 70 -> 80, slot 1 100 - 15 + 10 = 95); total skill cue counts advance to 3/3 (slot 0
            # Nova x2 + Mend x1, slot 1 Lance x2 + Flare x1) then 3/4 with Q cues 1/2 on both clients.
            # If both hits land inside one Boss warning the second hit may also complete the co-op break
            # (action Broken, break_count 2); the 30 damage confirms resonance applied before that, so the
            # Broken state itself is not asserted here.
            editor_call("pie_asc_health", {"health": 100})
            editor_call("pie_asc_stamina", {"stamina": 100, "slot": 0})
            editor_call("pie_asc_stamina", {"stamina": 100, "slot": 1})
            echo_setup = wait_rows("echo_flare_setup", lambda b, p: b["hp"] == 90 and b["action"] != "Broken"
                                   and b["ember_mark"] is False and p[0]["stamina"] == 100 and p[1]["stamina"] == 100,
                                   timeout=3)
            if echo_setup is None:
                issues.append("echo_flare_setup: stamina 100/100 setup for flare resonance did not replicate")
            action("skill", 0)
            nova_again = wait_rows("nova_mark_again", lambda b, p: b["hp"] == 60 and b["action"] != "Broken"
                                   and b["ember_mark"] is True and 2.0 < b["ember_mark_seconds"] <= 6.01
                                   and p[0]["stamina"] == 70 and p[1]["stamina"] == 100
                                   and p[0]["hp"] > 0 and p[1]["hp"] > 0
                                   and cue_ok(p, 0, 3) and cue_ok(p, 1, 3), timeout=3)
            if nova_again is None:
                issues.append("nova_mark_again: Ember Nova did not mark the Boss (90->60) with p0 stamina 70 and skill cue counts 3/3")
            action("skill2", 1)
            flare_echo = wait_rows("flare_resonance", lambda b, p: b["hp"] == 30
                                   and b["ember_mark"] is False and b["ember_mark_seconds"] == 0
                                   and p[0]["stamina"] == 80 and p[1]["stamina"] == 95
                                   and p[0]["hp"] > 0 and p[1]["hp"] > 0
                                   and cue_ok(p, 0, 3) and cue_ok(p, 1, 4)
                                   and cue2_ok(p, 0, 1) and cue2_ok(p, 1, 2), timeout=3)
            if flare_echo is None:
                issues.append("flare_resonance: Cinder Flare did not deal 30 (20 x 1.5) with Ember Mark resonance, consume the mark, trigger Ember Echo (+10 to both seats) or advance the cue counts")
            else:
                hud = wait_hud("hud_flare_resonance", lambda hs: hs[1]["local_skill2_cooldown"] > 0.5
                               and not hs[1]["local_skill2_ready"] and abs(hs[1]["local_stamina"] - 95) < 0.1
                               and abs(hs[0]["local_stamina"] - 80) < 0.1
                               and hs[0]["boss_ember_marked"] is False and hs[0]["boss_ember_mark_seconds"] == 0)
                if hud is None:
                    issues.append("hud_flare_resonance: HUD did not show Cinder Flare on cooldown, Ember Echo stamina 80/95 or cleared Ember Mark")

            # D12-06 Ember Ward: Ember Mend also grants a ~4 s State.EmberWard (-30% incoming damage) to both
            # healed players. With the ward active a 20 probe drops health by only 14 (100 -> 86); after it
            # expires the same probe drops the full 20 (100 -> 80). Health is set to 100 immediately before each
            # probe and pie_asc_damage returns the server-side post-damage health, isolating the Boss's attacks.
            editor_call("pie_asc_health", {"health": 100})
            editor_call("pie_asc_stamina", {"stamina": 60, "slot": 0})
            editor_call("pie_asc_stamina", {"stamina": 60, "slot": 1})
            ward_setup = wait_rows("ward_setup", lambda b, p: b["hp"] == 30 and p[0]["stamina"] == 60
                                   and p[1]["stamina"] == 60, timeout=3)
            if ward_setup is None:
                issues.append("ward_setup: 60/60 stamina did not replicate for the Ember Ward case")
            deadline = time.monotonic() + 9.0
            while time.monotonic() < deadline:
                flat = [row for group in editor_call("pie_hud", {}).values() for row in group]
                local0 = next((row for row in flat if row.get("local_slot") == 0), None)
                if local0 is not None and local0["local_skill2_cooldown"] == 0:
                    break
                time.sleep(0.15)
            else:
                issues.append("ward_mend_cooldown: slot 0 Ember Mend cooldown did not expire before the Ember Ward case")
            action("skill2", 0)
            ward = wait_rows("ember_ward", lambda b, p: b["hp"] == 30 and p[0]["stamina"] == 70
                             and p[1]["stamina"] == 90 and cue2_ok(p, 0, 2) and cue2_ok(p, 1, 2)
                             and p[0]["ember_ward"] is True and p[1]["ember_ward"] is True
                             and p[0]["ember_ward_seconds"] > 0 and p[1]["ember_ward_seconds"] > 0, timeout=3)
            if ward is None:
                issues.append("ember_ward: Ember Mend did not spend 20, heal both seats to 70/90 or replicate Ember Ward state for the Ember Ward cast")
            hud = wait_hud("hud_ember_ward", lambda hs: hs[0]["local_ember_ward"] is True
                           and hs[0]["teammate_ember_ward"] is True
                           and hs[1]["local_ember_ward"] is True
                           and hs[1]["teammate_ember_ward"] is True
                           and hs[0]["local_ember_ward_seconds"] > 0
                           and hs[1]["local_ember_ward_seconds"] > 0, timeout=3)
            if hud is None:
                issues.append("hud_ember_ward: HUD did not show Ember Ward (local + teammate) with remaining seconds on both clients")
            if not probe_health_ok(20, 86):
                issues.append("ember_ward_reduction: Ember Ward did not reduce 20 incoming damage to 14 (server health should be 86)")
            deadline = time.monotonic() + 5.5
            last_heal = 0.0
            while time.monotonic() < deadline:
                if time.monotonic() - last_heal > 1.0:
                    editor_call("pie_asc_health", {"health": 100})
                    last_heal = time.monotonic()
                time.sleep(0.2)
            if not probe_health_ok(20, 80):
                issues.append("ember_ward_expiry: Ember Ward did not expire (20 damage should drop server health to 80)")
            expired = wait_rows("ember_ward_expired", lambda b, p: p[0]["ember_ward"] is False
                                and p[1]["ember_ward"] is False, timeout=3)
            if expired is None:
                issues.append("ember_ward_expired: replicated Ember Ward state did not clear on expiry")
            hud = wait_hud("hud_ember_ward_expired", lambda hs: hs[0]["local_ember_ward"] is False
                           and hs[0]["teammate_ember_ward"] is False
                           and hs[1]["local_ember_ward"] is False
                           and hs[1]["teammate_ember_ward"] is False, timeout=3)
            if hud is None:
                issues.append("hud_ember_ward_expired: HUD still showed Ember Ward after it expired")
    except Exception as exc:
        issues.append(f"{type(exc).__name__}: {exc}")
    finally:
        if editor_call("status", "")["playing"]:
            editor_call("stop", "")
        deadline = time.monotonic() + 15
        restored_status = editor_call("status", "")
        while time.monotonic() < deadline:
            restored_status = editor_call("status", "")
            if not restored_status["playing"] and restored_status["map"] == initial["map"]:
                break
            time.sleep(0.2)
        else:
            issues.append("Editor not restored")
        if any(editor_call("dirty_packages", {}).values()):
            issues.append("Dirty packages after PIE")
    return {"passed": not issues, "issues": issues, "samples": samples, "restored_map": restored_status["map"]}


def _run_skill_edges(editor_call, initial):
    """D12-08: default login gate skill run, E/Q key binding injection, ordinary enemy trades, temp/death cast rejections, respawn ward/cooldown rules, stamina caps and Boss Broken x resonance stacking."""
    samples, issues = {}, []
    skill_casts, second_casts = [0, 0], [0, 0]

    def action(name="read", slot=0):
        return editor_call("pie_action", {"action": name, "slot": slot})

    def players_of(group):
        return {p["slot"]: p for p in group if "slot" in p}

    def all_enemies(group):
        return [p for p in group if "enemy" in p]

    def living_enemy_of(group):
        found = [p for p in all_enemies(group) if p["hp"] > 0 and not p["dead_tag"]]
        return found[0] if len(found) == 1 else None

    def boss_of(group):
        found = [p for p in group if p.get("radius") is not None]
        return found[0] if len(found) == 1 else None

    def dist2d(a, b):
        return math.hypot(a[0] - b[0], a[1] - b[1])

    def cues_ok(p):
        # Server worlds never play cosmetic cues. skills counts every skill cue (E and Q), skills2 only Q cues.
        return (all(p[s].get("skills") == (0 if p[s]["server"] else skill_casts[s] + second_casts[s]) for s in (0, 1))
                and all(p[s].get("skills2") == (0 if p[s]["server"] else second_casts[s]) for s in (0, 1)))

    def wait_state(label, predicate, timeout=6.0, kind="players"):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            data = action("read", 0)
            samples[label] = data
            if isinstance(data, dict) and len(data) == 3:
                for group in data.values():
                    players = players_of(group)
                    if set(players) != {0, 1}:
                        break
                    if kind == "enemy":
                        entity = living_enemy_of(group)
                        if entity is None or not predicate(entity, players):
                            break
                    elif kind == "boss":
                        entity = boss_of(group)
                        if entity is None or not predicate(entity, players):
                            break
                    elif not predicate(players):
                        break
                else:
                    return data
            time.sleep(0.12)
        return None

    def enemy_name_of(data):
        if isinstance(data, dict):
            for group in data.values():
                living = living_enemy_of(group)
                if living:
                    return living["enemy"]
        return None

    def wait_dead_enemy(label, name, predicate, timeout=3.0):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            data = action("read", 0)
            samples[label] = data
            if isinstance(data, dict) and len(data) == 3:
                for group in data.values():
                    players = players_of(group)
                    matches = [e for e in all_enemies(group) if e["enemy"] == name]
                    if (set(players) != {0, 1} or len(matches) != 1 or matches[0]["hp"] > 0
                            or not matches[0]["dead_tag"] or matches[0]["action"] != "Dead"
                            or not predicate(matches[0], players)):
                        break
                else:
                    return data
            time.sleep(0.12)
        return None

    def wait_no_enemies(label, timeout=7.0):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            data = action("read", 0)
            if isinstance(data, dict) and len(data) == 3 and all(not all_enemies(group) for group in data.values()):
                samples[label] = data
                return data
            time.sleep(0.15)
        return None

    def wait_hud(label, predicate, timeout=6.0):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            data = editor_call("pie_hud", {})
            samples[label] = data
            flat = [row for group in data.values() for row in group]
            if len(flat) == 2 and {row["local_slot"] for row in flat} == {0, 1}:
                by_slot = {row["local_slot"]: row for row in flat}
                if predicate(by_slot):
                    return by_slot
            time.sleep(0.12)
        return None

    def wait_ready(label, slot, second, timeout=12.0):
        key = "local_skill2_cooldown" if second else "local_skill_cooldown"
        if wait_hud(label, lambda hs: hs[slot][key] == 0, timeout=timeout) is None:
            issues.append(f"{label}: slot {slot} {'Q' if second else 'E'} cooldown did not expire")
            return False
        return True

    def reset_players(label, stamina=(100, 100), health=100):
        editor_call("pie_asc_health", {"health": health})
        editor_call("pie_asc_stamina", {"stamina": stamina[0], "slot": 0})
        editor_call("pie_asc_stamina", {"stamina": stamina[1], "slot": 1})
        ok = wait_state(label, lambda p: abs(p[0]["hp"] - health) < 0.01 and abs(p[1]["hp"] - health) < 0.01
                        and abs(p[0]["stamina"] - stamina[0]) < 0.01 and abs(p[1]["stamina"] - stamina[1]) < 0.01
                        and not p[0]["dead"] and not p[1]["dead"], timeout=3.0)
        if ok is None:
            issues.append(f"{label}: health/stamina reset to {health}/{stamina} did not replicate")
            return False
        return True

    def snapshot_effects(label, expected, timeout=2.0):
        deadline = time.monotonic() + timeout
        effects = None
        while time.monotonic() < deadline:
            worlds = editor_call("pie_snapshot", {})
            report = network_report(worlds)
            rows = _respawn_rows(worlds)
            server_worlds = report.get("server_worlds", [])
            if len(server_worlds) == 1:
                effects = {entry.get("slot"): entry.get("active_effects")
                           for entry in rows.get(server_worlds[0], {}).values()}
                if effects == expected:
                    break
            time.sleep(0.12)
        samples[label] = effects
        return effects

    try:
        _skill_pie_start(editor_call, samples)
        if wait_state("edge_baseline", lambda p: p[0]["hp"] == 100 and p[1]["hp"] == 100
                      and p[0]["stamina"] == 100 and p[1]["stamina"] == 100, timeout=4.0) is None:
            issues.append("edge_baseline: both seated characters not at full health/stamina")
        if wait_hud("edge_hud_baseline", lambda hs: hs[0]["local_skill_name"] == "Ember Nova"
                    and hs[1]["local_skill_name"] == "Cinder Lance"
                    and hs[0]["local_skill2_name"] == "Ember Mend"
                    and hs[1]["local_skill2_name"] == "Cinder Flare"
                    and all(h["local_skill_cooldown"] == 0 and h["local_skill2_cooldown"] == 0 for h in hs.values()),
                    timeout=4.0) is None:
            issues.append("edge_hud_baseline: HUD did not show ready seat skills on both clients")

        # --- 1. Real E/Q key binding injection (owning client InputKey -> BindKey -> RequestSkill/RequestSkill2) ---
        skill_casts[0] += 1
        action("key_e", 0)
        if wait_state("key_e_nova", lambda p: p[0]["stamina"] == 70 and p[1]["stamina"] == 100
                      and p[0]["hp"] == 100 and p[1]["hp"] == 100 and cues_ok(p), timeout=3.0) is None:
            issues.append("key_e_nova: injected E key did not cast Ember Nova through the key binding")
        if wait_hud("key_e_hud", lambda hs: hs[0]["local_skill_cooldown"] > 0.5 and not hs[0]["local_skill_ready"]
                    and abs(hs[0]["local_stamina"] - 70) < 0.1 and hs[1]["local_skill_cooldown"] == 0
                    and hs[1]["local_skill_ready"], timeout=3.0) is None:
            issues.append("key_e_hud: injected E key did not show slot 0 cooldown/stamina in HUD")
        editor_call("pie_asc_stamina", {"stamina": 40, "slot": 0})
        editor_call("pie_asc_stamina", {"stamina": 30, "slot": 1})
        if wait_state("key_q_setup", lambda p: p[0]["stamina"] == 40 and p[1]["stamina"] == 30, timeout=3.0) is None:
            issues.append("key_q_setup: 40/30 stamina did not replicate")
        second_casts[0] += 1
        action("key_q", 0)
        if wait_state("key_q_mend", lambda p: p[0]["stamina"] == 50 and p[1]["stamina"] == 60
                      and p[0]["hp"] == 100 and p[1]["hp"] == 100
                      and p[0]["ember_ward"] is True and p[1]["ember_ward"] is True
                      and p[0]["ember_ward_seconds"] > 0 and p[1]["ember_ward_seconds"] > 0
                      and cues_ok(p), timeout=3.0) is None:
            issues.append("key_q_mend: injected Q key did not cast Ember Mend (or ward/cue state mismatched)")
        if wait_hud("key_q_hud", lambda hs: hs[0]["local_skill2_cooldown"] > 0.5 and not hs[0]["local_skill2_ready"]
                    and hs[0]["local_ember_ward"] is True and hs[0]["teammate_ember_ward"] is True
                    and hs[1]["local_ember_ward"] is True and hs[1]["teammate_ember_ward"] is True
                    and hs[1]["local_skill2_cooldown"] == 0, timeout=3.0) is None:
            issues.append("key_q_hud: injected Q key did not show cooldown/Ember Ward in HUD")

        # --- 2. Ordinary melee enemy: Nova + fresh Ember Mark, marked Lance + Echo with stamina caps, unmarked Flare kill ---
        wait_ready("enemy_b_wait_nova", 0, False, timeout=8.0)
        wait_ready("enemy_b_wait_mend", 0, True, timeout=10.0)
        if wait_state("enemy_b_ward_gone", lambda p: p[0]["ember_ward"] is False and p[1]["ember_ward"] is False,
                      timeout=5.0) is None:
            issues.append("enemy_b_ward_gone: Ember Ward from the key test did not expire before the enemy phase")
        reset_players("enemy_b_setup", (100, 100), 100)
        pre = action("read", 0)
        if any(all_enemies(group) for group in pre.values()):
            issues.append("enemy_b_setup: an enemy was already present before spawning")
        action("enemy", 1)
        spawned = wait_state("enemy_b_spawn", lambda e, p: e["hp"] == 100 and e["ember_mark"] is False,
                             timeout=4.0, kind="enemy")
        enemy_b = enemy_name_of(spawned) if spawned is not None else None
        if enemy_b is None:
            issues.append("enemy_b_spawn: ordinary enemy did not spawn at full health in front of slot 1")
        else:
            action("approach", 0)
            if wait_state("enemy_b_nova_range", lambda e, p: dist2d(p[0]["pos"], e["pos"]) < 330.0,
                          timeout=4.0, kind="enemy") is None:
                issues.append("enemy_b_nova_range: slot 0 approach did not reach Ember Nova range")
            skill_casts[0] += 1
            action("skill", 0)
            if wait_state("enemy_b_nova", lambda e, p: e["hp"] == 70 and e["ember_mark"] is True
                          and e["ember_mark_seconds"] > 3.5
                          and p[0]["stamina"] == 70 and p[1]["stamina"] == 100 and cues_ok(p),
                          timeout=3.0, kind="enemy") is None:
                issues.append("enemy_b_nova: Ember Nova on an ordinary enemy did not deal 30, spend 30 stamina or apply Ember Mark")
            editor_call("pie_asc_stamina", {"stamina": 95, "slot": 0})
            if wait_state("enemy_b_lance_setup", lambda e, p: e["hp"] == 70 and e["ember_mark"] is True
                          and e["ember_mark_seconds"] > 2.5
                          and p[0]["stamina"] == 95 and p[1]["stamina"] == 100, timeout=3.0, kind="enemy") is None:
                issues.append("enemy_b_lance_setup: marked enemy + 95/100 stamina setup did not replicate")
            skill_casts[1] += 1
            action("skill", 1)
            resonance = wait_state("enemy_b_marked_lance", lambda e, p: e["hp"] == 10 and not e["dead_tag"]
                                   and e["ember_mark"] is False and e["ember_mark_seconds"] == 0
                                   and p[0]["stamina"] == 100 and p[1]["stamina"] == 85 and cues_ok(p),
                                   timeout=3.0, kind="enemy")
            if resonance is None:
                issues.append("enemy_b_marked_lance: marked Cinder Lance on an ordinary enemy did not deal 60 (70->10), consume the mark or trigger Ember Echo with the stamina cap (95+10->100, 100-25+10=85)")
            elif wait_hud("enemy_b_hud", lambda hs: hs[1]["local_skill_cooldown"] > 0.5
                          and not hs[1]["local_skill_ready"] and abs(hs[1]["local_stamina"] - 85) < 0.1
                          and abs(hs[0]["local_stamina"] - 100) < 0.1, timeout=3.0) is None:
                issues.append("enemy_b_hud: marked Lance cooldown/stamina (100/85) not shown in HUD")
            second_casts[1] += 1
            action("skill2", 1)
            if wait_dead_enemy("enemy_b_flare_kill", enemy_b, lambda e, p: e["ember_mark"] is False
                               and p[0]["stamina"] == 100 and p[1]["stamina"] == 70 and cues_ok(p),
                               timeout=3.0) is None:
                issues.append("enemy_b_flare_kill: Cinder Flare did not finish the 10 hp ordinary enemy (cost 15, no Ember Echo)")
            if wait_no_enemies("enemy_b_cleared", timeout=7.0) is None:
                issues.append("enemy_b_cleared: ordinary enemy corpse did not despawn")

        # --- 3. Ordinary enemy: Mend ward/clamp vs its Jab (10 -> 7), unmarked Flare 20, unmarked Lance 40, Nova mark, lethal marked Lance with no Ember Echo ---
        wait_ready("enemy_c_wait_nova", 0, False, timeout=8.0)
        wait_ready("enemy_c_wait_lance", 1, False, timeout=8.0)
        wait_ready("enemy_c_wait_flare", 1, True, timeout=8.0)
        wait_ready("enemy_c_wait_mend", 0, True, timeout=12.0)
        reset_players("enemy_c_setup", (70, 95), 100)
        action("enemy", 1)
        spawned = wait_state("enemy_c_spawn", lambda e, p: e["hp"] == 100 and e["ember_mark"] is False
                             and p[0]["stamina"] == 70 and p[1]["stamina"] == 95, timeout=4.0, kind="enemy")
        enemy_c = enemy_name_of(spawned) if spawned is not None else None
        if enemy_c is None:
            issues.append("enemy_c_spawn: second ordinary enemy did not spawn")
        else:
            first_jab = wait_state("enemy_c_first_jab", lambda e, p: e["landed"] >= 1 and e["action"] == "Recover"
                                   and e["focus"] in (0, 1)
                                   and p[e["focus"]]["hp"] == 90 and p[1 - e["focus"]]["hp"] == 100,
                                   timeout=6.0, kind="enemy")
            if first_jab is None:
                issues.append("enemy_c_first_jab: ordinary enemy did not land an unwarded Jab (100 -> 90) on its focused player")
            else:
                first_enemy = living_enemy_of(next(iter(first_jab.values())))
                base_landed = first_enemy["landed"]
                focus = first_enemy["focus"]
                other = 1 - focus
                editor_call("pie_asc_health", {"health": 100})
                second_casts[0] += 1
                action("skill2", 0)
                if wait_state("enemy_c_mend", lambda e, p: e["hp"] == 100
                              and p[0]["stamina"] == 80 and p[1]["stamina"] == 100
                              and p[0]["ember_ward"] is True and p[1]["ember_ward"] is True
                              and p[0]["ember_ward_seconds"] > 0 and p[1]["ember_ward_seconds"] > 0
                              and cues_ok(p), timeout=3.0, kind="enemy") is None:
                    issues.append("enemy_c_mend: Ember Mend did not restore 70->80 (self), clamp slot 1 95->100, spend 20 or ward both players")
                if wait_state("enemy_c_ward_jab", lambda e, p: e["landed"] > base_landed
                              and p[focus]["hp"] == 93 and p[other]["hp"] == 100
                              and p[focus]["ember_ward"] is True and p[focus]["ember_ward_seconds"] > 0
                              and not e["dead_tag"], timeout=4.0, kind="enemy") is None:
                    issues.append(f"enemy_c_ward_jab: ordinary enemy Jab under Ember Ward did not deal 7 (slot {focus} health 100 -> 93)")
            editor_call("pie_asc_health", {"health": 100})
            editor_call("pie_asc_stamina", {"stamina": 100, "slot": 0})
            editor_call("pie_asc_stamina", {"stamina": 100, "slot": 1})
            if wait_state("enemy_c_flare_setup", lambda e, p: e["hp"] == 100 and p[0]["stamina"] == 100
                          and p[1]["stamina"] == 100 and not p[0]["dead"] and not p[1]["dead"],
                          timeout=3.0, kind="enemy") is None:
                issues.append("enemy_c_flare_setup: 100/100 stamina reset did not replicate")
            second_casts[1] += 1
            action("skill2", 1)
            if wait_state("enemy_c_flare", lambda e, p: e["hp"] == 80 and e["ember_mark"] is False
                          and p[0]["stamina"] == 100 and p[1]["stamina"] == 85 and cues_ok(p),
                          timeout=3.0, kind="enemy") is None:
                issues.append("enemy_c_flare: unmarked Cinder Flare on an ordinary enemy did not deal 20 (100->80), spend 15 or skip Ember Echo")
            skill_casts[1] += 1
            action("skill", 1)
            if wait_state("enemy_c_unmarked_lance", lambda e, p: e["hp"] == 40 and e["ember_mark"] is False
                          and p[0]["stamina"] == 100 and p[1]["stamina"] == 60 and cues_ok(p),
                          timeout=3.0, kind="enemy") is None:
                issues.append("enemy_c_unmarked_lance: unmarked Cinder Lance on an ordinary enemy did not deal 40 (80->40) or spend 25")
            wait_ready("enemy_c_lance_ready", 1, False, timeout=8.0)
            editor_call("pie_asc_health", {"health": 100})
            time.sleep(0.3)
            action("approach", 0)
            if wait_state("enemy_c_nova_range", lambda e, p: dist2d(p[0]["pos"], e["pos"]) < 330.0,
                          timeout=4.0, kind="enemy") is None:
                issues.append("enemy_c_nova_range: slot 0 approach did not reach Ember Nova range")
            skill_casts[0] += 1
            action("skill", 0)
            if wait_state("enemy_c_nova", lambda e, p: e["hp"] == 10 and e["ember_mark"] is True
                          and e["ember_mark_seconds"] > 0 and p[0]["stamina"] == 70 and p[1]["stamina"] == 60
                          and cues_ok(p), timeout=3.0, kind="enemy") is None:
                issues.append("enemy_c_nova: Ember Nova did not bring the ordinary enemy 40->10 with Ember Mark")
            editor_call("pie_asc_health", {"health": 100})
            skill_casts[1] += 1
            action("skill", 1)
            if wait_dead_enemy("enemy_c_marked_lance_lethal", enemy_c,
                               lambda e, p: e["ember_mark"] is False and e["ember_mark_seconds"] == 0
                               and p[0]["stamina"] == 70 and p[1]["stamina"] == 35 and cues_ok(p),
                               timeout=3.0) is None:
                issues.append("enemy_c_marked_lance_lethal: lethal marked Cinder Lance did not kill the 10 hp enemy or wrongly triggered Ember Echo (expected stamina 70/35 without a +10 refund)")
            if wait_no_enemies("enemy_c_cleared", timeout=7.0) is None:
                issues.append("enemy_c_cleared: second ordinary enemy corpse did not despawn")

        # --- 4. Temporary combat state blocks E/Q; manual respawn clears it; ward + cooldowns across manual respawn ---
        reset_players("temp_setup", (100, 100), 100)
        wait_ready("temp_wait_e0", 0, False, timeout=12.0)
        wait_ready("temp_wait_q0", 0, True, timeout=12.0)
        wait_ready("temp_wait_e1", 1, False, timeout=12.0)
        wait_ready("temp_wait_q1", 1, True, timeout=12.0)
        if wait_hud("temp_hud_ready", lambda hs: all(h["local_skill_ready"] and h["local_skill2_ready"]
                                                    for h in hs.values()), timeout=3.0) is None:
            issues.append("temp_hud_ready: skills were not ready before the temporary-state rejection check")
        trigger = editor_call("pie_asc_temp_state", {})
        samples["temp_state_trigger"] = trigger
        if wait_state("temp_state_applied", lambda p: p[0]["temp"] == 3 and p[1]["temp"] == 3
                      and p[0]["max_stamina"] == 120 and p[1]["max_stamina"] == 120
                      and p[0]["hp"] == 100 and p[1]["hp"] == 100
                      and p[0]["stamina"] == 100 and p[1]["stamina"] == 100, timeout=3.0) is None:
            issues.append("temp_state_applied: Downed/Stunned/Combo tags or the 120 MaxStamina buff did not replicate")
        for slot, name in ((0, "skill"), (0, "skill2"), (1, "skill"), (1, "skill2")):
            action(name, slot)
        time.sleep(0.45)
        if wait_state("temp_state_reject", lambda p: p[0]["stamina"] == 100 and p[1]["stamina"] == 100
                      and p[0]["temp"] == 3 and p[1]["temp"] == 3 and p[0]["hp"] == 100 and p[1]["hp"] == 100
                      and cues_ok(p), timeout=1.5) is None:
            issues.append("temp_state_reject: E/Q casts under Downed/Stunned/Combo were not all rejected without cost or cues")
        if wait_hud("temp_state_reject_hud", lambda hs: all(h["local_skill_cooldown"] == 0
                                                           and h["local_skill2_cooldown"] == 0 for h in hs.values()),
                    timeout=2.0) is None:
            issues.append("temp_state_reject_hud: rejected casts under temporary state started a cooldown")
        samples["temp_manual_respawn_trigger"] = editor_call("pie_respawn", {"source": "client"})
        if wait_state("temp_manual_respawn", lambda p: p[0]["temp"] == 0 and p[1]["temp"] == 0
                      and p[0]["max_stamina"] == 100 and p[1]["max_stamina"] == 100
                      and p[0]["hp"] == 100 and p[1]["hp"] == 100
                      and p[0]["stamina"] == 100 and p[1]["stamina"] == 100
                      and not p[0]["dead"] and not p[1]["dead"], timeout=4.0) is None:
            issues.append("temp_manual_respawn: manual respawn did not clear the temporary state/buff or restore health/stamina")
        if wait_hud("temp_manual_respawn_hud", lambda hs: all(h["local_skill_cooldown"] == 0
                                                             and h["local_skill2_cooldown"] == 0 for h in hs.values()),
                    timeout=2.0) is None:
            issues.append("temp_manual_respawn_hud: skills were not ready after the rejected temp-state casts were cleared")
        skill_casts[:] = [0, 0]
        second_casts[:] = [0, 0]

        reset_players("manual_ward_setup", (100, 100), 100)
        skill_casts[0] += 1
        action("skill", 0)
        second_casts[0] += 1
        action("skill2", 0)
        if wait_state("manual_ward_mend", lambda p: p[0]["stamina"] == 80 and p[1]["stamina"] == 100
                      and p[0]["ember_ward"] is True and p[1]["ember_ward"] is True and cues_ok(p),
                      timeout=3.0) is None:
            issues.append("manual_ward_mend: slot 0 Nova+Mend did not leave 80/100 stamina, ward both players and cue")
        skill_casts[1] += 1
        action("skill", 1)
        second_casts[1] += 1
        action("skill2", 1)
        if wait_state("manual_ward_cast", lambda p: p[0]["stamina"] == 80 and p[1]["stamina"] == 60
                      and p[0]["hp"] == 100 and p[1]["hp"] == 100
                      and p[0]["ember_ward"] is True and p[1]["ember_ward"] is True and cues_ok(p),
                      timeout=3.0) is None:
            issues.append("manual_ward_cast: slot 1 Lance+Flare did not leave 80/60 stamina, keep ward or cue")
        samples["ward_manual_respawn_trigger"] = editor_call("pie_respawn", {"source": "client"})
        if wait_state("ward_manual_respawn", lambda p: p[0]["hp"] == 100 and p[1]["hp"] == 100
                      and p[0]["stamina"] == 100 and p[1]["stamina"] == 100
                      and p[0]["max_stamina"] == 100 and p[1]["max_stamina"] == 100
                      and p[0]["ember_ward"] is False and p[1]["ember_ward"] is False
                      and not p[0]["dead"] and not p[1]["dead"] and p[0]["temp"] == 0 and p[1]["temp"] == 0,
                      timeout=4.0) is None:
            issues.append("ward_manual_respawn: manual respawn did not clear Ember Ward and restore health/stamina")
        skill_casts[:] = [0, 0]
        second_casts[:] = [0, 0]
        effects = snapshot_effects("ward_manual_respawn_effects", {0: 2, 1: 2})
        if effects != {0: 2, 1: 2}:
            issues.append(f"ward_manual_respawn_effects: expected only the persistent cooldown effects (2 per player; Ember Ward GE removed), got {effects}")
        if wait_hud("ward_manual_respawn_hud", lambda hs: all(
                h["local_skill_cooldown"] > 0.0 and h["local_skill2_cooldown"] > 0.0
                and not h["local_skill_ready"] and not h["local_skill2_ready"]
                and h["local_ember_ward"] is False and h["teammate_ember_ward"] is False
                for h in hs.values()), timeout=2.0) is None:
            issues.append("ward_manual_respawn_hud: cooldowns were not preserved or Ember Ward was still shown after respawn")
        action("skill", 1)
        action("skill2", 0)
        time.sleep(0.4)
        if wait_state("ward_manual_respawn_reject", lambda p: p[0]["stamina"] == 100 and p[1]["stamina"] == 100
                      and p[0]["ember_ward"] is False and p[1]["ember_ward"] is False and cues_ok(p),
                      timeout=1.5) is None:
            issues.append("ward_manual_respawn_reject: casts after respawn during the preserved cooldowns were not rejected")
        wait_ready("manual_wait_q0", 0, True, timeout=10.0)

        # --- 5. Death blocks E/Q; auto respawn clears ward and keeps the remaining Ember Mend cooldown ---
        if wait_state("auto_ward_gone", lambda p: p[0]["ember_ward"] is False and p[1]["ember_ward"] is False,
                      timeout=6.0) is None:
            issues.append("auto_ward_gone: Ember Ward from the manual-respawn cast did not expire")
        reset_players("auto_setup", (100, 100), 100)
        second_casts[0] += 1
        action("skill2", 0)
        if wait_state("auto_mend", lambda p: p[0]["stamina"] == 100 and p[1]["stamina"] == 100
                      and p[0]["ember_ward"] is True and p[1]["ember_ward"] is True and cues_ok(p),
                      timeout=3.0) is None:
            issues.append("auto_mend: Ember Mend did not ward both players (and clamp 100/100) before death")
        samples["auto_death"] = editor_call("pie_asc_damage", {"amount": 200})
        if wait_state("auto_dead", lambda p: p[0]["dead"] is True and p[1]["dead"] is True
                      and p[0]["hp"] == 0 and p[1]["hp"] == 0, timeout=3.0) is None:
            issues.append("auto_dead: both players did not die from the 200 probe")
        for slot, name in ((0, "skill"), (0, "skill2"), (1, "skill"), (1, "skill2")):
            action(name, slot)
        time.sleep(0.45)
        if wait_state("auto_dead_reject", lambda p: p[0]["dead"] is True and p[1]["dead"] is True
                      and p[0]["stamina"] == 100 and p[1]["stamina"] == 100
                      and p[0]["hp"] == 0 and p[1]["hp"] == 0 and cues_ok(p), timeout=1.5) is None:
            issues.append("auto_dead_reject: E/Q casts while dead were not rejected without cost or cues")
        death_time = time.monotonic()
        respawned = wait_state("auto_respawned", lambda p: p[0]["dead"] is False and p[1]["dead"] is False
                               and p[0]["hp"] == 100 and p[1]["hp"] == 100
                               and p[0]["stamina"] == 100 and p[1]["stamina"] == 100
                               and p[0]["ember_ward"] is False and p[1]["ember_ward"] is False
                               and p[0]["temp"] == 0 and p[1]["temp"] == 0, timeout=8.0)
        samples["auto_respawn_seconds"] = time.monotonic() - death_time
        if respawned is None:
            issues.append("auto_respawned: automatic respawn did not restore full health/stamina without Ember Ward")
        skill_casts[:] = [0, 0]
        second_casts[:] = [0, 0]
        effects = snapshot_effects("auto_respawn_effects", {0: 1, 1: 0}, timeout=1.5)
        if effects != {0: 1, 1: 0}:
            issues.append(f"auto_respawn_effects: expected only slot 0's persistent Ember Mend cooldown (1) and no effect on slot 1, got {effects}")
        if wait_hud("auto_respawn_hud", lambda hs: hs[0]["local_skill2_cooldown"] > 0.0
                    and not hs[0]["local_skill2_ready"] and hs[0]["local_skill_cooldown"] == 0
                    and hs[0]["local_ember_ward"] is False and hs[0]["teammate_ember_ward"] is False
                    and hs[1]["local_ember_ward"] is False and hs[1]["teammate_ember_ward"] is False
                    and hs[1]["local_skill_cooldown"] == 0 and hs[1]["local_skill2_cooldown"] == 0,
                    timeout=2.0) is None:
            issues.append("auto_respawn_hud: Ember Mend cooldown was not preserved across auto respawn or Ember Ward was still shown")
        reset_players("auto_respawn_ready_setup", (100, 100), 100)
        action("skill2", 0)
        time.sleep(0.45)
        if wait_state("auto_respawn_reject", lambda p: p[0]["stamina"] == 100 and p[1]["stamina"] == 100
                      and p[0]["ember_ward"] is False and p[1]["ember_ward"] is False and cues_ok(p),
                      timeout=1.5) is None:
            issues.append("auto_respawn_reject: Ember Mend cast during the preserved cooldown after auto respawn was not rejected")
        wait_ready("auto_wait_mend", 0, True, timeout=8.0)

        # --- 6. Boss Broken x resonance stacking with Ember Ward active (outgoing damage unchanged) ---
        wait_ready("boss_wait_e0", 0, False, timeout=8.0)
        wait_ready("boss_wait_q0", 0, True, timeout=8.0)
        wait_ready("boss_wait_e1", 1, False, timeout=8.0)
        wait_ready("boss_wait_q1", 1, True, timeout=8.0)
        if wait_hud("boss_hud_ready", lambda hs: all(h["local_skill_ready"] and h["local_skill2_ready"]
                                                    for h in hs.values()), timeout=3.0) is None:
            issues.append("boss_hud_ready: skills were not ready before the Boss Broken stacking check")
        reset_players("boss_setup", (100, 100), 100)
        action("boss", 0)
        opening = None
        deadline = time.monotonic() + 3.0
        while time.monotonic() < deadline:
            data = action("read", 0)
            samples["boss_opening"] = data
            if isinstance(data, dict) and len(data) == 3:
                for group in data.values():
                    b, p = boss_of(group), players_of(group)
                    if (b is None or set(p) != {0, 1} or b["hp"] != 240 or b["action"] not in ("Quake", "Cleave")
                            or b["seconds"] <= 1.2 or p[0]["hp"] != 100 or p[1]["hp"] != 100):
                        break
                else:
                    opening = data
                    break
            time.sleep(0.05)
        if opening is None:
            issues.append("boss_opening: Boss warning did not start for the Broken stacking check")
        else:
            # Two distinct basic attacks during one warning complete the co-op break and keep Nova/Lance ready.
            action("attack", 0)
            action("attack", 1)
            if wait_state("boss_broken_basic", lambda b, p: b["action"] == "Broken" and b["broken"] is True
                          and b["hp"] == 200 and b["broken_seconds"] > 0 and b["break_count"] == 1
                          and p[0]["hp"] > 0 and p[1]["hp"] > 0, timeout=2.5, kind="boss") is None:
                issues.append("boss_broken_basic: two players' basic attacks did not complete the co-op break (Boss 240->200)")
            # Ember Mend first (ward both, stamina clamps at 100/100), then Nova during Broken: 30 x 1.5 = 45 -> 155.
            second_casts[0] += 1
            skill_casts[0] += 1
            action("skill2", 0)
            action("skill", 0)
            if wait_state("boss_nova_broken", lambda b, p: b["action"] == "Broken" and b["broken"] is True
                          and b["hp"] == 155 and b["ember_mark"] is True and b["ember_mark_seconds"] > 0
                          and p[0]["stamina"] == 70 and p[1]["stamina"] == 100
                          and p[0]["hp"] == 100 and p[1]["hp"] == 100
                          and p[0]["ember_ward"] is True and p[1]["ember_ward"] is True
                          and cues_ok(p), timeout=2.0, kind="boss") is None:
                issues.append("boss_nova_broken: Ember Nova during Broken with Ember Ward did not deal 45 (Boss 200->155), mark the Boss or clamp Mend stamina at 100/100")
            # Marked Lance during Broken: 40 x 1.5 Broken x 1.5 Mark = 90 -> 65, crossing half health into Shift; Echo 80/85.
            skill_casts[1] += 1
            action("skill", 1)
            if wait_state("boss_lance_broken", lambda b, p: b["hp"] == 65 and b["action"] == "Shift"
                          and b["broken"] is False and b["ember_mark"] is False and b["ember_mark_seconds"] == 0
                          and p[0]["stamina"] == 80 and p[1]["stamina"] == 85
                          and p[0]["hp"] == 100 and p[1]["hp"] == 100
                          and p[0]["ember_ward"] is True and p[1]["ember_ward"] is True
                          and cues_ok(p), timeout=2.0, kind="boss") is None:
                issues.append("boss_lance_broken: marked Cinder Lance during Broken with Ember Ward did not deal 90 (Boss 155->65), trigger Ember Echo (80/85) or transition to Shift")
    except Exception as exc:
        issues.append(f"{type(exc).__name__}: {exc}")
    finally:
        if editor_call("status", "")["playing"]:
            editor_call("stop", "")
        deadline = time.monotonic() + 15
        restored_status = editor_call("status", "")
        while time.monotonic() < deadline:
            restored_status = editor_call("status", "")
            if not restored_status["playing"] and restored_status["map"] == initial["map"]:
                break
            time.sleep(0.2)
        else:
            issues.append("Editor not restored")
        if any(editor_call("dirty_packages", {}).values()):
            issues.append("Dirty packages after PIE")
    return {"passed": not issues, "issues": issues, "samples": samples, "restored_map": restored_status["map"]}


def test_skill(editor_call, suite="main"):
    """D12-01..D12-08: main checks the seat skills, Ember Mark resonance/echo and Ember Ward; edges covers the default login gate run, real E/Q key injection, ordinary enemy trades, temp/death cast rejections, respawn ward/cooldown rules, stamina caps and Boss Broken x resonance stacking."""
    if suite not in ("main", "edges", "all"):
        raise ValueError("Invalid suite")
    initial = editor_call("status", "")
    if (initial["playing"] or not (initial["map"] or "").endswith("/L_ProvingGround.L_ProvingGround")
            or any(editor_call("dirty_packages", {}).values())):
        raise RuntimeError("Requires clean L_ProvingGround and inactive PIE")
    if suite == "main":
        return _run_skill_main(editor_call, initial)
    if suite == "edges":
        return _run_skill_edges(editor_call, initial)
    main = _run_skill_main(editor_call, initial)
    if editor_call("status", "")["playing"]:
        return {"passed": False, "suite": "all",
                "issues": ["main: editor still playing after the main suite"] + ["main: " + item for item in main["issues"]],
                "samples": {"main": main["samples"]}, "restored_map": main["restored_map"]}
    edges = _run_skill_edges(editor_call, initial)
    issues = ["main: " + item for item in main["issues"]] + ["edges: " + item for item in edges["issues"]]
    return {"passed": not issues, "suite": "all", "issues": issues,
            "samples": {"main": main["samples"], "edges": edges["samples"]},
            "restored_map": edges["restored_map"]}


def test_feedback(editor_call):
    """D11-01/D11-03/D11-04: authoritative hit feedback on both clients: probe basic (PlayerBasic 20), Ember Nova skill (PlayerSkill 30), pie_asc_damage (Debug 8), ordinary enemy Jab (EnemyMelee 10) and enraged Heavy (EnemyMelee 18) plus Boss Quake (BossAttack 16) each add one floating number per damage event, expire after about 1.1 s without residue and never duplicate. Also checks client-only sound cue counters (attack/skill/hit/enemy actions/Boss warning+impact, server stays 0), local camera shake on damage with decay to 0, enemy Stagger/Heavy animation cues, and the Boss warning snapshot (radius/cone/local danger) plus HUD warning clearing after impact."""
    initial = editor_call("status", "")
    if (initial["playing"] or not (initial["map"] or "").endswith("/L_ProvingGround.L_ProvingGround")
            or any(editor_call("dirty_packages", {}).values())):
        raise RuntimeError("Requires clean L_ProvingGround and inactive PIE")
    samples, issues = {}, []

    def action(name="read", slot=0):
        return editor_call("pie_action", {"action": name, "slot": slot})

    def wait_read(label, predicate, timeout=3.0):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            data = action("read", 0)
            samples[label] = data
            if isinstance(data, dict) and len(data) == 3:
                groups = list(data.values())
                if all(len([p for p in g if "slot" in p]) == 2 for g in groups) and predicate(data):
                    return data
            time.sleep(0.05)
        return None

    def wait_hud(label, predicate, timeout=3.0):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            data = editor_call("pie_hud", {})
            samples[label] = data
            flat = [row for group in data.values() for row in group]
            if len(flat) == 2 and {row["local_slot"] for row in flat} == {0, 1}:
                by_slot = {row["local_slot"]: row for row in flat}
                if predicate(by_slot):
                    return by_slot
            time.sleep(0.05)
        return None

    def target_hp_ok(data, expected):
        return all([p["hp"] for p in group if "target" in p] == [expected] for group in data.values())

    def players_hp_ok(data, expected):
        for group in data.values():
            ps = {p["slot"]: p for p in group if "slot" in p}
            if set(ps) != {0, 1}:
                return False
            if any(abs(ps[slot]["hp"] - expected[slot]) > 0.01 for slot in expected):
                return False
        return True

    def players_by_world(data):
        return {w: {p["slot"]: p for p in g if "slot" in p} for w, g in data.items()}

    def enemy_rows(group):
        return [p for p in group if "enemy" in p and p.get("radius") is None]

    def dist2d(a, b):
        return math.hypot(a[0] - b[0], a[1] - b[1])

    def wait_shake(label, predicate, timeout=1.8):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            data = action("read", 0)
            samples[label] = data
            if isinstance(data, dict) and len(data) == 3:
                pws = players_by_world(data)
                if all(set(ps) == {0, 1} for ps in pws.values()) and predicate(data, pws):
                    return data
            time.sleep(0.04)
        return None

    def stop_pie():
        if editor_call("status", "")["playing"]:
            editor_call("stop", "")
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            current = editor_call("status", "")
            if not current["playing"] and current["map"] == initial["map"]:
                return True
            time.sleep(0.2)
        return False

    def floater_ok(hs, total, amount, kind):
        return all(h["hit_feedback_total"] == total and h["hit_feedback_count"] >= 1
                   and abs(h["hit_feedback_last_amount"] - amount) < 0.05
                   and h["hit_feedback_last_kind"] == kind and h["hit_feedback_last_age"] >= 0.0
                   and h["hit_feedback_last_age"] < 1.1 for h in hs.values())

    def expired_ok(hs, total):
        return all(h["hit_feedback_count"] == 0 and h["hit_feedback_total"] == total
                   and h["hit_feedback_last_age"] > 1.0 for h in hs.values())

    try:
        # --- Session 1: probe target basic/skill, debug probe, ordinary enemy melee ---
        _skill_pie_start(editor_call, samples)
        if wait_read("feedback_baseline", lambda d: players_hp_ok(d, {0: 100, 1: 100}), 4.0) is None:
            issues.append("feedback_baseline: seated players are not at 100 health")
        if wait_hud("feedback_hud_baseline", lambda hs: all(
                h["hit_feedback_count"] == 0 and h["hit_feedback_total"] == 0
                and h["hit_feedback_last_amount"] == 0 and h["hit_feedback_last_kind"] == 0
                and h["hit_feedback_last_age"] < 0 for h in hs.values()), 4.0) is None:
            issues.append("feedback_hud_baseline: HUD did not start with zero hit feedback")

        action("target", 0)
        if wait_read("feedback_target", lambda d: target_hp_ok(d, 100), 3.0) is None:
            issues.append("feedback_target: probe target fixture did not replicate at 100 health")

        action("attack", 0)
        if wait_read("feedback_basic_hit", lambda d: target_hp_ok(d, 80), 5.0) is None:
            issues.append("feedback_basic_hit: basic attack did not take the probe target 100 -> 80")
        else:
            for w, ps in players_by_world(samples["feedback_basic_hit"]).items():
                att = ps[0]
                if att["server"]:
                    if att.get("sfx", 0) != 0 or att.get("shakes", 0) != 0:
                        issues.append(f"feedback_basic_sfx {w}: authority world played a client sound cue or camera shake")
                elif att.get("sfx") != 1 or att.get("sfx_kind") != 0 or ps[1].get("sfx", 0) != 0:
                    issues.append(f"feedback_basic_sfx {w}: expected one PlayerSwing (kind 0) cue on the attacker's clients only, got {att.get('sfx')}/{att.get('sfx_kind')} (teammate {ps[1].get('sfx', 0)})")
        if wait_hud("feedback_basic", lambda hs: floater_ok(hs, 1, 20.0, 0), 4.0) is None:
            issues.append("feedback_basic: both clients did not receive exactly one PlayerBasic 20 floater")
        if wait_hud("feedback_basic_expired", lambda hs: expired_ok(hs, 1), 6.0) is None:
            issues.append("feedback_basic_expired: PlayerBasic floater did not expire after about 1.1 s")
        time.sleep(0.2)
        stable = [row for group in editor_call("pie_hud", {}).values() for row in group]
        if len(stable) != 2 or any(row["hit_feedback_count"] != 0 or row["hit_feedback_total"] != 1 for row in stable):
            issues.append("feedback_basic_stable: expired PlayerBasic floater reappeared or duplicated")

        action("skill", 0)
        if wait_read("feedback_skill_hit", lambda d: target_hp_ok(d, 50) and all(
                any(p["slot"] == 0 and abs(p["stamina"] - 70) < 0.01 for p in g if "slot" in p)
                for g in d.values()), 5.0) is None:
            issues.append("feedback_skill_hit: Ember Nova did not take the probe target 80 -> 50 (or slot 0 stamina 70)")
        else:
            for w, ps in players_by_world(samples["feedback_skill_hit"]).items():
                att = ps[0]
                if att["server"]:
                    if att.get("sfx", 0) != 0:
                        issues.append(f"feedback_skill_sfx {w}: authority world played the Ember Nova cue")
                elif att.get("sfx") != 2 or att.get("sfx_kind") != 2:
                    issues.append(f"feedback_skill_sfx {w}: expected Ember Nova (kind 2) after the swing cue (2 total), got {att.get('sfx')}/{att.get('sfx_kind')}")
        if wait_hud("feedback_skill", lambda hs: floater_ok(hs, 2, 30.0, 1), 4.0) is None:
            issues.append("feedback_skill: both clients did not receive exactly one PlayerSkill 30 floater")
        if wait_hud("feedback_skill_expired", lambda hs: expired_ok(hs, 2), 6.0) is None:
            issues.append("feedback_skill_expired: PlayerSkill floater did not expire after about 1.1 s")

        probe = editor_call("pie_asc_damage", {"amount": 8})
        samples["feedback_debug_probe"] = probe
        if len(probe) != 2 or any(not d.get("applied") for d in probe):
            issues.append("feedback_debug_probe: pie_asc_damage did not apply to both players")

        # Floater lifetime (about 1.1 s) is shorter than a replicated health poll, so watch the HUD first;
        # health, hit clip, sound cue and shake counters are sticky probe values checked afterwards.
        if wait_hud("feedback_debug", lambda hs: floater_ok(hs, 4, 8.0, 4), 4.0) is None:
            issues.append("feedback_debug: both clients did not receive two Debug 8 floaters (total 4)")

        def debug_state_ready(d):
            for group in d.values():
                ps = {p["slot"]: p for p in group if "slot" in p}
                if set(ps) != {0, 1} or any(abs(ps[s]["hp"] - 92) > 0.01 for s in (0, 1)):
                    return False
                for row in ps.values():
                    if not row["server"] and row.get("local") and row.get("shakes", 0) < 1:
                        return False
            return True

        if wait_read("feedback_debug_hit", debug_state_ready, 5.0) is None:
            issues.append("feedback_debug_hit: debug damage did not take both players 100 -> 92 with a local camera shake on each client")
        else:
            for w, ps in players_by_world(samples["feedback_debug_hit"]).items():
                for slot in (0, 1):
                    row = ps[slot]
                    if row["server"]:
                        if (row.get("sfx", 0) != 0 or row.get("shakes", 0) != 0
                                or row.get("shake_peak", 0) != 0 or row.get("hits", 0) != 0):
                            issues.append(f"feedback_debug_react {w} slot {slot}: authority world played a client cue, hit reaction or camera shake")
                        continue
                    expected_sfx = 3 if slot == 0 else 1
                    if row.get("hits") != 1 or row.get("sfx") != expected_sfx or row.get("sfx_kind") != 1:
                        issues.append(f"feedback_debug_react {w} slot {slot}: expected 1 hit clip and {expected_sfx} sfx ending in PlayerHit (kind 1), got hits={row.get('hits')} sfx={row.get('sfx')}/{row.get('sfx_kind')}")
                if all(row["server"] for row in ps.values()):
                    continue
                local = [p for p in ps.values() if p.get("local")]
                if len(local) != 1:
                    issues.append(f"feedback_shake {w}: expected one locally controlled pawn")
                elif local[0].get("shakes") != 1 or local[0].get("shake_peak", 0) <= 0.03:
                    issues.append(f"feedback_shake {w}: local pawn expected one camera shake with peak > 0.03, got count={local[0].get('shakes')} peak={local[0].get('shake_peak')}")
                elif any(p.get("shakes", 0) != 0 or p.get("shake_peak", 0) != 0 for p in ps.values() if p is not local[0]):
                    issues.append(f"feedback_shake {w}: non-local pawn triggered a camera shake")

        def shake_zero(data, pws):
            for ps in pws.values():
                if all(row["server"] for row in ps.values()):
                    if any(row.get("shake", 0) > 0.001 for row in ps.values()):
                        return False
                    continue
                local = [p for p in ps.values() if p.get("local")]
                if len(local) != 1 or local[0].get("shake", 1) > 0.001:
                    return False
            return True

        if wait_shake("feedback_shake_decay", shake_zero, 5.0) is None:
            issues.append("feedback_shake_decay: local camera shake did not decay back to 0")
        if wait_hud("feedback_debug_expired", lambda hs: expired_ok(hs, 4), 6.0) is None:
            issues.append("feedback_debug_expired: Debug floaters did not expire after about 1.1 s")

        editor_call("pie_asc_health", {"health": 100})
        if wait_read("feedback_enemy_setup", lambda d: players_hp_ok(d, {0: 100, 1: 100}), 5.0) is None:
            issues.append("feedback_enemy_setup: players did not return to 100 health")

        action("enemy", 1)

        def enemy_hit_ok(data):
            for group in data.values():
                ps = {p["slot"]: p for p in group if "slot" in p}
                es = enemy_rows(group)
                if set(ps) != {0, 1} or len(es) != 1 or es[0]["landed"] < 1:
                    return False
                if sorted(round(ps[slot]["hp"], 1) for slot in (0, 1)) != [90, 100]:
                    return False
            return True

        if wait_hud("feedback_enemy", lambda hs: floater_ok(hs, 5, 10.0, 2), 25.0) is None:
            issues.append("feedback_enemy: both clients did not receive exactly one EnemyMelee 10 floater")
        if wait_read("feedback_enemy_hit", enemy_hit_ok, 6.0) is None:
            issues.append("feedback_enemy_hit: ordinary enemy did not land a Jab (10) on a player")
        else:
            enemy_sfx_after_jab = None
            for w, group in samples["feedback_enemy_hit"].items():
                ps = {p["slot"]: p for p in group if "slot" in p}
                es = enemy_rows(group)
                if len(es) != 1:
                    continue
                e = es[0]
                if e["server"]:
                    if e.get("sfx", 0) != 0 or e.get("sfx_kind", -1) != -1:
                        issues.append(f"feedback_enemy_sfx {w}: authority enemy played sound cues")
                else:
                    if e.get("sfx", 0) < 1 or e.get("sfx_kind") != 8:
                        issues.append(f"feedback_enemy_sfx {w}: enemy Jab did not play EnemySwing (kind 8), got {e.get('sfx')}/{e.get('sfx_kind')}")
                    enemy_sfx_after_jab = e.get("sfx", 0)
                victim = e.get("focus")
                if victim in ps and not ps[victim]["server"]:
                    v = ps[victim]
                    if v.get("hits", 0) < 1 or v.get("sfx", 0) < 1 or v.get("sfx_kind") != 1:
                        issues.append(f"feedback_enemy_react {w}: Jab victim did not play the hit clip and PlayerHit cue")

            # --- D11-04: enraged ordinary enemy Heavy (18) floater, Stagger/Heavy clips and sound cues ---
            editor_call("pie_asc_health", {"health": 100})
            if wait_read("feedback_heavy_setup", lambda d: players_hp_ok(d, {0: 100, 1: 100}), 5.0) is None:
                issues.append("feedback_heavy_setup: players did not return to 100 health before the Heavy check")
            action("approach", 0)
            action("approach", 1)

            def both_in_nova_range(data):
                for group in data.values():
                    ps = {p["slot"]: p for p in group if "slot" in p}
                    es = enemy_rows(group)
                    if set(ps) != {0, 1} or len(es) != 1:
                        return False
                    if any(dist2d(ps[s]["pos"], es[0]["pos"]) > 335.0 for s in (0, 1)):
                        return False
                return True

            if wait_read("feedback_heavy_range", both_in_nova_range, 8.0) is None:
                issues.append("feedback_heavy_range: both players did not approach within Ember Nova range of the enemy")
            else:
                action("skill", 0)
                if wait_read("feedback_heavy_nova", lambda d: all(
                        len(enemy_rows(g)) == 1 and enemy_rows(g)[0]["hp"] == 70 and enemy_rows(g)[0]["ember_mark"] is True
                        for g in d.values()), 5.0) is None:
                    issues.append("feedback_heavy_nova: Ember Nova did not take the enemy to 70 with Ember Mark")
                action("skill", 1)
                if wait_read("feedback_heavy_enraged", lambda d: all(
                        len(enemy_rows(g)) == 1 and enemy_rows(g)[0]["hp"] == 10 and enemy_rows(g)[0]["ember_mark"] is False
                        and enemy_rows(g)[0]["phase"] == 2 and not enemy_rows(g)[0]["dead_tag"]
                        for g in d.values()), 5.0) is None:
                    issues.append("feedback_heavy_enraged: marked Cinder Lance did not bring the enemy 70->10, consume the mark or enrage it")
                else:
                    if wait_hud("feedback_heavy", lambda hs: all(
                            h["hit_feedback_total"] >= 6 and h["hit_feedback_count"] >= 1
                            and abs(h["hit_feedback_last_amount"] - 18.0) < 0.05
                            and h["hit_feedback_last_kind"] == 2 and 0.0 <= h["hit_feedback_last_age"] < 1.1
                            for h in hs.values()), 20.0) is None:
                        issues.append("feedback_heavy: both clients did not receive the EnemyMelee 18 Heavy floater")
                    heavy = wait_read("feedback_heavy_hit", lambda d: all(
                        len(enemy_rows(g)) == 1 and enemy_rows(g)[0]["landed"] >= 2 and enemy_rows(g)[0]["phase"] == 2
                        and enemy_rows(g)[0]["focus"] in (0, 1)
                        and 63.99 <= round([p for p in g if "slot" in p and p["slot"] == enemy_rows(g)[0]["focus"]][0]["hp"], 1) <= 82.01
                        for g in d.values()), 6.0)
                    if heavy is None:
                        issues.append("feedback_heavy_hit: enraged enemy Heavy did not land 18 on its focused player")
                    else:
                        for w, group in heavy.items():
                            ps = {p["slot"]: p for p in group if "slot" in p}
                            es = enemy_rows(group)
                            if len(es) != 1:
                                continue
                            e = es[0]
                            if e["server"]:
                                if e.get("sfx", 0) != 0:
                                    issues.append(f"feedback_heavy_sfx {w}: authority enemy played sound cues")
                            else:
                                if enemy_sfx_after_jab is not None and e.get("sfx", 0) < enemy_sfx_after_jab + 2:
                                    issues.append(f"feedback_heavy_sfx {w}: expected Stagger and Heavy sound cues after the Jab ({enemy_sfx_after_jab} -> {e.get('sfx')})")
                                if e.get("sfx_kind") != 9 or e.get("cues", 0) < 2:
                                    issues.append(f"feedback_heavy_sfx {w}: expected last cue EnemyHeavy (kind 9) with Stagger/Heavy clips, got {e.get('sfx_kind')}/{e.get('cues')}")
                            focus = e.get("focus")
                            if focus in ps and not ps[focus]["server"]:
                                if ps[focus].get("hits", 0) < 1 or ps[focus].get("sfx", 0) < 1 or ps[focus].get("sfx_kind") != 1:
                                    issues.append(f"feedback_heavy_react {w}: Heavy victim did not play the hit clip and PlayerHit cue")
        if not stop_pie():
            issues.append("feedback_session1: editor did not stop PIE and restore the map")
        else:
            # --- Session 2: Boss Quake hits both staged players for 16 each ---
            _skill_pie_start(editor_call, samples)
            if wait_hud("feedback_boss_hud_baseline", lambda hs: all(
                    h["hit_feedback_count"] == 0 and h["hit_feedback_total"] == 0 for h in hs.values()), 4.0) is None:
                issues.append("feedback_boss_hud_baseline: HUD did not reset hit feedback for the second PIE session")
            action("boss", 0)
            warn_shots = None
            if wait_hud("feedback_boss_warning", lambda hs: all(
                    h["boss_visible"] and h["local_in_boss_warning"] is True
                    and abs(h["boss_warning_radius"] - 300.0) < 0.01
                    and h["boss_warning_cone"] is False and h["boss_warning_seconds"] > 0
                    for h in hs.values()), 10.0) is None:
                issues.append("feedback_boss_warning: both clients did not show the Quake warning state (radius 300, cone false, local danger)")
            else:
                # D11-05: request viewport captures while the warning banner is on screen (capture is async, file lands later).
                warn_shots = _request_viewport_shots(editor_call, "feedback_boss_warning", issues)
                samples["feedback_boss_warning_shots"] = warn_shots
                warn_rows = action("read", 0)
                samples["feedback_boss_warning_rows"] = warn_rows
                for w, group in warn_rows.items():
                    bs = [p for p in group if "enemy" in p and p.get("radius") is not None]
                    if len(bs) != 1 or (not bs[0]["server"] and bs[0]["segments"] != 60):
                        issues.append(f"feedback_boss_warning_rows {w}: expected a 60-segment Quake warning ring on clients")

            def boss_hit_ok(data):
                for group in data.values():
                    ps = {p["slot"]: p for p in group if "slot" in p}
                    bs = [p for p in group if "enemy" in p and p.get("radius") is not None]
                    if set(ps) != {0, 1} or len(bs) != 1 or bs[0]["landed"] < 2:
                        return False
                    if any(abs(ps[slot]["hp"] - 84.0) > 0.01 for slot in (0, 1)):
                        return False
                return True

            if wait_hud("feedback_boss", lambda hs: floater_ok(hs, 2, 16.0, 3), 25.0) is None:
                issues.append("feedback_boss: both clients did not receive two BossAttack 16 floaters (total 2)")
            if wait_read("feedback_boss_hit", boss_hit_ok, 6.0) is None:
                issues.append("feedback_boss_hit: Boss Quake did not hit both staged players for 16 (100 -> 84)")
            else:
                for w, group in samples["feedback_boss_hit"].items():
                    ps = {p["slot"]: p for p in group if "slot" in p}
                    bs = [p for p in group if "enemy" in p and p.get("radius") is not None]
                    if len(bs) != 1:
                        continue
                    b = bs[0]
                    if b["server"]:
                        if b.get("sfx", 0) != 0:
                            issues.append(f"feedback_boss_sfx {w}: authority Boss played sound cues")
                    elif b.get("sfx", 0) < 2 or b.get("sfx_kind") not in (12, 13) or b.get("segments", 0) != 0:
                        issues.append(f"feedback_boss_sfx {w}: expected Boss warning+impact cues and a cleared warning ring, got sfx={b.get('sfx')}/{b.get('sfx_kind')} segments={b.get('segments')}")
                    for slot in (0, 1):
                        if slot not in ps:
                            continue
                        row = ps[slot]
                        if row["server"]:
                            if row.get("sfx", 0) != 0 or row.get("shakes", 0) != 0:
                                issues.append(f"feedback_boss_react {w}: authority player played a client cue or shake")
                            continue
                        if row.get("hits", 0) < 1 or row.get("sfx", 0) < 1 or row.get("sfx_kind") != 1:
                            issues.append(f"feedback_boss_react {w} slot {slot}: Quake victim did not play the hit clip and PlayerHit cue")
                        if row.get("local") and row.get("shakes", 0) < 1:
                            issues.append(f"feedback_boss_react {w} slot {slot}: local player did not shake on Quake damage")
            if wait_hud("feedback_boss_expired", lambda hs: expired_ok(hs, 2), 6.0) is None:
                issues.append("feedback_boss_expired: BossAttack floaters did not expire after about 1.1 s")
            if wait_hud("feedback_boss_cleared", lambda hs: all(
                    h["local_in_boss_warning"] is False and h["boss_warning_seconds"] == 0
                    and h["boss_warning_radius"] == 0 for h in hs.values()), 4.0) is None:
                issues.append("feedback_boss_cleared: HUD warning state did not clear after the Quake resolved")
                clear_shots = None
            else:
                clear_shots = _request_viewport_shots(editor_call, "feedback_boss_cleared", issues)
                samples["feedback_boss_cleared_shots"] = clear_shots
            if warn_shots is not None or clear_shots is not None:
                warn_ratios = _capture_banner_ratios(warn_shots, "feedback_boss_banner", issues) if warn_shots is not None else None
                clear_ratios = _capture_banner_ratios(clear_shots, "feedback_boss_banner_cleared", issues) if clear_shots is not None else None
                samples["feedback_boss_banner_ratios"] = {"warning": warn_ratios, "cleared": clear_ratios}
                if warn_ratios is not None and any(ratio < 0.25 for ratio in warn_ratios.values()):
                    issues.append(f"feedback_boss_banner_pixels: Quake warning banner red pixels missing on a client capture ({warn_ratios})")
                if clear_ratios is not None and any(ratio > 0.05 for ratio in clear_ratios.values()):
                    issues.append(f"feedback_boss_banner_pixels: warning banner pixels persisted after the Quake resolved ({clear_ratios})")
    except Exception as exc:
        issues.append(f"{type(exc).__name__}: {exc}")
    finally:
        if editor_call("status", "")["playing"]:
            editor_call("stop", "")
        deadline = time.monotonic() + 15
        restored_status = editor_call("status", "")
        while time.monotonic() < deadline:
            restored_status = editor_call("status", "")
            if not restored_status["playing"] and restored_status["map"] == initial["map"]:
                break
            time.sleep(0.2)
        else:
            issues.append("Editor not restored")
        if any(editor_call("dirty_packages", {}).values()):
            issues.append("Dirty packages after PIE")
    return {"passed": not issues, "issues": issues, "samples": samples, "restored_map": restored_status["map"]}


def test_ultimate(editor_call):
    """D12-09/D12-11/D11-02: seat R ultimates backed by Ember Energy (0..100, replicated, cleared on respawn): basic attack +10, skill hit +15, Ember Echo +10, cap at 100, insufficient energy/dead/cooldown rejections; HUD energy bars, EN x/100 and [R] names/cost/cooldown/ready fields; key_r invokes Ember Requiem (100 energy, 12 s cooldown, 40 damage + 6 s Ember Mark on enemies within 500 cm, +40 stamina and 4 s Ember Ward to seated players within 700 cm, Kind 4 FX with 112 instances and PlayerUltimate Kind 5 floaters) and the ultimate action invokes Cinder Cataclysm (100 energy, 10 s cooldown, 60 marked x1.5=90 damage in a 700 cm +-80 cone, consumes the mark and triggers Ember Echo +10 stamina/+10 energy, Kind 5 FX with 46 instances and Kind 5 90 floaters). D12-11 adds the 4 s Ember Ward expiry before the 6 s Ember Mark, the natural 6 s mark expiry with HUD clearing, and a fresh session where a marked Cinder Cataclysm under Boss Broken deals 60 x 1.5 x 1.5 = 135 with Ember Echo and clears Broken into Shift."""
    initial = editor_call("status", "")
    if (initial["playing"] or not (initial["map"] or "").endswith("/L_ProvingGround.L_ProvingGround")
            or any(editor_call("dirty_packages", {}).values())):
        raise RuntimeError("Requires clean L_ProvingGround and inactive PIE")
    samples, issues = {}, []
    all_skill_casts, second_casts, ultimate_casts = [0, 0], [0, 0], [0, 0]

    def action(name="read", slot=0):
        return editor_call("pie_action", {"action": name, "slot": slot})

    def players_of(group):
        return {p["slot"]: p for p in group if "slot" in p}

    def boss_of(group):
        found = [p for p in group if p.get("radius") is not None]
        return found[0] if len(found) == 1 else None

    def cues_ok(p):
        # Server worlds never play cosmetic cues. skills counts every skill cue (E/Q/R), skills2 Q only, ultimates R only.
        return (all(p[s].get("skills") == (0 if p[s]["server"] else all_skill_casts[s] + second_casts[s])
                    and p[s].get("skills2", 0) == (0 if p[s]["server"] else second_casts[s])
                    and p[s].get("ultimates", 0) == (0 if p[s]["server"] else ultimate_casts[s])
                    for s in (0, 1)))

    def wait_state(label, predicate, timeout=6.0, kind="players"):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            data = action("read", 0)
            samples[label] = data
            if isinstance(data, dict) and len(data) == 3:
                for group in data.values():
                    players = players_of(group)
                    if set(players) != {0, 1}:
                        break
                    if kind == "boss":
                        entity = boss_of(group)
                        if entity is None or not predicate(entity, players):
                            break
                    elif not predicate(players):
                        break
                else:
                    return data
            time.sleep(0.1)
        return None

    def wait_hud(label, predicate, timeout=4.0):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            data = editor_call("pie_hud", {})
            samples[label] = data
            flat = [row for group in data.values() for row in group]
            if len(flat) == 2 and {row["local_slot"] for row in flat} == {0, 1}:
                by_slot = {row["local_slot"]: row for row in flat}
                if predicate(by_slot):
                    return by_slot
            time.sleep(0.05)
        return None

    def wait_skill_fx(label, slot, kind, instances, timeout=1.6):
        """Capture the short 0.35 s client-only ultimate cue (Kind + instance count) before it auto-clears."""
        deadline = time.monotonic() + timeout
        max_fx = {}
        while time.monotonic() < deadline:
            data = action("read", 0)
            samples[label] = data
            if isinstance(data, dict) and len(data) == 3:
                clients, bad = 0, False
                for world, group in data.items():
                    players = players_of(group)
                    if set(players) != {0, 1}:
                        bad = True
                        break
                    row = players[slot]
                    if row["server"]:
                        if row.get("fx", 0) != 0 or row.get("ultimates", 0) != 0:
                            bad = True
                            break
                        continue
                    clients += 1
                    if row.get("fx_kind") == kind and row.get("ultimates") == ultimate_casts[slot]:
                        max_fx[world] = max(max_fx.get(world, 0), row.get("fx", 0))
                if not bad and clients == 2 and len(max_fx) == 2 and all(v == instances for v in max_fx.values()):
                    samples[label + "_instances"] = max_fx
                    return True
            time.sleep(0.04)
        samples[label + "_instances"] = max_fx
        return False

    try:
        _skill_pie_start(editor_call, samples)
        rows = _respawn_rows(editor_call("pie_snapshot", {}))
        samples["ability_counts"] = {world: {pid: entry["ability_count"] for pid, entry in row.items()}
                                     for world, row in rows.items()}
        if not _asc_ready(rows):
            issues.append("abilities: seated players did not bind the ASC with all 4 granted abilities on every world")
        if wait_state("baseline", lambda p: p[0]["hp"] == 100 and p[1]["hp"] == 100
                      and p[0]["stamina"] == 100 and p[1]["stamina"] == 100
                      and p[0]["ember_energy"] == 0 and p[1]["ember_energy"] == 0
                      and p[0]["ember_energy_max"] == 100 and p[1]["ember_energy_max"] == 100
                      and not p[0]["dead"] and not p[1]["dead"] and cues_ok(p), timeout=4.0) is None:
            issues.append("baseline: seated players did not start at 100 health/stamina with 0/100 Ember Energy")
        if wait_hud("hud_baseline", lambda hs: hs[0]["local_ember_energy"] == 0 and hs[1]["local_ember_energy"] == 0
                    and hs[0]["local_max_ember_energy"] == 100 and hs[1]["local_max_ember_energy"] == 100
                    and hs[0]["teammate_ember_energy"] == 0 and hs[1]["teammate_ember_energy"] == 0
                    and hs[0]["teammate_max_ember_energy"] == 100 and hs[1]["teammate_max_ember_energy"] == 100
                    and hs[0]["local_ultimate_name"] == "Ember Requiem"
                    and hs[1]["local_ultimate_name"] == "Cinder Cataclysm"
                    and hs[0]["local_ultimate_cost"] == 100 and hs[1]["local_ultimate_cost"] == 100
                    and hs[0]["local_ultimate_cooldown"] == 0 and hs[1]["local_ultimate_cooldown"] == 0
                    and hs[0]["local_ultimate_ready"] is False and hs[1]["local_ultimate_ready"] is False,
                    timeout=4.0) is None:
            issues.append("hud_baseline: HUD did not show 0/100 Ember Energy, seat ultimate names/cost/cooldown or not-ready state")

        # --- 1. Ember Energy replication and auto-respawn clear (no enemies yet) ---
        probe = editor_call("pie_asc_energy", {"energy": 75, "slot": 0})
        samples["energy_probe_pre_death_0"] = probe
        if not isinstance(probe, list) or len(probe) != 1 or abs(probe[0].get("ember_energy", -1) - 75) > 0.01:
            issues.append("energy_probe_pre_death_0: pie_asc_energy did not set seat 0 Ember Energy to 75")
        probe = editor_call("pie_asc_energy", {"energy": 80, "slot": 1})
        samples["energy_probe_pre_death_1"] = probe
        if not isinstance(probe, list) or len(probe) != 1 or abs(probe[0].get("ember_energy", -1) - 80) > 0.01:
            issues.append("energy_probe_pre_death_1: pie_asc_energy did not set seat 1 Ember Energy to 80")
        if wait_state("pre_death_energy", lambda p: abs(p[0]["ember_energy"] - 75) < 0.01
                      and abs(p[1]["ember_energy"] - 80) < 0.01, timeout=3.0) is None:
            issues.append("pre_death_energy: 75/80 Ember Energy did not replicate")
        if wait_hud("hud_pre_death_energy", lambda hs: abs(hs[0]["local_ember_energy"] - 75) < 0.1
                    and abs(hs[1]["local_ember_energy"] - 80) < 0.1
                    and abs(hs[0]["teammate_ember_energy"] - 80) < 0.1
                    and abs(hs[1]["teammate_ember_energy"] - 75) < 0.1
                    and hs[0]["local_ultimate_ready"] is False and hs[1]["local_ultimate_ready"] is False,
                    timeout=3.0) is None:
            issues.append("hud_pre_death_energy: HUD did not show the replicated 75/80 Ember Energy as not ready")
        editor_call("pie_asc_damage", {"amount": 200})
        if wait_state("energy_dead", lambda p: p[0]["dead"] is True and p[1]["dead"] is True
                      and p[0]["hp"] == 0 and p[1]["hp"] == 0
                      and abs(p[0]["ember_energy"] - 75) < 0.01 and abs(p[1]["ember_energy"] - 80) < 0.01,
                      timeout=3.0) is None:
            issues.append("energy_dead: both seated players did not die with their Ember Energy still at 75/80")
        action("ultimate", 0)
        action("ultimate", 1)
        time.sleep(0.45)
        dead_reject = action("read", 0)
        samples["dead_ultimate_reject"] = dead_reject
        for group in dead_reject.values():
            players = players_of(group)
            if (set(players) != {0, 1} or players[0]["dead"] is not True or players[1]["dead"] is not True
                    or players[0]["hp"] != 0 or players[1]["hp"] != 0
                    or abs(players[0]["ember_energy"] - 75) > 0.01 or abs(players[1]["ember_energy"] - 80) > 0.01
                    or not cues_ok(players)):
                issues.append("dead_ultimate_reject: R ultimate while dead changed energy/health or sent a cue")
                break
        if wait_hud("hud_dead_ultimate_reject", lambda hs: all(h["local_ultimate_ready"] is False
                    and h["local_ultimate_cooldown"] == 0 for h in hs.values()), timeout=2.0) is None:
            issues.append("hud_dead_ultimate_reject: HUD showed an ultimate-ready or cooldown state while dead")
        death_time = time.monotonic()
        respawned = wait_state("energy_auto_respawn", lambda p: p[0]["dead"] is False and p[1]["dead"] is False
                               and p[0]["hp"] == 100 and p[1]["hp"] == 100
                               and p[0]["stamina"] == 100 and p[1]["stamina"] == 100
                               and abs(p[0]["ember_energy"]) < 0.01 and abs(p[1]["ember_energy"]) < 0.01, timeout=9.0)
        samples["energy_auto_respawn_seconds"] = time.monotonic() - death_time
        if respawned is None:
            issues.append("energy_auto_respawn: automatic respawn did not restore 100 health/stamina and clear Ember Energy to 0")
        elif wait_hud("hud_energy_auto_respawn", lambda hs: all(
                abs(h["local_ember_energy"]) < 0.01 and abs(h["teammate_ember_energy"]) < 0.01
                and h["local_ultimate_ready"] is False and h["local_ultimate_cooldown"] == 0
                for h in hs.values()), timeout=3.0) is None:
            issues.append("hud_energy_auto_respawn: HUD did not show cleared Ember Energy/not-ready ultimate after auto respawn")

        # --- 2. Boss session: natural energy accrual, rejections, Ember Requiem and Cinder Cataclysm ---
        action("boss", 0)
        opening = wait_state("boss_opening", lambda b, p: b["hp"] == 240 and b["broken"] is False
                             and b["action"] in ("Quake", "Cleave") and b["seconds"] > 0
                             and b["ember_mark"] is False
                             and p[0]["stamina"] == 100 and p[1]["stamina"] == 100
                             and p[0]["ember_energy"] == 0 and p[1]["ember_energy"] == 0,
                             timeout=5.0, kind="boss")
        if opening is None:
            issues.append("boss_opening: Boss did not start at 240 health with a fresh warning and 0/100 Ember Energy")
            raise RuntimeError("Boss fixture unavailable for the ultimate session")

        action("attack", 0)
        if wait_state("basic_boss", lambda b, p: b["hp"] == 220 and b["broken"] is False
                      and p[0]["stamina"] == 100 and p[1]["stamina"] == 100
                      and abs(p[0]["ember_energy"] - 10) < 0.01 and p[1]["ember_energy"] == 0
                      and cues_ok(p), timeout=3.0, kind="boss") is None:
            issues.append("basic_boss: basic attack on the Boss did not deal 20 (240->220) or charge 10 Ember Energy to seat 0 only")
        if wait_hud("hud_basic_boss", lambda hs: abs(hs[0]["local_ember_energy"] - 10) < 0.1
                    and abs(hs[1]["teammate_ember_energy"] - 10) < 0.1
                    and hs[0]["local_ultimate_ready"] is False and hs[1]["local_ultimate_ready"] is False
                    and hs[0]["local_ultimate_cooldown"] == 0, timeout=3.0) is None:
            issues.append("hud_basic_boss: HUD did not show seat 0's 10 Ember Energy on both clients")

        all_skill_casts[0] += 1
        action("skill", 0)
        if wait_state("nova_boss", lambda b, p: b["hp"] == 190 and b["broken"] is False
                      and b["ember_mark"] is True and 3.0 < b["ember_mark_seconds"] <= 6.01
                      and p[0]["stamina"] == 70 and p[1]["stamina"] == 100
                      and abs(p[0]["ember_energy"] - 25) < 0.01 and p[1]["ember_energy"] == 0
                      and cues_ok(p), timeout=3.0, kind="boss") is None:
            issues.append("nova_boss: Ember Nova on the Boss did not deal 30 (220->190), spend 30 stamina, apply Ember Mark or charge 15 Ember Energy (10->25)")

        action("ultimate", 0)
        time.sleep(0.45)
        rejected = action("read", 0)
        samples["ultimate_reject_low_energy"] = rejected
        for group in rejected.values():
            b, p = boss_of(group), players_of(group)
            if (b is None or set(p) != {0, 1} or b["hp"] != 190 or not b["ember_mark"]
                    or p[0]["stamina"] != 70 or abs(p[0]["ember_energy"] - 25) > 0.01 or not cues_ok(p)):
                issues.append("ultimate_reject_low_energy: R ultimate at 25/100 Ember Energy changed Boss/seat state or sent a cue")
                break
        if wait_hud("hud_ultimate_reject_low_energy", lambda hs: all(
                h["local_ultimate_ready"] is False and h["local_ultimate_cooldown"] == 0 for h in hs.values())
                and abs(hs[0]["local_ember_energy"] - 25) < 0.1, timeout=2.0) is None:
            issues.append("hud_ultimate_reject_low_energy: HUD did not keep the ultimate not-ready with 25 energy and no cooldown")

        cap = editor_call("pie_asc_energy", {"energy": 150, "slot": 0})
        samples["energy_cap_probe"] = cap
        if (not isinstance(cap, list) or len(cap) != 1 or cap[0].get("slot") != 0
                or abs(cap[0].get("ember_energy", -1) - 100) > 0.01
                or abs(cap[0].get("max_ember_energy", -1) - 100) > 0.01):
            issues.append("energy_cap_probe: pie_asc_energy 150 on seat 0 was not clamped to MaxEmberEnergy 100")
        cap1 = editor_call("pie_asc_energy", {"energy": 100, "slot": 1})
        samples["energy_ready_probe_1"] = cap1
        if not isinstance(cap1, list) or len(cap1) != 1 or abs(cap1[0].get("ember_energy", -1) - 100) > 0.01:
            issues.append("energy_ready_probe_1: pie_asc_energy did not set seat 1 Ember Energy to 100")
        if wait_state("energy_ready", lambda b, p: b["hp"] == 190 and b["broken"] is False
                      and abs(p[0]["ember_energy"] - 100) < 0.01 and abs(p[1]["ember_energy"] - 100) < 0.01
                      and p[0]["stamina"] == 70 and p[1]["stamina"] == 100, timeout=3.0, kind="boss") is None:
            issues.append("energy_ready: 100/100 Ember Energy did not replicate with the expected Boss/stamina state")
        if wait_hud("hud_energy_ready", lambda hs: all(
                abs(h["local_ember_energy"] - 100) < 0.1 and abs(h["teammate_ember_energy"] - 100) < 0.1
                and h["local_ultimate_ready"] is True and h["local_ultimate_cooldown"] == 0 for h in hs.values()),
                timeout=3.0) is None:
            issues.append("hud_energy_ready: HUD did not show both ultimates ready at 100/100 Ember Energy")

        editor_call("pie_asc_health", {"health": 100})
        editor_call("pie_asc_stamina", {"stamina": 40, "slot": 0})
        editor_call("pie_asc_stamina", {"stamina": 50, "slot": 1})
        if wait_state("requiem_setup", lambda b, p: b["hp"] == 190 and b["broken"] is False
                      and p[0]["stamina"] == 40 and p[1]["stamina"] == 50
                      and abs(p[0]["ember_energy"] - 100) < 0.01 and abs(p[1]["ember_energy"] - 100) < 0.01
                      and not p[0]["dead"] and not p[1]["dead"], timeout=3.0, kind="boss") is None:
            issues.append("requiem_setup: 40/50 stamina or 100/100 Ember Energy setup did not replicate before Ember Requiem")

        all_skill_casts[0] += 1
        ultimate_casts[0] += 1
        action("key_r", 0)
        if not wait_skill_fx("requiem_fx", 0, 4, 112, timeout=1.6):
            issues.append("requiem_fx: injected R key did not play the Ember Requiem cue (Kind 4, 112 ring instances on both clients, none on the server)")
        if wait_hud("hud_requiem_float", lambda hs: all(
                h["hit_feedback_last_kind"] == 5 and abs(h["hit_feedback_last_amount"] - 40.0) < 0.05
                for h in hs.values()), timeout=2.0) is None:
            issues.append("hud_requiem_float: both clients did not show the PlayerUltimate (kind 5) 40 damage floater for Ember Requiem")
        if wait_state("requiem_state", lambda b, p: b["hp"] == 150 and b["broken"] is False
                      and b["ember_mark"] is True and 3.0 < b["ember_mark_seconds"] <= 6.01
                      and p[0]["stamina"] == 80 and p[1]["stamina"] == 90
                      and abs(p[0]["ember_energy"]) < 0.01 and abs(p[1]["ember_energy"] - 100) < 0.01
                      and p[0]["ember_ward"] is True and p[1]["ember_ward"] is True
                      and 0 < p[0]["ember_ward_seconds"] <= 4.01 and 0 < p[1]["ember_ward_seconds"] <= 4.01
                      and cues_ok(p), timeout=3.0, kind="boss") is None:
            issues.append("requiem_state: Ember Requiem did not deal 40 to the Boss (190->150), refresh Ember Mark 6 s, heal/ward both seats (+40 stamina 40/50 -> 80/90), spend only the caster's 100 Ember Energy (80/100 left) or count its cue")
        if wait_hud("hud_requiem", lambda hs: 0.5 < hs[0]["local_ultimate_cooldown"] <= 12.01
                    and not hs[0]["local_ultimate_ready"] and abs(hs[0]["local_ember_energy"]) < 0.1
                    and abs(hs[0]["teammate_ember_energy"] - 100) < 0.1
                    and hs[0]["local_ember_ward"] is True and hs[0]["teammate_ember_ward"] is True
                    and abs(hs[0]["local_stamina"] - 80) < 0.1 and abs(hs[0]["teammate_stamina"] - 90) < 0.1
                    and hs[1]["local_ultimate_cooldown"] == 0 and hs[1]["local_ultimate_ready"] is True
                    and abs(hs[1]["local_ember_energy"] - 100) < 0.1 and abs(hs[1]["teammate_ember_energy"]) < 0.1
                    and hs[1]["local_ember_ward"] is True and hs[1]["teammate_ember_ward"] is True
                    and abs(hs[1]["local_stamina"] - 90) < 0.1 and abs(hs[1]["teammate_stamina"] - 80) < 0.1,
                    timeout=3.0) is None:
            issues.append("hud_requiem: HUD did not show the 12 s ultimate cooldown, caster at 0/100 and teammate at 100/100 Ember Energy, 80/90 stamina or Ember Ward on both seats")

        # D12-11: Ember Ward lasts 4 s while the Ember Mark on the Boss lasts 6 s, so the ward expires first
        # with the mark still ticking (about 2 s left by game clock); Cataclysm is cast inside that window.
        ward_expired = wait_state("ward_expired", lambda b, p: b["hp"] == 150 and b["ember_mark"] is True
                                  and 0.15 < b["ember_mark_seconds"] < 2.9
                                  and p[0]["ember_ward"] is False and p[1]["ember_ward"] is False
                                  and p[0]["ember_ward_seconds"] == 0 and p[1]["ember_ward_seconds"] == 0
                                  and cues_ok(p), timeout=18.0, kind="boss")
        if ward_expired is None:
            issues.append("ward_expired: the 4 s Ember Ward did not expire before the 6 s Ember Mark or left stale ward state")
        elif wait_hud("hud_ward_expired", lambda hs: all(
                h["local_ember_ward"] is False and h["teammate_ember_ward"] is False
                and h["local_ember_ward_seconds"] == 0 and h["teammate_ember_ward_seconds"] == 0
                and h["boss_ember_marked"] is True and h["boss_ember_mark_seconds"] > 0 for h in hs.values()),
                timeout=4.0) is None:
            issues.append("hud_ward_expired: HUD did not clear Ember Ward on both seats while the Boss Ember Mark remained")

        all_skill_casts[1] += 1
        ultimate_casts[1] += 1
        action("ultimate", 1)
        if not wait_skill_fx("cataclysm_fx", 1, 5, 46, timeout=1.6):
            issues.append("cataclysm_fx: Cinder Cataclysm cue did not play Kind 5 with 46 cone instances on both clients (or leaked onto the server)")
        if wait_hud("hud_cataclysm_float", lambda hs: all(
                h["hit_feedback_last_kind"] == 5 and abs(h["hit_feedback_last_amount"] - 90.0) < 0.05
                for h in hs.values()), timeout=2.0) is None:
            issues.append("hud_cataclysm_float: both clients did not show the PlayerUltimate (kind 5) 90 damage resonance floater for Cinder Cataclysm")
        if wait_state("cataclysm_state", lambda b, p: b["hp"] == 60 and b["ember_mark"] is False
                      and b["ember_mark_seconds"] == 0
                      and p[0]["stamina"] == 90 and p[1]["stamina"] == 100
                      and abs(p[0]["ember_energy"] - 10) < 0.01 and abs(p[1]["ember_energy"] - 10) < 0.01
                      and cues_ok(p), timeout=3.0, kind="boss") is None:
            issues.append("cataclysm_state: marked Cinder Cataclysm did not deal 90 to the Boss (150->60), consume Ember Mark, trigger Ember Echo (+10 stamina 80/90 -> 90/100 and +10 Ember Energy to both seats) or spend 100 energy")
        if wait_hud("hud_cataclysm", lambda hs: 0.5 < hs[1]["local_ultimate_cooldown"] <= 10.01
                    and not hs[1]["local_ultimate_ready"] and abs(hs[1]["local_ember_energy"] - 10) < 0.1
                    and abs(hs[1]["teammate_ember_energy"] - 10) < 0.1
                    and abs(hs[1]["local_stamina"] - 100) < 0.1 and abs(hs[1]["teammate_stamina"] - 90) < 0.1
                    and hs[0]["local_ultimate_cooldown"] > 0.0 and not hs[0]["local_ultimate_ready"]
                    and abs(hs[0]["local_ember_energy"] - 10) < 0.1 and abs(hs[0]["teammate_ember_energy"] - 10) < 0.1
                    and abs(hs[0]["local_stamina"] - 90) < 0.1 and abs(hs[0]["teammate_stamina"] - 100) < 0.1,
                    timeout=3.0) is None:
            issues.append("hud_cataclysm: HUD did not show the 10 s ultimate cooldown, 10/100 echo Ember Energy or 90/100 stamina on both seats")

        # Full energy while the 10 s cooldown still runs: the R key must be rejected without spending energy.
        refill = editor_call("pie_asc_energy", {"energy": 100, "slot": 1})
        samples["energy_cooldown_probe_1"] = refill
        if not isinstance(refill, list) or len(refill) != 1 or abs(refill[0].get("ember_energy", -1) - 100) > 0.01:
            issues.append("energy_cooldown_probe_1: pie_asc_energy did not refill seat 1 to 100 while on cooldown")
        if wait_state("cooldown_refill_state", lambda b, p: b["hp"] == 60 and b["ember_mark"] is False
                      and p[0]["stamina"] == 90 and p[1]["stamina"] == 100
                      and abs(p[0]["ember_energy"] - 10) < 0.01 and abs(p[1]["ember_energy"] - 100) < 0.01,
                      timeout=3.0, kind="boss") is None:
            issues.append("cooldown_refill_state: refilling seat 1 to 100 Ember Energy did not replicate next to the 10/100 energy and 90/100 stamina state")
        action("key_r", 1)
        time.sleep(0.45)
        cd_reject = action("read", 0)
        samples["ultimate_reject_cooldown"] = cd_reject
        for group in cd_reject.values():
            b, p = boss_of(group), players_of(group)
            if (b is None or set(p) != {0, 1} or b["hp"] != 60
                    or p[0]["stamina"] != 90 or p[1]["stamina"] != 100
                    or abs(p[0]["ember_energy"] - 10) > 0.01 or abs(p[1]["ember_energy"] - 100) > 0.01
                    or not cues_ok(p)):
                issues.append("ultimate_reject_cooldown: R key at full 100 Ember Energy during the 10 s cooldown changed energy/Boss state or sent a cue")
                break
        if wait_hud("hud_ultimate_reject_cooldown", lambda hs: hs[1]["local_ultimate_cooldown"] > 0.0
                    and hs[1]["local_ultimate_ready"] is False and abs(hs[1]["local_ember_energy"] - 100) < 0.1
                    and hs[0]["local_ultimate_ready"] is False and hs[0]["local_ultimate_cooldown"] > 0.0,
                    timeout=2.0) is None:
            issues.append("hud_ultimate_reject_cooldown: HUD did not show seat 1 at 100 energy but not ready while its ultimate cooldown runs")

        # D12-11: fresh Nova mark on the 60 health Boss (60->30) expires naturally after about 6 s.
        all_skill_casts[0] += 1
        action("skill", 0)
        remark = wait_state("remark_nova", lambda b, p: b["hp"] == 30 and b["ember_mark"] is True
                            and 4.5 < b["ember_mark_seconds"] <= 6.01
                            and p[0]["stamina"] == 60 and abs(p[0]["ember_energy"] - 25) < 0.01
                            and cues_ok(p), timeout=6.0, kind="boss")
        if remark is None:
            issues.append("remark_nova: Ember Nova on the 60 health Boss did not deal 30 (60->30), refresh a 6 s Ember Mark, spend 30 stamina or charge 15 Ember Energy (10->25)")
        else:
            server_boss = next((entity for group in remark.values() for entity in group
                                if entity.get("radius") is not None and entity.get("server")), None)
            samples["mark_observed_remaining"] = server_boss["ember_mark_seconds"] if server_boss else 0.0
            if wait_state("mark_countdown", lambda b, p: b["hp"] == 30 and b["ember_mark"] is True
                          and 0.0 < b["ember_mark_seconds"] < 1.5, timeout=20.0, kind="boss") is None:
                issues.append("mark_countdown: the fresh 6 s Ember Mark did not run down to its last 1.5 s")
            if wait_state("mark_expired", lambda b, p: b["hp"] == 30 and b["ember_mark"] is False
                          and b["ember_mark_seconds"] == 0, timeout=15.0, kind="boss") is None:
                issues.append("mark_expired: the 6 s Ember Mark did not expire on the Boss")
            if wait_hud("hud_mark_expired", lambda hs: all(
                    h["boss_ember_marked"] is False and h["boss_ember_mark_seconds"] == 0
                    for h in hs.values()), timeout=6.0) is None:
                issues.append("hud_mark_expired: HUD did not clear the Boss Ember Mark after the 6 s mark expired")

        # --- 3. Fresh session: marked Cinder Cataclysm under Boss Broken (60 x 1.5 x 1.5 = 135) + Ember Echo ---
        if editor_call("status", "")["playing"]:
            editor_call("stop", "")
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            current = editor_call("status", "")
            if not current["playing"] and current["map"] == initial["map"]:
                break
            time.sleep(0.2)
        else:
            raise RuntimeError("Editor did not restore between the ultimate sessions")
        all_skill_casts[:] = [0, 0]
        second_casts[:] = [0, 0]
        ultimate_casts[:] = [0, 0]
        samples["broken_login"] = {}
        _skill_pie_start(editor_call, samples["broken_login"])
        if wait_state("broken_baseline", lambda p: p[0]["hp"] == 100 and p[1]["hp"] == 100
                      and p[0]["stamina"] == 100 and p[1]["stamina"] == 100
                      and abs(p[0]["ember_energy"]) < 0.01 and abs(p[1]["ember_energy"]) < 0.01
                      and cues_ok(p), timeout=4.0) is None:
            issues.append("broken_baseline: seated players did not start the second session at 100 health/stamina with 0/100 Ember Energy")
        # Seat 0 starts at 40 energy so basic hit (+10), Nova (+15) and Ember Echo (+10) are all observable;
        # seat 1 holds 100 for Cataclysm. Set before spawning the Boss so the 3 s Broken window stays free.
        probe0 = editor_call("pie_asc_energy", {"energy": 40, "slot": 0})
        samples["broken_energy_probe_0"] = probe0
        probe1 = editor_call("pie_asc_energy", {"energy": 100, "slot": 1})
        samples["broken_energy_probe_1"] = probe1
        if (not isinstance(probe0, list) or len(probe0) != 1 or abs(probe0[0].get("ember_energy", -1) - 40) > 0.01
                or not isinstance(probe1, list) or len(probe1) != 1 or abs(probe1[0].get("ember_energy", -1) - 100) > 0.01):
            issues.append("broken_energy_probe: pie_asc_energy did not set seat 0/1 Ember Energy to 40/100 before the Broken stacking check")
        if wait_state("broken_energy_setup", lambda p: abs(p[0]["ember_energy"] - 40) < 0.01
                      and abs(p[1]["ember_energy"] - 100) < 0.01 and cues_ok(p), timeout=5.0) is None:
            issues.append("broken_energy_setup: 40/100 Ember Energy setup did not replicate before the Broken stacking check")
        action("boss", 0)
        broken_open = wait_state("broken_opening", lambda b, p: b["hp"] == 240 and b["broken"] is False
                                 and b["action"] in ("Quake", "Cleave") and b["seconds"] > 1.2
                                 and p[0]["hp"] == 100 and p[1]["hp"] == 100
                                 and p[0]["stamina"] == 100 and p[1]["stamina"] == 100
                                 and abs(p[0]["ember_energy"] - 40) < 0.01 and abs(p[1]["ember_energy"] - 100) < 0.01,
                                 timeout=8.0, kind="boss")
        if broken_open is None:
            raise RuntimeError("Boss fixture unavailable for the Broken stacking session")
        action("attack", 0)
        action("attack", 1)
        if wait_state("broken_ready", lambda b, p: b["action"] == "Broken" and b["broken"] is True
                      and b["hp"] == 200 and b["broken_seconds"] > 0 and b["break_count"] == 1
                      and b["ember_mark"] is False and abs(p[0]["ember_energy"] - 50) < 0.01
                      and abs(p[1]["ember_energy"] - 100) < 0.01 and cues_ok(p),
                      timeout=5.0, kind="boss") is None:
            issues.append("broken_ready: two players' basic attacks during the warning did not break the Boss (240->200, Broken) or charge the basic-hit Ember Energy (40->50)")
        all_skill_casts[0] += 1
        action("skill", 0)
        if wait_state("broken_nova", lambda b, p: b["action"] == "Broken" and b["broken"] is True
                      and b["hp"] == 155 and b["ember_mark"] is True and b["ember_mark_seconds"] > 0.4
                      and b["broken_seconds"] > 0 and p[0]["stamina"] == 70 and p[1]["stamina"] == 100
                      and abs(p[0]["ember_energy"] - 65) < 0.01 and abs(p[1]["ember_energy"] - 100) < 0.01
                      and not p[0]["dead"] and not p[1]["dead"] and cues_ok(p),
                      timeout=4.0, kind="boss") is None:
            issues.append("broken_nova: Ember Nova during Broken did not deal 45 (200->155), mark the Boss, spend 30 stamina or charge 15 Ember Energy (50->65)")
        all_skill_casts[1] += 1
        ultimate_casts[1] += 1
        action("ultimate", 1)
        if wait_hud("hud_broken_cataclysm_float", lambda hs: all(
                h["hit_feedback_last_kind"] == 5 and abs(h["hit_feedback_last_amount"] - 135.0) < 0.05
                for h in hs.values()), timeout=5.0) is None:
            issues.append("hud_broken_cataclysm_float: both clients did not show the PlayerUltimate (kind 5) 135 stacking floater for marked Cinder Cataclysm under Broken")
        if wait_state("broken_cataclysm", lambda b, p: b["hp"] == 20 and b["action"] == "Shift" and b["broken"] is False
                      and b["ember_mark"] is False and b["ember_mark_seconds"] == 0
                      and p[0]["stamina"] == 80 and p[1]["stamina"] == 100
                      and abs(p[0]["ember_energy"] - 75) < 0.01 and abs(p[1]["ember_energy"] - 10) < 0.01
                      and cues_ok(p), timeout=5.0, kind="boss") is None:
            issues.append("broken_cataclysm: marked Cinder Cataclysm under Broken did not deal 135 (155->20), consume the mark, trigger Ember Echo (+10 stamina 70/100 -> 80/100 and +10 Ember Energy 65/0 -> 75/10) or start Shift")
        if wait_hud("hud_broken_cataclysm", lambda hs: 0.5 < hs[1]["local_ultimate_cooldown"] <= 10.01
                    and not hs[1]["local_ultimate_ready"] and abs(hs[1]["local_ember_energy"] - 10) < 0.1
                    and abs(hs[1]["teammate_ember_energy"] - 75) < 0.1
                    and abs(hs[1]["local_stamina"] - 100) < 0.1 and abs(hs[1]["teammate_stamina"] - 80) < 0.1
                    and abs(hs[0]["local_ember_energy"] - 75) < 0.1 and abs(hs[0]["teammate_ember_energy"] - 10) < 0.1
                    and abs(hs[0]["local_stamina"] - 80) < 0.1 and abs(hs[0]["teammate_stamina"] - 100) < 0.1
                    and hs[0]["boss_broken"] is False and hs[0]["boss_ember_marked"] is False,
                    timeout=5.0) is None:
            issues.append("hud_broken_cataclysm: HUD did not show the 10 s Cataclysm cooldown, 10/75 echo Ember Energy, 80/100 stamina or cleared Broken/Mark")
    except Exception as exc:
        issues.append(f"{type(exc).__name__}: {exc}")
    finally:
        if editor_call("status", "")["playing"]:
            editor_call("stop", "")
        deadline = time.monotonic() + 15
        restored_status = editor_call("status", "")
        while time.monotonic() < deadline:
            restored_status = editor_call("status", "")
            if not restored_status["playing"] and restored_status["map"] == initial["map"]:
                break
            time.sleep(0.2)
        else:
            issues.append("Editor not restored")
        if any(editor_call("dirty_packages", {}).values()):
            issues.append("Dirty packages after PIE")
    return {"passed": not issues, "issues": issues, "samples": samples, "restored_map": restored_status["map"]}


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


_EXPECTED_PLAYER_ABILITY_COUNT = 4  # Strike (test/legacy starter) + seat skill (Ember Nova / Cinder Lance) + seat second skill (Ember Mend / Cinder Flare) + seat ultimate (Ember Requiem / Cinder Cataclysm)


def _asc_ready(rows):
    """True when every player in every world has the bound ASC and the granted abilities."""
    if len(rows) != 3 or any(len(row) != 2 for row in rows.values()):
        return False
    for row in rows.values():
        for entry in row.values():
            if not (entry["asc_state"] and entry["asc_state"] == entry["asc_pawn"]
                    and entry["asc_owner"] == entry["player_state_path"]
                    and entry["asc_avatar"] == entry["pawn_path"]
                    and entry["callback_bind_count"] == 1):
                return False
            # ServerOnly abilities replicate to the owning client, not to simulated proxies.
            if "ROLE_SIMULATED_PROXY" in entry["role"]:
                if entry["ability_count"] not in (0, _EXPECTED_PLAYER_ABILITY_COUNT):
                    return False
            elif entry["ability_count"] != _EXPECTED_PLAYER_ABILITY_COUNT:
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
                if entry["ability_count"] not in (0, _EXPECTED_PLAYER_ABILITY_COUNT):
                    issues.append(f"{label}: {world}: player {pid} granted ability count {entry['ability_count']}")
            elif entry["ability_count"] != _EXPECTED_PLAYER_ABILITY_COUNT:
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


def test_lag(editor_call):
    """D11-05/D11-02/D11-03: engine packet emulation on the active PIE net drivers. With 60 ms latency the Ember
    Requiem cue arrives exactly once, energy/heal/ward apply once and the 0.35 s FX clears; with 120 ms latency +
    5% packet loss a basic attack on the probe target deals 20 and charges +10 Ember Energy exactly once, the
    reliable hit feedback reaches both clients exactly once, and no FX or further feedback remains after settling.
    Resets emulation, stops PIE and verifies restoration. Requires clean L_ProvingGround and inactive PIE."""
    initial = editor_call("status", "")
    if (initial["playing"] or not (initial["map"] or "").endswith("/L_ProvingGround.L_ProvingGround")
            or any(editor_call("dirty_packages", {}).values())):
        raise RuntimeError("Requires clean L_ProvingGround and inactive PIE")
    samples, issues = {}, []

    def action(name="read", slot=0):
        return editor_call("pie_action", {"action": name, "slot": slot})

    def players_of(group):
        return {p["slot"]: p for p in group if "slot" in p}

    def boss_of(group):
        found = [p for p in group if p.get("radius") is not None]
        return found[0] if len(found) == 1 else None

    def rows_ok(data, predicate):
        for group in data.values():
            players = players_of(group)
            if set(players) != {0, 1}:
                return False
            if not predicate(group, players, players[0].get("server") is True):
                return False
        return True

    def wait_read(label, predicate, timeout=12.0):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            data = action("read", 0)
            samples[label] = data
            if isinstance(data, dict) and len(data) == 3 and rows_ok(data, predicate):
                return data
            time.sleep(0.08)
        return None

    def wait_hud(label, predicate, timeout=12.0):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            data = editor_call("pie_hud", {})
            samples[label] = data
            flat = [row for group in data.values() for row in group]
            if len(flat) == 2 and {row["local_slot"] for row in flat} == {0, 1}:
                by_slot = {row["local_slot"]: row for row in flat}
                if predicate(by_slot):
                    return by_slot
            time.sleep(0.08)
        return None

    def emulation(values, label):
        result = editor_call("pie_net_emulation", values)
        samples[label] = result
        if not isinstance(result, dict) or len(result.get("worlds", [])) != 3:
            issues.append(f"{label}: pie_net_emulation did not reach all three PIE worlds ({result!r})")
        return result

    try:
        _skill_pie_start(editor_call, samples)
        if wait_read("lag_seated", lambda b, p, srv: not p[0]["dead"] and not p[1]["dead"]
                     and p[0]["ember_energy"] == 0 and p[1]["ember_energy"] == 0, 6.0) is None:
            issues.append("lag_seated: two living seated players at 0/0 Ember Energy did not replicate before the latency phase")
        # --- Phase 1: 60 ms latency, no loss: the unreliable ultimate cue is still delivered exactly once. ---
        emulation({"lag": 60}, "emulation_latency")
        probe = editor_call("pie_asc_energy", {"energy": 100, "slot": 0})
        samples["energy_probe_latency"] = probe
        if not isinstance(probe, list) or len(probe) != 1 or abs(probe[0].get("ember_energy", -1) - 100) > 0.01:
            issues.append("energy_probe_latency: pie_asc_energy did not set seat 0 to 100")
        stamina_probe = editor_call("pie_asc_stamina", {"stamina": 40, "slot": 0})
        samples["stamina_probe_latency"] = stamina_probe
        if wait_read("lag_energy_ready", lambda b, p, srv: p[0]["ember_energy"] == 100 and p[1]["ember_energy"] == 0
                     and p[0]["stamina"] == 40, 10.0) is None:
            issues.append("lag_energy_ready: 100/0 Ember Energy and 40 stamina did not replicate under 60 ms latency")
        if wait_hud("lag_hud_ready", lambda hs: hs[0]["local_ultimate_ready"] is True
                    and hs[1]["local_ultimate_ready"] is False, 10.0) is None:
            issues.append("lag_hud_ready: HUD did not show seat 0 ultimate ready under 60 ms latency")
        action("ultimate", 0)
        if wait_read("lag_requiem", lambda b, p, srv: p[0]["ember_energy"] == 0 and p[1]["ember_energy"] == 0
                     and p[0]["stamina"] == 80 and p[1]["stamina"] == 100
                     and p[0]["ember_ward"] is True and p[1]["ember_ward"] is True, 12.0) is None:
            issues.append("lag_requiem: Ember Requiem did not apply once under latency (caster 100->0 energy, 40->80 stamina, both warded)")
        if wait_read("lag_requiem_cues", lambda b, p, srv: ((p[0]["ultimates"] == 0 and p[1]["ultimates"] == 0
                                                             and p[0].get("fx_kind") == -1) if srv
                                                            else (p[0]["ultimates"] == 1 and p[1]["ultimates"] == 0
                                                                  and p[0].get("fx_kind") == 4)), 10.0) is None:
            issues.append("lag_requiem_cues: client ultimate cue was not received exactly once under latency (or leaked onto authority)")
        if wait_hud("lag_requiem_hud", lambda hs: 0.5 < hs[0]["local_ultimate_cooldown"] <= 12.01
                    and hs[0]["local_ultimate_ready"] is False and abs(hs[0]["local_ember_energy"]) < 0.1
                    and hs[0]["hit_feedback_total"] == 0 and hs[1]["hit_feedback_total"] == 0
                    and abs(hs[1]["local_ember_energy"]) < 0.1, 10.0) is None:
            issues.append("lag_requiem_hud: HUD did not show the 12 s cooldown/0 energy or recorded damage feedback for a pure heal+ward ultimate")
        if wait_read("lag_requiem_fx_cleared", lambda b, p, srv: p[0].get("fx", 0) == 0 and p[1].get("fx", 0) == 0
                     and ((p[0].get("fx_kind") == -1) if srv else (p[0].get("fx_kind") == 4))
                     and ((p[0]["ultimates"] == 0 and p[1]["ultimates"] == 0) if srv
                          else (p[0]["ultimates"] == 1 and p[1]["ultimates"] == 0)), 8.0) is None:
            issues.append("lag_requiem_fx_cleared: the Kind 4 ultimate FX did not clear after 0.35 s under latency or its cue count changed")
        time.sleep(1.0)
        settled = action("read", 0)
        samples["lag_latency_settled"] = settled
        if not rows_ok(settled, lambda b, p, srv: p[0]["ember_energy"] == 0 and p[1]["ember_energy"] == 0
                       and p[0].get("fx", 0) == 0 and p[1].get("fx", 0) == 0
                       and ((p[0]["ultimates"] == 0 and p[1]["ultimates"] == 0) if srv
                            else (p[0]["ultimates"] == 1 and p[1]["ultimates"] == 0))):
            issues.append("lag_latency_settled: Ember Requiem state or cue counters changed after settling under latency")

        # --- Phase 2: 120 ms latency + 5% loss: authoritative damage/energy and reliable feedback stay single-shot. ---
        emulation({"lag": 120, "loss": 5}, "emulation_latency_loss")
        action("target", 0)
        if wait_read("lag_loss_target", lambda g, p, srv: [t.get("hp") for t in g if "target" in t] == [100], 12.0) is None:
            issues.append("lag_loss_target: the probe target did not replicate at 100 HP under latency + 5% loss before the basic attack")
        action("attack", 0)
        if wait_read("lag_loss_basic", lambda b, p, srv: p[0]["ember_energy"] == 10 and p[1]["ember_energy"] == 0, 15.0) is None:
            issues.append("lag_loss_basic: the basic attack under latency + 5% loss did not charge exactly +10 Ember Energy once")
        hit = samples.get("lag_loss_basic") or {}
        if not hit or any(len([t for t in g if "target" in t]) != 1 or [t["hp"] for t in g if "target" in t] != [80.0] for g in hit.values()):
            issues.append("lag_loss_basic: the probe target did not lose exactly 20 HP (100 -> 80) on every world under packet loss")
        if wait_hud("lag_loss_float", lambda hs: all(
                h["hit_feedback_total"] == 1 and h["hit_feedback_last_kind"] == 0
                and abs(h["hit_feedback_last_amount"] - 20.0) < 0.05 for h in hs.values()), 15.0) is None:
            issues.append("lag_loss_float: both clients did not receive exactly one reliable 20 PlayerBasic floater under packet loss")
        time.sleep(1.2)
        settle = action("read", 0)
        samples["lag_loss_settled"] = settle
        if not rows_ok(settle, lambda b, p, srv: p[0]["ember_energy"] == 10 and p[1]["ember_energy"] == 0
                       and p[0].get("fx", 0) == 0 and p[1].get("fx", 0) == 0
                       and ((p[0]["ultimates"] == 0 and p[1]["ultimates"] == 0) if srv
                            else (p[0]["ultimates"] == 1 and p[1]["ultimates"] == 0))) or any(
                len([t for t in g if "target" in t]) != 1 or [t["hp"] for t in g if "target" in t] != [80.0]
                for g in settle.values()):
            issues.append("lag_loss_settled: target HP, Ember Energy, feedback or cue counters changed after settling under packet loss")
        settled_hud = editor_call("pie_hud", {})
        samples["lag_loss_settled_hud"] = settled_hud
        if not all(h["hit_feedback_total"] == 1 for group in settled_hud.values() for h in group):
            issues.append("lag_loss_settled_hud: reliable hit feedback total kept increasing after the basic attack settled")
        emulation({"reset": True}, "emulation_reset")
    except Exception as exc:
        issues.append(f"{type(exc).__name__}: {exc}")
    finally:
        if editor_call("status", "")["playing"]:
            editor_call("stop", "")
        deadline = time.monotonic() + 15
        restored_status = editor_call("status", "")
        while time.monotonic() < deadline:
            restored_status = editor_call("status", "")
            if not restored_status["playing"] and restored_status["map"] == initial["map"]:
                break
            time.sleep(0.2)
        else:
            issues.append("Editor not restored")
        if any(editor_call("dirty_packages", {}).values()):
            issues.append("Dirty packages after PIE")
    return {"passed": not issues, "issues": issues, "samples": samples, "restored_map": restored_status["map"]}


def test_grip(editor_call):
    """D14-01: phase-two Ember Grip co-op rescue move. A living seated player farther than 320 cm from the Boss while the
    teammate is within 220 cm and visible triggers a 2.2 s Grip warning (160 cm ring, 24 segments on clients, focus on the
    victim, HUD banner on both clients). The teammate hitting the Boss during the warning rescues the victim (Recover, no
    damage, no Break progress); letting it expire fails it (victim takes 30 BossAttack damage, landed +1); killing the
    rescuer mid-warning interrupts it (still resolves with victim damage and no failed increment). Each scenario reaches
    phase two through the scripted opening (Quake resolve, Cleave resolve, combo to 100 -> Shift), then seat 1 dodges
    away from the Boss with the PIE away fixture (>320 cm) while seat 0 stays in melee range. D14-02: clients also play
    dedicated Grip cues (GripStart 14 on the warning, GripEnd 15 on Recover, authority stays at sfx 0 / kind -1); the
    failure session captures both client viewports during the Grip banner and after it clears and asserts the red-banner
    pixel ratio (warning >= 0.25, cleared <= 0.05); a fourth latency session applies 60 ms engine packet emulation and
    still requires a single rescue. Stops PIE and verifies restoration."""
    initial = editor_call("status", "")
    if (initial["playing"] or not (initial["map"] or "").endswith("/L_ProvingGround.L_ProvingGround")
            or any(editor_call("dirty_packages", {}).values())):
        raise RuntimeError("Requires clean L_ProvingGround and inactive PIE")
    samples, issues = {}, []

    def action(name="read", slot=0):
        return editor_call("pie_action", {"action": name, "slot": slot})

    def players_of(group):
        return {p["slot"]: p for p in group if "slot" in p}

    def boss_of(group):
        found = [p for p in group if p.get("radius") is not None]
        return found[0] if len(found) == 1 else None

    def wait(label, predicate, timeout=8.0):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            rows = samples[label] = action("read", 0)
            if isinstance(rows, dict) and len(rows) == 3:
                ok = True
                for group in rows.values():
                    boss, players = boss_of(group), players_of(group)
                    if boss is None or set(players) != {0, 1} or not predicate(boss, players):
                        ok = False
                        break
                if ok:
                    return True
            time.sleep(0.05)
        return False

    def wait_hud(label, predicate, timeout=2.5):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            data = editor_call("pie_hud", {})
            samples[label] = data
            flat = [row for group in data.values() for row in group]
            if len(flat) == 2 and {row["local_slot"] for row in flat} == {0, 1}:
                by_slot = {row["local_slot"]: row for row in flat}
                if predicate(by_slot):
                    return by_slot
            time.sleep(0.05)
        return None

    def stop_pie():
        if editor_call("status", "")["playing"]:
            editor_call("stop", "")
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            current = editor_call("status", "")
            if not current["playing"] and current["map"] == initial["map"]:
                return True
            time.sleep(0.2)
        return False

    def warned(b, shape, radius):
        return (b["action"] == shape and b["radius"] == radius and b["seconds"] > 0
                and (b["server"] or b["segments"] == (60 if shape == "Quake" else (22 if shape == "Cleave" else 24))))

    def wait_seated(label, timeout=6.0):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            data = samples[label] = action("read", 0)
            if isinstance(data, dict) and len(data) == 3 and all(
                    set(players_of(group)) == {0, 1}
                    and not players_of(group)[0]["dead"] and not players_of(group)[1]["dead"]
                    for group in data.values()):
                return True
            time.sleep(0.05)
        return False

    def grip_cue(b, kind):
        return (b["sfx"] == 0 and b["sfx_kind"] == -1) if b["server"] else (b["sfx_kind"] == kind)

    def emulation(values, label):
        result = editor_call("pie_net_emulation", values)
        samples[label] = result
        if not isinstance(result, dict) or len(result.get("worlds", [])) != 3:
            issues.append(f"{label}: pie_net_emulation did not reach all three PIE worlds ({result!r})")
        return result

    def server_state(rows):
        for group in rows.values():
            boss, players = boss_of(group), players_of(group)
            if boss is not None and boss.get("server") is True:
                return boss, players
        raise RuntimeError("server world missing from PIE action snapshot")

    def setup_to_grip(label):
        action("boss", 0)
        if not wait(label + "_opening", lambda b, p: warned(b, "Quake", 300) and b["focus"] == 0 and b["hp"] == 240, 8.0):
            issues.append(f"{label}: opening Quake 300 warning did not appear")
            return False
        if not wait(label + "_opening_resolved", lambda b, p: b["action"] == "Recover" and b["landed"] == 2
                    and b["hp"] == 240 and p[0]["hp"] == 84 and p[1]["hp"] == 84, 8.0):
            issues.append(f"{label}: opening Quake did not resolve as expected (240 HP, 84/84)")
            return False
        action("combo", 1)
        if not wait(label + "_cleave", lambda b, p: b["focus"] == 1 and b["hp"] == 170
                    and warned(b, "Cleave", 380), 8.0):
            issues.append(f"{label}: seat 1 combo did not produce the 380 Cleave at 170 HP")
            return False
        if not wait(label + "_cleave_resolved", lambda b, p: b["action"] == "Recover" and b["landed"] == 3
                    and b["hp"] == 170 and p[0]["hp"] == 84 and p[1]["hp"] == 62, 8.0):
            issues.append(f"{label}: Cleave did not resolve as expected (84/62)")
            return False
        action("combo", 0)
        action("away", 1)
        if not wait(label + "_shift", lambda b, p: b["phase"] == 2 and b["action"] == "Shift" and b["hp"] == 100, 8.0):
            issues.append(f"{label}: seat 0 combo did not trigger the phase-two Shift at 100 HP")
            return False
        grip_bi0 = server_state(samples[label + "_shift"])[0]["break_interrupted"]
        samples[label + "_grip_bi0"] = grip_bi0
        if not wait(label + "_grip", lambda b, p: warned(b, "Grip", 160) and b["focus"] == 1
                    and b["seconds"] <= 2.21 and b["break_progress"] == 0 and b["break_count"] == 0
                    and b["break_interrupted"] == grip_bi0 and b["grip_rescued"] == 0 and b["grip_failed"] == 0
                    and b["grip_interrupted"] == 0 and grip_cue(b, 14) and p[0]["hp"] > 0 and p[1]["hp"] > 0, 12.0):
            issues.append(f"{label}: phase-two Ember Grip 160 warning on seat 1 (with GripStart cue on clients only) did not appear after seat 1 retreated")
            return False
        return True

    for scenario in ("success", "failure", "interrupt", "latency"):
        try:
            _skill_pie_start(editor_call, samples)
            if scenario == "latency":
                if not wait_seated("latency_seated", 6.0):
                    issues.append("latency_seated: two living seated players did not replicate before applying 60 ms latency")
                emulation({"lag": 60}, "latency_emulation")
            if not setup_to_grip(scenario):
                continue
            grip_rows = samples[scenario + "_grip"]
            boss0, players0 = server_state(grip_rows)
            grip_bi0 = samples[scenario + "_grip_bi0"]
            boss_hp0, landed0 = boss0["hp"], boss0["landed"]
            hp0, hp1 = players0[0]["hp"], players0[1]["hp"]
            if scenario in ("success", "latency"):
                action("attack", 0)
                if not wait(scenario + "_rescued", lambda b, p: b["action"] == "Recover" and b["grip_rescued"] == 1
                            and b["grip_failed"] == 0 and b["grip_interrupted"] == 0 and b["radius"] == 0
                            and b["segments"] == 0 and b["hp"] == boss_hp0 - 20
                            and p[0]["hp"] == hp0 and p[1]["hp"] == hp1
                            and b["break_progress"] == 0 and b["break_count"] == 0
                            and b["break_interrupted"] == grip_bi0 and grip_cue(b, 15),
                            6.5 if scenario == "latency" else 5.0):
                    issues.append(f"{scenario}: seat 0 hit did not rescue seat 1 (Recover, rescued=1, GripEnd 15 cue on clients only, no victim damage, no Break progress, Boss -20)")
            elif scenario == "failure":
                warn_shots = None
                clear_shots = None
                if wait_hud(scenario + "_hud", lambda hs: all(
                        h["boss_action"] == "Grip" and abs(h["boss_warning_radius"] - 160.0) < 0.01
                        and h["boss_warning_cone"] is False and h["local_in_boss_warning"] is True
                        and h["boss_warning_seconds"] > 0 for h in hs.values()), 2.5) is None:
                    issues.append(f"{scenario}: HUD did not show the Grip warning banner/160 radius/danger state on both clients")
                else:
                    warn_shots = _request_viewport_shots(editor_call, "d14_grip_warning", issues)
                    samples["d14_grip_warning_shots"] = warn_shots
                if not wait(scenario + "_failed", lambda b, p: b["action"] == "Recover" and b["grip_failed"] == 1
                            and b["grip_rescued"] == 0 and b["grip_interrupted"] == 0
                            and abs(p[0]["hp"] - hp0) < 0.01 and abs(p[1]["hp"] - (hp1 - 30.0)) < 0.01
                            and b["landed"] == landed0 + 1 and b["break_progress"] == 0 and b["break_count"] == 0
                            and grip_cue(b, 15), 5.0):
                    issues.append(f"{scenario}: unrecovered Grip did not fail for 30 BossAttack victim damage (victim {hp1}->{hp1 - 30}), landed +1, GripEnd 15 cue on clients only and no Break progress")
                else:
                    if wait_hud(scenario + "_hud_cleared", lambda hs: all(
                            h["local_in_boss_warning"] is False and h["boss_warning_seconds"] == 0
                            and h["boss_warning_radius"] == 0 for h in hs.values()), 3.0) is None:
                        issues.append(f"{scenario}: both clients HUD did not clear the Grip warning after it resolved")
                    clear_shots = _request_viewport_shots(editor_call, "d14_grip_cleared", issues)
                    samples["d14_grip_cleared_shots"] = clear_shots
                if warn_shots is not None or clear_shots is not None:
                    warn_ratios = _capture_banner_ratios(warn_shots, "d14_grip_banner", issues) if warn_shots is not None else None
                    clear_ratios = _capture_banner_ratios(clear_shots, "d14_grip_banner_cleared", issues) if clear_shots is not None else None
                    samples["d14_grip_banner_ratios"] = {"warning": warn_ratios, "cleared": clear_ratios}
                    if warn_ratios is not None and any(ratio < 0.25 for ratio in warn_ratios.values()):
                        issues.append(f"d14_grip_banner_pixels: Grip warning banner red pixels missing on a client capture ({warn_ratios})")
                    if clear_ratios is not None and any(ratio > 0.05 for ratio in clear_ratios.values()):
                        issues.append(f"d14_grip_banner_pixels: warning banner pixels persisted after the Grip resolved ({clear_ratios})")
            else:
                action("defeat_player", 0)
                if not wait(scenario + "_interrupted", lambda b, p: b["grip_interrupted"] == 1
                            and b["grip_failed"] == 0 and b["grip_rescued"] == 0 and p[0]["hp"] == 0, 4.0):
                    issues.append(f"{scenario}: downing the rescuer mid-Grip did not increment grip_interrupted once")
                elif not wait(scenario + "_resolved", lambda b, p: b["action"] == "Recover" and b["grip_interrupted"] == 1
                              and b["grip_failed"] == 0 and b["grip_rescued"] == 0
                              and abs(p[1]["hp"] - (hp1 - 30.0)) < 0.01 and b["landed"] == landed0 + 1
                              and b["break_progress"] == 0 and b["break_count"] == 0 and grip_cue(b, 15), 5.0):
                    issues.append(f"{scenario}: interrupted Grip did not resolve with victim damage, a GripEnd 15 clients-only cue and no failed increment")
        except Exception as exc:
            issues.append(f"{scenario}: {type(exc).__name__}: {exc}")
        finally:
            if scenario == "latency" and editor_call("status", "")["playing"]:
                try:
                    samples[scenario + "_emulation_reset"] = editor_call("pie_net_emulation", {"reset": True})
                except Exception as exc:
                    issues.append(f"{scenario}: NetEmulation reset failed ({type(exc).__name__}: {exc})")
            if not stop_pie():
                issues.append(f"{scenario}: editor did not stop PIE and restore the map")
            if any(editor_call("dirty_packages", {}).values()):
                issues.append(f"{scenario}: dirty packages after PIE")
    return {"passed": not issues, "issues": issues, "samples": samples, "restored_map": initial["map"]}
