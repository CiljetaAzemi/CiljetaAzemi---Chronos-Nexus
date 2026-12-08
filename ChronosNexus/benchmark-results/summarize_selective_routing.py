"""Export matched routing results and forecast convergence from raw run logs."""
import argparse
import csv
from collections import defaultdict
from pathlib import Path


def summarize(source, output):
    measurements, traces = [], defaultdict(dict)
    fields = {"ORIGINAL_OUTCOME": {0: "completed"},
              "ANYTIME_OUTCOME": {1: "expanded", 5: "critical_ending", 7: "unmet",
                                  9: "fuel", 14: "critical_unserved"},
              "ANYTIME": {1: "planning_complete", 2: "simulated", 5: "candidates",
                          6: "accepted", 10: "seconds", 11: "peak_bytes"},
              "TOTAL_ROUTING_WORK": {0: "states", 1: "arcs"},
              "CANDIDATE_ROUTE_CACHE": dict(enumerate(("path_hits", "path_misses",
                  "constrained_hits", "constrained_misses", "bound_hits", "bound_misses", "cache_charge"))),
              "BENCH_EXIT": {0: "exit", 1: "wall_seconds", 2: "watchdog"}}
    for path in sorted(source.glob("*.log")):
        size, seed, scenario, regime, mode = path.stem.split("-")
        rows = dict(line.split(",", 1) for line in path.read_text(encoding="utf-8-sig").splitlines()
                    if "," in line and line.split(",", 1)[0] in fields)
        record = dict(size=size, seed=seed, scenario=scenario, regime=regime, mode=mode)
        for key, columns in fields.items():
            values = rows.get(key, "").split(",")
            record.update((field, values[index] if index < len(values) else "")
                          for index, field in columns.items())
        measurements.append(record)
        progress = path.with_suffix(".csv")
        if regime == "timed" and progress.exists():
            with progress.open(newline="", encoding="utf-8-sig") as handle:
                points = [(float(row["seconds"]), float(row["expanded"])) for row in csv.DictReader(handle)]
            if points:
                traces[size, seed, scenario][mode] = points
    output.mkdir(parents=True, exist_ok=True)
    with (output / "measurements.csv").open("w", newline="", encoding="utf-8") as handle:
        writer = csv.DictWriter(handle, fieldnames=list(measurements[0]))
        writer.writeheader()
        writer.writerows(measurements)
    if traces:
        with (output / "convergence.csv").open("w", newline="", encoding="utf-8") as handle:
            writer = csv.writer(handle)
            writer.writerow(("size", "seed", "scenario", "mode", "seconds", "forecast_expanded"))
            for case, lines in sorted(traces.items()):
                for mode, points in lines.items():
                    writer.writerows((*case, mode, seconds, score) for seconds, score in points)
        draw(traces, output / "convergence.svg")


def draw(traces, target):
    colors = {"off": "#384658", "paths": "#1b6fcb", "constrained": "#ad4905",
              "bounds": "#16765f", "all": "#7540a6", "selective": "#9c2864"}
    height = 88 + 220 * ((len(traces) + 1) // 2)
    svg = [f'<svg xmlns="http://www.w3.org/2000/svg" width="960" height="{height}">',
           '<rect width="100%" height="100%" fill="white"/>',
           '<g font-family="Segoe UI, sans-serif" fill="#182731">',
           '<text x="30" y="30" font-size="22" font-weight="bold">Incumbent convergence</text>',
           '<text x="30" y="51" font-size="13">Forecast Expanded score versus elapsed seconds. Panel scales differ.</text>']
    modes = list(dict.fromkeys(mode for lines in traces.values() for mode in lines))
    for i, mode in enumerate(modes):
        x = 30 + 125 * i
        svg.append(f'<line x1="{x}" x2="{x+21}" y1="70" y2="70" stroke="{colors[mode]}" stroke-width="3"/>')
        svg.append(f'<text x="{x+26}" y="74" font-size="12">{mode}</text>')
    size_order = {"small": 0, "medium": 1, "large": 2, "extreme": 3}
    ordered = sorted(traces.items(), key=lambda item: (size_order[item[0][0]], item[0][1]))
    for i, ((size, seed, scenario), lines) in enumerate(ordered):
        x, y, w, h = 62 + 475 * (i % 2), 117 + 220 * (i // 2), 385, 143
        xmax = max(t for points in lines.values() for t, _ in points) or 1
        low = min(v for points in lines.values() for _, v in points)
        high = max(max(v for points in lines.values() for _, v in points), low + .01)
        svg.append(f'<text x="{x}" y="{y-12}" font-size="13" font-weight="bold">{size.title()} · {scenario} · {seed}</text>')
        for tick in range(4):
            fraction = tick / 3
            xx, yy = x + fraction * w, y + (1 - fraction) * h
            svg.append(f'<path d="M{x} {yy}h{w} M{xx} {y}v{h}" stroke="#dce2e8"/>')
            svg.append(f'<text x="{x-7}" y="{yy+4}" text-anchor="end" font-size="10">{low+(high-low)*fraction:.2f}</text>')
            svg.append(f'<text x="{xx}" y="{y+h+16}" text-anchor="middle" font-size="10">{xmax*fraction:.1f}</text>')
        for mode, points in lines.items():
            positions = [(x + t / xmax * w, y + (high - v) / (high - low) * h) for t, v in points]
            xx, yy = positions[0]
            steps = f"M{xx:.2f} {yy:.2f}" + "".join(f"H{xx:.2f}V{yy:.2f}" for xx, yy in positions[1:])
            svg.append(f'<path d="{steps}" fill="none" stroke="{colors[mode]}" stroke-width="1.7"/>')
    target.write_text("\n".join(svg + ["</g></svg>"]), encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    summarize(args.logs, args.output)
