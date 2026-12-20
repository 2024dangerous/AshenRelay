"""Validate observed D10 network settings and replicated state across three logs."""
from pathlib import Path
import json
import re
import statistics
import sys


def verify(folder, profile):
    issues, rounds, observed = [], {}, {}
    expected = (60 if profile == "lag" else 0, 5 if profile == "loss" else 0)
    slots = []
    listen = profile == "listen"
    processes = ("server", "a") if listen else ("server", "a", "b")
    for process in processes:
        log = (folder / (process + ".log")).read_text(encoding="utf-8-sig", errors="replace")
        rows = []
        for line in log.splitlines():
            if "D10 role=" not in line or " stats=" not in line:
                continue
            head, stats = line.split(" stats=", 1)
            row = dict(re.findall(r"(\w+)=([^ ]+)", head.split("D10 ", 1)[1]))
            row["stats"] = [[int(n) for n in s.split(",")] for s in stats.split()]
            for key in ("phase", "result"):
                row[key] = row[key].split("::")[-1]
            rows.append(row)
        if not rows:
            issues.append(process + ": missing network samples")
            continue
        if "Fatal error:" in log or "Ensure condition failed" in log:
            issues.append(process + ": engine diagnostic failure")
        expected_role = ("listen" if listen else "server") if process == "server" else "client"
        if any(r["role"] != expected_role for r in rows):
            issues.append(f"{process}: wrong net role")
        playing = [r for r in rows if r["phase"] == "InCombat"]
        settings = {(int(r["lag"]), int(r["loss"])) for r in playing}
        if settings != {expected}:
            issues.append(f"{process}: active lag/loss {settings}, expected {expected}")
        ping = [float(r["ping"]) for r in playing if float(r["ping"]) > 0]
        observed[process] = {"settings_ms_percent": sorted(settings), "samples": len(playing),
                             "median_ping_ms": statistics.median(ping) if ping else None}
        if process == "server":
            settlements = re.findall(r"Round settled Match=(\d+) Victory=(\d) LastEmber=(\d) Disconnect=(\d)", log)
            if settlements != [("1","1","0","0"), ("2","0","0",str(int(profile == "reconnect"))), ("3","1","0","0")]:
                issues.append(f"unexpected settlements {settlements}")
        if playing and (process != "server" or listen):
            slots.append(playing[0]["slot"])
        for match, outcome in enumerate(("Victory", "Defeat", "Victory"), 1):
            samples = [r for r in rows if r["match"] == str(match)]
            phases = list(dict.fromkeys(r["phase"] for r in samples))
            ordered = [p for p in phases if p != "WaitingForPlayers"]
            if ordered != ["Preparing", "Countdown", "InCombat", outcome]:
                issues.append(f"{process} round {match}: missing phase in {phases}")
            settled = [r for r in samples if r["phase"] == outcome and r["result"] == outcome]
            if not settled:
                issues.append(f"{process} round {match}: missing result")
                continue
            stats = settled[-1]["stats"]
            if len(stats) != 2 or stats != rounds.setdefault(match, stats):
                issues.append(f"{process} round {match}: statistics differ")
            if outcome == "Victory" and sum(s[0] for s in stats) != 240:
                issues.append(f"{process} round {match}: wrong damage")
            if outcome == "Defeat" and profile != "reconnect" and any(s[3] == 0 for s in stats):
                issues.append(f"{process} round {match}: expected wipe")
        if profile == "reconnect" and process == "server":
            for match in ("1","2"):
                active = [r for r in playing if r["match"] == match]
                away = [r for r in active if r["count"] == "1" and len(r["stats"]) == 2 and r["stats"][1][4]]
                if not away:
                    issues.append("missing reservation in round " + match)
                else:
                    observed[process]["away_samples_" + match] = len(away)
                    span = float(away[-1]["time"]) - float(away[0]["time"])
                    observed[process]["away_sample_span_s_" + match] = round(span, 2)
                    if match == "1" and not any(r["count"] == "2" and float(r["time"]) > float(away[-1]["time"])
                                                for r in active):
                        issues.append("no return during first combat")
                    # Samples occur every 0.5s, so the observed interval excludes both endpoints. Grace is 15 s.
                    if match == "2" and span < 13.8:
                        issues.append("short reservation before defeat")
            if len(re.findall(r"\[Logout\].*?PlayerSlot=1\b", log)) < 2:
                issues.append("missing real logout events")
            restored = re.findall(r"(?:\[PostLogin\]\[Begin\]|\[Login\]\[Done\]).*?PlayerId=(\d+) PlayerSlot=1", log)
            observed[process]["slot1_ids"] = restored
            if len(restored) < 3 or restored[0] != restored[1] or restored[1] == restored[2]:
                issues.append(f"expected same ID within grace, new ID after timeout: {restored}")
    if sorted(slots) != ["0", "1"]:
        issues.append("clients do not own distinct seats")
    return dict(passed=not issues, profile=profile, issues=issues, observed=observed, rounds=rounds)


if __name__ == "__main__":
    folder = Path(sys.argv[1])
    report = verify(folder, sys.argv[2])
    data = json.dumps(report, indent=2)
    (folder / "summary.json").write_text(data, encoding="utf-8")
    print(data)
    sys.exit(0 if report["passed"] else 1)
