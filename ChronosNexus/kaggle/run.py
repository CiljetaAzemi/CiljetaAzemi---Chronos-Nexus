"""Linux CPU experiment runner. Uses only the Python standard library."""
import argparse
import csv
import hashlib
import json
import os
import platform
from pathlib import Path
import shutil
import signal
import subprocess
import uuid


CONFIGS = {
    "small": ("dynamic", 20261217, "--expanding-hybrid", "--welfare-priority"),
    "medium": ("scarcity", 20271117, "--coordinated-search", "--protected-welfare"),
    "large": ("dynamic", 20271119, "--long-search-fixed", "--protected-welfare"),
    "extreme": ("standard", 20271121, "--long-search-fixed", "--protected-welfare"),
}
MILESTONES = (0, 60, 300, 900, 1800, 3600, 7200, 14400, 28800)
OUTCOME = ("legacy expanded completed failed timely_service critical_ending total_ending "
           "unserved transport fuel waste risk events_applied essential_coverage critical_unserved "
           "delivered construction_cost projects essential_unserved").split()


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def write_json(path, values):
    temporary = path.with_suffix(".tmp")
    temporary.write_text(json.dumps(values, indent=2) + "\n", encoding="utf-8")
    temporary.replace(path)


def run(args):
    source, build, output = (Path(v).resolve() for v in (args.source, args.build, args.output))
    resume = Path(args.resume_from).resolve() if args.resume_from else None
    if (output.exists() or "submission-eight-hour" in output.parts or
            (resume and (output.is_relative_to(resume) or resume.is_relative_to(output)))):
        raise ValueError("Choose a fresh output directory separate from all reference runs.")
    executable = build / "ChronosNexus"
    output.mkdir(parents=True)
    # The six-hour Extreme checkpoint needed 4.05 seconds for final replay.
    # The engine makes only 75% of this reserve available to final work.
    reserve_ms = 20000 if args.size == "extreme" and args.seconds >= 60 else 3000
    saved = json.loads((resume / "configuration.json").read_text()) if resume else None
    if saved:
        reserve_ms = saved["reserve_ms"]
    configuration = {"size": args.size, "settings": CONFIGS[args.size],
                     "memory_mib": 1024, "reserve_ms": reserve_ms}
    if getattr(args, "scalable_coordination", False):
        configuration["scalable_coordination"] = True
    if getattr(args, "reconstruct_chains", False):
        configuration["reconstruct_chains"] = True
    if resume:
        if saved != json.loads(json.dumps(configuration)):
            raise ValueError("Resume configuration differs from saved configuration.")
        binary = resume / "ChronosNexus"
        expected_hash = (resume / "binary.sha256").read_text().strip()
        if digest(binary) != expected_hash:
            raise ValueError("Saved Linux binary hash differs.")
        shutil.copyfile(resume / "incumbent.json", output / "incumbent.json")
        shutil.copyfile(resume / "progress.csv", output / "progress.csv")
        shutil.copyfile(resume / "build-environment.json", output / "build-environment.json")
        executable = binary
    elif not executable.is_file():
        raise ValueError("Build ChronosNexus with CMake first.")
    binary = output / "ChronosNexus"
    shutil.copyfile(executable, binary)
    binary.chmod(0o755)
    if not resume:
        shutil.copyfile(build / "CMakeCache.txt", output / "CMakeCache.txt")
        fingerprint = hashlib.sha256()
        for path in sorted(p for p in source.rglob("*") if p.is_file()
                           and (p.suffix in (".cpp", ".h", ".hpp") or p.name == "CMakeLists.txt")):
            fingerprint.update(path.relative_to(source).as_posix().encode() + b"\0")
            fingerprint.update(bytes.fromhex(digest(path)))
        write_json(output / "build-environment.json", {"source_sha256": fingerprint.hexdigest(),
                   "cmake_compiler": next(line.split("=", 1)[1] for line in
                     (build / "CMakeCache.txt").read_text().splitlines()
                     if line.startswith("CMAKE_CXX_COMPILER:FILEPATH=")),
                   "compiler_metadata": [p.read_text() for p in
                     sorted(build.glob("CMakeFiles/*/CMakeCXXCompiler.cmake"))]})
    (output / "binary.sha256").write_text(digest(binary) + "\n")
    write_json(output / "configuration.json", configuration)
    write_json(output / "environment.json", {
        "platform": platform.platform(), "libc": platform.libc_ver(),
        "cpu_affinity": sorted(os.sched_getaffinity(0)),
        "cpu": Path("/proc/cpuinfo").read_text().split("\n\n", 1)[0],
        "memory": Path("/proc/meminfo").read_text().splitlines()[0],
        "cgroup_limits": {str(p): p.read_text().strip() for p in
                          (Path("/sys/fs/cgroup/cpu.max"), Path("/sys/fs/cgroup/memory.max"))
                          if p.is_file()},
    })
    scenario, seed, strategy, objective = CONFIGS[args.size]
    command = [str(binary), "--benchmark", args.size, str(seed), "phase3",
               f"--scenario={scenario}", "--pruned-initial", "--memory-budget-mib=1024",
               f"--reserve-ms={reserve_ms}", "--feasibility-aware-allocator", "--reverse-aid-bounds",
               "--trace-plan", "--evaluation-time-reference=28800", strategy, objective,
               f"--checkpoint={output / 'incumbent.json'}",
               f"--search-progress={output / 'progress.csv'}", "--report-seconds=15",
               f"--time-budget-ms={args.seconds * 1000}"]
    if args.size != "small":
        command.append("--progressive-initial")
    if configuration.get("scalable_coordination"):
        command.append("--scalable-coordination")
    if configuration.get("reconstruct_chains"):
        command.append("--reconstruct-chains")
    if resume:
        command.append("--resume-search")
    write_json(output / "invocation.json", {"command": command, "resumed": bool(resume)})
    with (output / "run.log").open("w", buffering=1) as log:
        process = subprocess.Popen(command, stdout=log, stderr=subprocess.STDOUT)
        try:
            code = process.wait(timeout=args.seconds + 60)
        except (KeyboardInterrupt, subprocess.TimeoutExpired):
            if process.poll() is None:
                process.send_signal(signal.SIGINT)
            try:
                code = process.wait(timeout=30)
            except subprocess.TimeoutExpired:
                process.terminate()
                try:
                    code = process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    code = process.wait()
    records = {}
    realized_supplement = None
    with (output / "run.log").open() as log:
        for line in log:
            if line.startswith("REALIZED_SUPPLEMENT,"):
                realized_supplement = json.loads(line.split(",", 1)[1])
        log.seek(0)
        for row in csv.reader(log):
            if row and row[0] in {"ANYTIME", "ANYTIME_OUTCOME", "LONG_REALIZED_OVERALL",
                                  "INITIAL_PROFILE", "PROGRESSIVE_PROFILE", "RESULT",
                                  "SEARCH_REPAIR", "COORDINATED", "ANYTIME_WORK", "ORIGINAL_OUTCOME",
                                  "SEARCH_COVERAGE"}:
                records[row[0]] = row[1:]
    status = records.get("ANYTIME")
    outcome = records.get("ANYTIME_OUTCOME")
    summary = {"exit_code": code, "requested_additional_seconds": args.seconds,
               "validated_plan": bool(status and status[0] == "1"),
               "planning_complete": bool(status and status[1] == "1"),
               "simulation_complete": bool(status and status[2] == "1" and outcome),
               "realized": dict(zip(OUTCOME, map(float, outcome))) if outcome else None,
               "telemetry": records}
    if status:
        summary.update(search_process_seconds=float(status[10]), peak_rss_bytes=int(status[11]),
                       stop_reason=status[12], stop_stage=status[13])
    if realized_supplement is not None:
        summary["realized_supplement"] = realized_supplement
    if outcome and "LONG_REALIZED_OVERALL" in records:
        summary["realized"]["experimental_overall"] = float(records["LONG_REALIZED_OVERALL"][0])
    if outcome and "ORIGINAL_OUTCOME" in records:
        completed, obligations = map(int, records["ORIGINAL_OUTCOME"])
        summary["realized"].update(original_completed=completed, original_obligations=obligations)
    if "SEARCH_COVERAGE" in records:
        states, constrained, examined, pruned, percent = records["SEARCH_COVERAGE"]
        summary["search_coverage"] = {
            "routing_state_expansions": int(states), "constrained_route_states_expanded": int(constrained),
            "route_extensions_examined": int(examined), "route_extensions_pruned": int(pruned),
            "route_extension_pruned_percent": None if percent == "NA" else float(percent),
        }
    progress = output / "progress.csv"
    if progress.exists():
        with progress.open(newline="") as file:
            rows = [r for r in csv.DictReader(file) if r.get("best_found_seconds")]
        if rows:
            summary["nominal_search"] = rows[-1]
            with (output / "milestones.csv").open("w", newline="") as file:
                writer = csv.DictWriter(file, fieldnames=["target_seconds", *rows[0]])
                writer.writeheader()
                for time in MILESTONES:
                    if time > float(rows[-1]["seconds"]) + 3:
                        continue
                    matches = [r for r in rows if float(r["seconds"]) <= time]
                    if time == 0 or matches:
                        writer.writerow({"target_seconds": time, **(matches[-1] if matches else rows[0])})
    write_json(output / "final-results.json", summary)
    if code or not summary["validated_plan"]:
        raise RuntimeError(f"Run exited with status {code}; inspect {output / 'run.log'}.")
    return summary


