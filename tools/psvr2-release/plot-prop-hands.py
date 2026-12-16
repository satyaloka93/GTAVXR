"""Render local PROP_HAND traces as SVG. No game process or dependencies required."""
import argparse
from pathlib import Path
import re

TRACE = re.compile(r"PROP_HAND controller=(sense|quest) hand=([01]) gaps=(\d+) "
                   r"translated=([01]) path_ms_mm=([\d, -]+)")


def render(log):
    rows = []
    for kind, hand, gaps, moved, raw in TRACE.findall(log):
        points = [tuple(map(int, item.split(","))) for item in raw.split() if re.fullmatch(r"\d+(?:,-?\d+){3}", item)]
        if len(points) < 2:
            continue
        # X/Y front and X/Z from above, with one physical scale for both panels.
        axes = list(zip(*points))[1:]
        centers = [(min(a) + max(a)) / 2 for a in axes]
        span = max(100, *(max(a) - min(a) for a in axes))
        scale = 118 / span
        y = 202 * len(rows)
        label = ("PSVR2" if kind == "sense" else "Quest") + (" left" if hand == "0" else " right")
        status = "Translation" if moved == "1" else "Small movement"
        layer = [f'<g transform="translate(0 {y})"><rect x="8" y="6" width="684" height="193" rx="8" fill="#142233"/>',
                 f'<text x="24" y="29">{label}  ·  {points[-1][0]-points[0][0]} ms  ·  {status}  ·  Tracking gaps {gaps}</text>']
        for idx, title in [(1, "Front"), (2, "From above")]:
            cx = 174 + (idx-1)*350
            coords = [(cx+(p[1]-centers[0])*scale, 108+(p[idx+1]-centers[idx])*(-scale if idx == 1 else scale)) for p in points]
            line = " ".join(f"{x:.2f},{v:.2f}" for x, v in coords)
            layer.append(f'<polyline points="{line}" fill="none" stroke="#66d9ed" stroke-width="2"/>')
            for n, (x, v) in enumerate(coords):
                color = "#ffba71" if n == len(coords)-1 else "#ccf7ff"
                layer.append(f'<circle cx="{x:.2f}" cy="{v:.2f}" r="{4 if n == len(coords)-1 else 2}" fill="{color}"/>')
            layer.append(f'<text x="{cx}" y="188" text-anchor="middle">{title} · {span} mm span</text>')
        rows.append("".join(layer) + "</g>")
    if not rows:
        raise ValueError("No complete PROP_HAND traces in this log")
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="700" height="{202*len(rows)}" '
            'font-family="sans-serif" font-size="14" fill="#edf4ff">' + "".join(rows) + "</svg>")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    if args.output.suffix.lower() != ".svg" or args.log.resolve() == args.output.resolve():
        parser.error("Choose a separate .svg output path")
    try:
        args.output.write_text(render(args.log.read_text(encoding="utf-8", errors="replace")), encoding="utf-8")
    except ValueError as error:
        parser.error(str(error))
