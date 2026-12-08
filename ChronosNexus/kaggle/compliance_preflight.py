"""Short Linux acceptance run on a verified source tree."""

import argparse
import hashlib
import json
import math
import os
import platform
import subprocess
import time
import tempfile
from pathlib import Path


def resident_bytes(pid):
    return int(Path(f"/proc/{pid}/statm").read_text().split()[1]) * os.sysconf("SC_PAGE_SIZE")


def supervised(command, log_path, seconds, memory_bytes):
    """Enforce an external wall deadline and a sampled resident-memory guard."""
    started = time.monotonic()
    reason = None
    peak = 0
    with log_path.open("w", encoding="utf-8") as log:
        with subprocess.Popen(command, stdout=log, stderr=subprocess.STDOUT) as child:
            while child.poll() is None:
                if time.monotonic() - started >= seconds:
                    reason = "wall_deadline"
                else:
                    try:
                        peak = max(peak, resident_bytes(child.pid))
                    except (FileNotFoundError, ProcessLookupError):
                        pass
                    if peak > memory_bytes:
                        reason = "sampled_rss_limit"
                if reason:
                    try:
                        child.kill()
                    except ProcessLookupError:
                        pass
                    break
                time.sleep(0.02)
            code = child.wait()
    return dict(exit_code=code, watchdog_reason=reason, wall_seconds=time.monotonic() - started,
                sampled_peak_rss_bytes=peak)


def assess(sample, checkpoint_exists, seconds, memory_bytes):
    """Distinguish budget compliance, a saved incumbent, and realized completion."""
    anytime = sample.get("anytime", [])
    original = sample.get("original_outcome", [])
    peak = int(anytime[11]) if len(anytime) >= 12 else None
    nonempty = (len(anytime) >= 5 and anytime[0] == "1" and float(anytime[4]) >= 0)
    simulated = len(anytime) >= 3 and anytime[2] == "1" and bool(original)
    within = (sample["exit_code"] == 0 and sample["watchdog_reason"] is None and
              sample["wall_seconds"] <= seconds and peak is not None and
              0 < peak <= memory_bytes and sample["sampled_peak_rss_bytes"] <= memory_bytes)
    return dict(within_measured_budget=within,
                validated_nonempty_checkpoint=bool(checkpoint_exists and nonempty),
                checkpoint_present=checkpoint_exists, simulation_complete=simulated,
                engine_peak_rss_bytes=peak,
                passed=bool(within and checkpoint_exists and nonempty and simulated))


def publish_summary(output, summary):
    temporary = output / "summary.tmp"
    temporary.write_text(json.dumps(summary, indent=2), encoding="utf-8")
    temporary.replace(output / "summary.json")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--energy-accounting", action="store_true")
    args = parser.parse_args()
    source = args.source.resolve()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    with tempfile.TemporaryDirectory(prefix="chronos-compliance-") as directory:
        return run_preflight(source, output, Path(directory) / "build", args.energy_accounting)


def run_preflight(source, output, build, energy_accounting=False):
    with (output / "build.log").open("w") as log:
        for command in (["cmake", "-S", source, "-B", build, "-DCMAKE_BUILD_TYPE=Release"],
                        ["cmake", "--build", build, "--parallel", "2"]):
            subprocess.run(command, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=480)
    binary = build / "ChronosNexus"
    mib = 1024 * 1024
    summary = {"platform": platform.platform(), "cpu_count": len(os.sched_getaffinity(0)),
               "compiler": subprocess.check_output(["c++", "--version"], text=True).splitlines()[0],
               "binary_sha256": hashlib.sha256(binary.read_bytes()).hexdigest(), "runs": {}}
    summary["self_tests"] = supervised([binary, "--self-test"], output / "self-tests.log", 30, 1024*mib)
    publish_summary(output, summary)
    tests = summary["self_tests"]
    if tests["exit_code"] or tests["watchdog_reason"] or tests["wall_seconds"] > 30:
        raise SystemExit("Linux self-tests did not finish within their budget. See summary.json.")
    cases = (("small", 20261217, "dynamic", 7, 2), ("medium", 20271117, "scarcity", 12, 3),
             ("large", 20271119, "dynamic", 30, 7), ("extreme", 20271121, "standard", 60, 20))
    for size, seed, scenario, seconds, reserve in cases:
        checkpoint = output / (size + "-incumbent.json")
        command = [binary, "--benchmark", size, str(seed), "phase3", f"--scenario={scenario}",
                   "--diverse-infrastructure", "--protected-welfare", "--scalable-coordination",
                   "--coordinated-search", "--progressive-initial", "--pruned-initial",
                   "--feasibility-aware-allocator", "--reverse-aid-bounds", "--memory-budget-mib=1024",
                   f"--time-budget-ms={seconds*1000}", f"--reserve-ms={reserve*1000}",
                   f"--checkpoint={checkpoint}",
                   f"--search-progress={output / (size + '-progress.csv')}", "--report-seconds=2"]
        if energy_accounting:
            command += ["--deprivation-half-life=10", "--energy-per-fuel=1",
                        "--energy-per-inventory=1", "--energy-reference=1000"]
        log = output / f"{size}.log"
        sample = supervised(command, log, seconds, 1024*mib)
        for line in log.read_text(encoding="utf-8").splitlines():
            tag, _, value = line.partition(",")
            if tag in {"ANYTIME", "ORIGINAL_OUTCOME", "ANYTIME_OUTCOME", "FINAL_PHASES", "TOTAL_ROUTING_WORK"}:
                sample[tag.lower()] = value.split(",")
            elif tag == "REALIZED_SUPPLEMENT":
                sample["realized_supplement"] = json.loads(value)
        sample["budget_seconds"] = seconds
        sample["command"] = list(map(str, command))
        sample.update(assess(sample, checkpoint.is_file(), seconds, 1024*mib))
        if energy_accounting and sample["passed"]:
            energy = sample["realized_supplement"]
            total = energy["modeled_operational_energy_consumed"]
            sample["energy_accounting_valid"] = (
                energy["modeled_energy_scope"] == "flight_stationary_construction"
                and math.isclose(energy["modeled_flight_energy"], float(sample["anytime_outcome"][9]))
                and math.isclose(energy["modeled_stationary_energy"], energy["energy_resource_consumed"])
                and math.isclose(total, energy["modeled_flight_energy"] + energy["modeled_stationary_energy"]
                                 + energy["modeled_completed_construction_energy"])
                and math.isclose(energy["modeled_operational_energy_penalty_normalized"], total / (total + 1000))
                and energy["scenario_modeled_score"] is not None
            )
            sample["passed"] &= sample["energy_accounting_valid"]
        summary["runs"][size] = sample
        publish_summary(output, summary)
    if any(not row["passed"] for row in summary["runs"].values()):
        raise SystemExit("One or more compliance preflights did not complete. See summary.json.")


if __name__ == "__main__":
    main()
