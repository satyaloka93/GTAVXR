"""Read a Trainer driving CSV locally. No game or additional packages required."""
import argparse
import csv
from collections import Counter, defaultdict
from math import ceil, isfinite
from pathlib import Path


def percentile(values, fraction):
    samples = sorted(x for x in values if isfinite(x))
    return samples[ceil(len(samples)*fraction)-1] if samples else 0.0


def summarize(path):
    events, groups, footer = [], defaultdict(list), "Incomplete recording"
    with path.open(encoding="utf-8-sig", errors="replace", newline="") as f:
        reader = csv.DictReader(f)
        previous = "0"
        for r in reader:
            if r["ms"].startswith("#"):
                footer = r["ms"][2:]
                continue
            if r.get("flag") is None:
                continue
            if previous != r["mark"]:
                events.append(f'Mark {r["mark"]} at {float(r["ms"])/1000:.2f} s')
                previous = r["mark"]
            if r["menu"] == "1" or r["role"] != "driver" or not 0 <= float(r["game_age_ms"]) < 150:
                continue
            groups[r["headset"], r["runtime"], r["profiles"], r["controller"],
                   r["model"], r["type"], r["route"]].append(r)

    for (device, runtime, profiles, controller, model, kind, route), rows in groups.items():
        print(f"\n{device} / {runtime} / {controller}\n{profiles}\n{model} {kind} / {route}")
        periods = [float(r["frame_ms"]) for r in rows if float(r["frame_ms"]) > 0]
        if not periods:
            continue
        rate = 1000*len(periods)/sum(periods)
        worst = max(rows, key=lambda r: float(r["frame_ms"]))
        print(f'{rate:.1f} pairs/s vs {float(rows[0]["xr_period_hz"]):.1f} Hz, '
              f'p95 {percentile(periods, .95):.1f} ms, worst {max(periods):.1f} ms '
              f'at {float(worst["ms"])/1000:.2f} s')
        print("Flags by pair", dict(Counter(flag for r in rows for flag in r["flag"].split())))
        live = [r for r in rows if r["vehicle"] == r["control_vehicle"]
                and 0 <= float(r["input_age_ms"]) <= 60 and int(r["held"])]
        if not live:
            print("No fresh matched steering grips")
            continue
        print(f'Grip masks {dict(Counter(r["held"] for r in live))}, '
              f'input age p95 {percentile([float(r["input_age_ms"]) for r in live], .95):.1f} ms')
        if route == "bars":
            print("Sensitivity %", sorted({int(r["bike_pct"]) for r in live}))
            active = [r for r in live if r["held"] == "3" and r["tracked"] == "3" and r["bar_settled"] == "1"]
            if active:
                errors = [abs(float(r["bar_target"])-float(r["command"])) for r in active]
                print(f"Absolute target to command difference p95 {percentile(errors, .95):.3f}")
            else:
                print("No settled two-hand samples")
        elif route == "wheel":
            print("Wheel travel degrees", sorted({float(r["travel_deg"]) for r in live}))
    if not groups:
        print("No driver samples with fresh telemetry outside menus")
    for event in events:
        print(event)
    print(footer)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv", type=Path)
    summarize(parser.parse_args().csv)