def snapshot(run_dir, export_base):
    """Export a recoverable prefix while the optimizer is running, or a completed run."""
    run_dir, export_base = Path(run_dir), Path(export_base)
    staging = export_base.parent / (".snapshot-" + uuid.uuid4().hex)
    staging.mkdir()
    try:
        for name in ("configuration.json", "binary.sha256", "build-environment.json", "ChronosNexus",
                     "incumbent.json", "progress.csv", "environment.json", "invocation.json",
                     "run.log", "milestones.csv", "final-results.json"):
            src = run_dir / name
            if src.is_file():
                shutil.copyfile(src, staging / name)
        checkpoint = json.loads((staging / "incumbent.json").read_text())
        # Progress is appended just after checkpoint publication. Keep only complete
        # rows through that checkpoint, even if copying overlaps later reports.
        path = staging / "progress.csv"
        raw = path.read_bytes()
        lines = raw.splitlines() if raw.endswith(b"\n") else raw.splitlines()[:-1]
        if not lines:
            raise ValueError("Progress header is not available yet.")
        path.write_bytes(b"\n".join([lines[0], *(line for line in lines[1:]
                                    if float(line.split(b",", 1)[0]) <= checkpoint["elapsed"])]) + b"\n")
        target = export_base.with_suffix(".zip")
        if target.exists():
            raise FileExistsError(target)
        temporary = shutil.make_archive(str(staging), "zip", staging)
        Path(temporary).replace(target)
        return target
    finally:
        shutil.rmtree(staging)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", required=True)
    parser.add_argument("--build", required=True)
    parser.add_argument("--output", required=True)
    parser.add_argument("--size", required=True, choices=CONFIGS)
    parser.add_argument("--seconds", required=True, type=int)
    parser.add_argument("--resume-from")
    parser.add_argument("--reconstruct-chains", action="store_true")
    parser.add_argument("--scalable-coordination", action="store_true")
    args = parser.parse_args()
    if not 5 <= args.seconds <= 28800:
        parser.error("Each segment must be between 5 and 28,800 seconds.")
    result = run(args)
    print(f"Validated: {result['validated_plan']}; simulation complete: {result['simulation_complete']}")
