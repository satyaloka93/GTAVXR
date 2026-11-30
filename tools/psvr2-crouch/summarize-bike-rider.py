"""Summarize the rider skeleton around each XR grip transition in a Suite session."""
import argparse
import csv
import math
import re
from pathlib import Path

EDGE = re.compile(r"BIKE grip transition vehicle=(\d+) from=(\d+) to=(\d+) qpc=(\d+)")
MASK = ("free", "left", "right", "both")


def point(row, joint):
    values = [row[joint + "_" + axis] for axis in "xyz"]
    return tuple(float(value) for value in values) if all(values) else None


def cm(distance):
    return f"{100 * distance:+.1f}"


def describe(row):
    def height(name):
        v = point(row, name)
        return cm(v[2]) if v else "?"

    parts = [f"bike-local Z cm pelvis={height('pelvis')} chest={height('chest')}"]
    for side in ("l", "r"):
        grip, shoulder, elbow, wrist = [point(row, side + "_" + joint)
                                       for joint in ("grip", "shoulder", "elbow", "wrist")]
        if not all((grip, shoulder, elbow, wrist)):
            parts.append(f"{side} missing joint")
            continue
        parts.append(f"{side} shoulder above bar={cm(shoulder[2]-grip[2])} "
                     f"shoulder ahead of bar={cm(shoulder[1]-grip[1])} "
                     f"upper/forearm={100*math.dist(shoulder, elbow):.1f}/{100*math.dist(elbow, wrist):.1f} "
                     f"wrist above bar={cm(wrist[2]-grip[2])}")
    return " | ".join(parts)


def subtract(a, b):
    return tuple(x-y for x, y in zip(a, b))


def dot(a, b):
    return sum(x*y for x, y in zip(a, b))


def pixel_from_joint(joint, origin, axes, camera, proj, size):
    world = [origin[k]+sum(joint[i]*axes[i][k] for i in range(3)) for k in range(3)]
    delta = subtract(world, camera[12:15])
    xyz = [dot(delta, camera[4*i:4*i+3]) for i in range(3)]
    clip = [sum(v*m for v, m in zip((*xyz, 1), proj[k::4])) for k in (0, 1, 3)]
    if clip[2] <= 0:
        return None
    return (round(size[0]*(1+clip[0]/clip[2])/2), round(size[1]*(1-clip[1]/clip[2])/2))


def report_stereo(log, data, hz, samples):
    saved = set(re.findall(r"BIKE rider stereo saved frame=(\d+)", data))
    for fields in re.findall(r"^BIKE rider stereo frame=(.+)$", data, re.MULTILINE):
        values = dict(token.split("=", 1) for token in ("frame="+fields).split())
        frame, vehicle, model = (values[k] for k in ("frame", "vehicle", "model"))
        if frame not in saved:
            continue
        print(f"{log.parent.name} stereo frame {frame}, vehicle {vehicle}, model {model}, "
              f"hands {MASK[int(values['held'])]}")
        tick = int(values["qpc"])
        # The source image was rendered before readback started. Only use completed samples.
        nearby = [(end, row) for start, end, row in samples if row["vehicle"] == vehicle
                  and int(row["model"], 16) == int(model, 16) and 0 <= tick-end <= .15*hz]
        if not nearby:
            print("  No completed skeleton sample within 150 ms")
            continue
        end, row = max(nearby, key=lambda item: item[0])
        print(f"  Skeleton sample {(tick-end)*1000/hz:.1f} ms earlier  {describe(row)}")
        if "camera1" not in values or "world_origin_x" not in row:
            continue
        cameras = [tuple(map(float, values[f"camera{i}"].split(","))) for i in (0, 1)]
        eyes = [camera[12:15] for camera in cameras]
        projections = [tuple(map(float, values[f"proj{i}"].split(","))) for i in (0, 1)]
        size = tuple(map(int, values["size"].split("x")))
        origin = point(row, "world_origin")
        axes = [subtract(point(row, "world_"+axis), origin) for axis in ("right", "forward", "up")]
        for name in ("l_grip", "r_grip", "l_shoulder", "r_shoulder", "chest"):
            joint = point(row, name)
            if joint:
                pixels = [pixel_from_joint(joint, origin, axes, c, p, size) for c, p in zip(cameras, projections)]
                print(f"  Expected {name} pixel L/R {pixels[0]} / {pixels[1]}")
        center = tuple((l+r)/2 for l, r in zip(*eyes))
        eye_local = [dot(subtract(center, origin), axis) for axis in axes]
        head, hip = point(row, "head"), point(row, "pelvis")
        if head and hip:
            print(f"  Eye midpoint behind head along bike cm {cm(head[1]-eye_local[1])}, "
                  f"pelvis to headset / head joint cm {cm(math.dist(hip, eye_local))} / {cm(math.dist(hip, head))}")
        for side in ("l", "r"):
            shoulder = point(row, side+"_shoulder")
            if shoulder:
                d = subtract(eye_local, shoulder)
                print(f"  Composed eye midpoint minus {side} animated shoulder cm "
                      f"(right, forward, up) {', '.join(cm(v) for v in d)}")


def summarize(native):
    with (native / "bike-rider-pose.csv").open(encoding="utf-8-sig", newline="") as file:
        rows = list(csv.DictReader(file))
    samples = [(int(r["qpc_start"]), int(r["qpc_end"]), r) for r in rows]
    found = False
    for log in sorted(native.glob("activation-*/xr.log")):
        data = log.read_text(errors="replace")
        freq = re.search(r"qpc_frequency=(\d+)", data)
        if not freq:
            continue
        hz = int(freq[1])
        report_stereo(log, data, hz, samples)
        edges = [tuple(map(int, e)) for e in EDGE.findall(data)]
        for i, (vehicle, old, new, tick) in enumerate(edges):
            # Never pair measurements across another switch, even a fast second latch.
            lower = edges[i-1][3] if i else 0
            upper = edges[i+1][3] if i+1 < len(edges) else math.inf
            near = [(start, end, row) for start, end, row in samples
                    if row["vehicle"] == str(vehicle) and lower < start <= end < upper
                    and start < tick+.35*hz and end > tick-.15*hz]
            if not near:
                continue
            before = [s for s in near if 0 < tick-s[1] <= .15*hz]
            after = [s for s in near if 0 < s[0]-tick <= .15*hz]
            settled = [s for s in near if .2*hz <= s[0]-tick <= .35*hz]
            print(f"{log.parent.name} vehicle {vehicle} {MASK[old]} -> {MASK[new]} qpc {tick}")
            found = True
            identity = None
            for label, sample in (("before", before[-1:]), ("after", after[:1]), ("settled", settled[:1])):
                if not sample:
                    print(f"  {label}: no sample in window")
                    continue
                start, end, row = sample[0]
                rider = (row["model"], row["ped"], row["ped_model"])
                if identity is not None and rider != identity:
                    print(f"  {label}: rider or model changed")
                    continue
                identity = rider
                print(f"  {label} {(start-tick)*1000/hz:+.0f}..{(end-tick)*1000/hz:+.0f} ms  {describe(row)}")
    if not found:
        print("No grip transitions overlap the recorded rider samples.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("session", type=Path, help="Suite session directory")
    summarize(parser.parse_args().session / "native")
