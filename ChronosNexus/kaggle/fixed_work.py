"""Capture cross-platform diagnostics without time-driven search."""
import difflib
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

exe, output = (Path(value).resolve() for value in sys.argv[1:3])
if output.exists():
    raise FileExistsError(output)
results = {}
for scenario, seed in (("dynamic", 20261217), ("production-cut", 20271129)):
    args = ["--benchmark", "small", str(seed), "phase3", f"--scenario={scenario}",
            "--pruned-initial", "--feasibility-aware-allocator", "--reverse-aid-bounds",
            "--welfare-priority", "--trace-plan"]
    completed = subprocess.run([str(exe), *args], capture_output=True, text=True, check=True, timeout=60)
    lines = completed.stdout.splitlines()
    plan = [line.replace("0x", "") for line in lines if line.startswith("PLAN,")]
    outcomes = [fields[1:21] + fields[22:24] + fields[25:26]
                for fields in (line.split(",") for line in lines if line.startswith("RESULT,"))]
    if not plan or not outcomes:
        raise RuntimeError("Expected plan and realized metrics\n" + completed.stdout)
    results[scenario] = {"arguments": args, "plan": plan, "outcomes": outcomes}
fixture = Path(__file__).resolve().parent.parent / "ChronosNexus/examples/scenario.json"
with tempfile.TemporaryDirectory() as directory:
    path = Path(directory) / "result.json"
    subprocess.run([str(exe), "--scenario-file", str(fixture), "--output", str(path)],
                   capture_output=True, text=True, check=True, timeout=60)
    data = json.loads(path.read_text())
    simulation = data["simulation"]
    results["external_fixture"] = {
        "input_sha256": hashlib.sha256(fixture.read_bytes()).hexdigest(),
        "objective_model": data["objective_model"],
        "assignments": sorted(data["planned"]["assignments"], key=lambda row: row["mission_id"]),
        "outcomes": {key: simulation[key] for key in
                     ("completed", "failed", "remaining_shortage", "stockout_amount", "fuel")},
    }
output.write_text(json.dumps({"binary_sha256": hashlib.sha256(exe.read_bytes()).hexdigest(),
                              "cases": results}, indent=2) + "\n")
if len(sys.argv) == 4:
    reference = json.loads(Path(sys.argv[3]).read_text())["cases"]
    for scenario in results:
        actual, expected = results[scenario], reference[scenario]
        if actual != expected:
            diff = list(difflib.unified_diff(json.dumps(expected, indent=2).splitlines(),
                                            json.dumps(actual, indent=2).splitlines()))
            print(f"{scenario}: serialized decisions or outcomes differ")
            print("\n".join(diff[:40]))
        else:
            print(f"{scenario}: fixed-work evidence matches")
