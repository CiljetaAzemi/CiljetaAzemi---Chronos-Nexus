# Kaggle CPU execution

Kaggle documents up to 12 hours per CPU session, 4 CPU cores, 30 GB RAM and 20 GB of saved notebook output. Hardware varies. Use Accelerator **None** and check the affinity and limits printed by the notebook. Use **Save Version → Save & Run All** for a long run and leave time for the build, simulation and output saving. [Kaggle technical specifications](https://www.kaggle.com/docs/notebooks#technical-specifications)

From the repository root, package the current working-tree sources:

```powershell
& .\ChronosNexus\kaggle\New-SourceArchive.ps1 -OutputZip .\x64\chronos-nexus-source.zip
```

Upload that ZIP as a private Kaggle Dataset. Import `ChronosNexus-CPU.ipynb` and attach the Dataset. Set `INPUT_ZIP` to the mounted ZIP and keep `RUN_EXPERIMENT = False` for the first run. The notebook builds with GCC and CMake, executes the full self-test suite and two fixed-work diagnostics, then runs an eight-second Small preflight and an eight-second resume from its exported checkpoint. Use a fresh `LABEL` for every invocation.

| Size | Scenario | Seed | Existing configuration |
|---|---|---:|---|
| small | dynamic | 20261217 | Expanding-hybrid, historical welfare |
| medium | scarcity | 20271117 | Progressive coordinated, protected welfare |
| large | dynamic | 20271119 | Progressive fixed, protected welfare |
| extreme | standard | 20271121 | Progressive fixed, protected welfare |

After preflight passes, set `SIZE`, set `SECONDS` to one of 1800, 3600, 7200, 14400 or 28800, and enable `RUN_EXPERIMENT`. The runner preserves the 1,024 MiB engine budget and 3-second reserve. It writes raw progress and milestone samples at 1, 5, 15, 30, 60, 120, 240 and 480 minutes as reached. Nominal progress and realized event outcomes are separately labeled.

The equivalent command from the notebook after its build cell is below. Set `SIZE` and `SECONDS` in the notebook configuration before running the command. The runner selects the exact scenario, seed, and policy from the table.

```python
subprocess.run([
    sys.executable, str(scratch / 'source/kaggle/run.py'),
    '--source', str(project), '--build', str(build),
    '--output', str(working / f'chronos-{SIZE}-{LABEL}'),
    '--size', SIZE, '--seconds', str(SECONDS),
], check=True)
```

Use the notebook's experiment cell to package the completed run automatically. The final summary distinguishes `original_completed` and `original_obligations` from all realized completions, which can include aid and urgent work.

## Export and resume

Download the recovery ZIP from a completed notebook version's Output tab or attach that version's outputs as an input to the next notebook. Set `RESUME_ZIP` to the saved ZIP, select the same size and a fresh label, and set `SECONDS` to the **additional** budget. Recovery uses the original Linux executable from the ZIP and verifies its SHA-256. Use the same container image because the executable depends on its runtime libraries. The ZIP includes the checkpoint, progress, milestone samples, final summary when available, raw log and build/environment metadata.

For recovery from session loss, use separately saved segments and confirm each ZIP is downloadable before starting the next. A hard runtime termination can erase output that has yet to be exported by Kaggle. The latest independently saved ZIP remains usable. Segmented runs are a distinct experimental condition because they include restarts. For an interactive run launched as a background subprocess, `runner.snapshot(run_directory, working / 'checkpoint-01.zip')` can export the latest atomically published checkpoint while the run proceeds.

## Standalone verification

```bash
cmake -S ChronosNexus/ChronosNexus -B build-linux -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++
cmake --build build-linux --parallel 2
ctest --test-dir build-linux --output-on-failure
python3 ChronosNexus/kaggle/fixed_work.py build-linux/ChronosNexus linux-fixed.json windows-fixed.json
python3 ChronosNexus/kaggle/run.py --source ChronosNexus/ChronosNexus --build build-linux --output linux-preflight --size small --seconds 8
```

Generate `windows-fixed.json` by running the same `fixed_work.py` with the Visual Studio Release x64 executable and the Windows output path. The reference argument is optional when recording a platform's evidence. The script compares plan traces and selected result fields while omitting elapsed time and memory. Investigate mismatches before asserting equal decisions. Seeded generators can differ across C++ standard libraries even when flags, dimensions, seeds and objectives match. Use the same serialized external scenario for an identical-input cross-platform comparison.

Record the image, compiler, standard library, build profile, CPU model and affinity, executable hash, and OS for every benchmark. Linux reports peak RSS. Windows reports peak working set. Compare speedups within a platform under matched allocations. Compare nominal scores and realized outcomes independently and treat the overall score as platform-dependent because it includes time and memory.

To match the Windows reconstruction config in a standalone Kaggle preflight, add `--reconstruct-chains` to the runner command and repeat it on resume. This switch participates in checkpoint configuration matching. Leave existing preflight archives with their original options.
