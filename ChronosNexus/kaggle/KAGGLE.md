# Kaggle CPU execution

From the repository root in PowerShell, create a source archive in a fresh directory:

    New-Item -ItemType Directory -Force .\x64 | Out-Null
    & .\ChronosNexus\kaggle\New-SourceArchive.ps1 -OutputZip .\x64\chronos-nexus-source.zip

Upload the archive as a private dataset and attach it to a private CPU notebook. Set Accelerator to **None**. In a notebook terminal or cell, adjust the mounted archive path and run:

    unzip /kaggle/input/YOUR-DATASET/chronos-nexus-source.zip -d /tmp/chronos-source
    python3 -B /tmp/chronos-source/kaggle/test_compliance_preflight.py
    python3 /tmp/chronos-source/kaggle/compliance_preflight.py /tmp/chronos-source/ChronosNexus /kaggle/working/chronos-acceptance --energy-accounting

The supervisor builds Release, runs the tests, and executes four short cases. It retains the commands, runtime, memory, checkpoints, forecast progress files and realized results. The [evaluation guide](../benchmark-results/README.md) describes the reference configuration. The notebook template and general runner also support historical strategy reproduction with their own configured flags.

Export /kaggle/working/chronos-acceptance before ending the session. To recover a completed checkpoint, use the recorded benchmark command with its exact strategy, seed and scenario, point the checkpoint option at a copy, and choose replay or resume as described in the [main report](../../README.md#reproducing-the-experiments). Resume adds a new segment budget. Replaying a checkpoint produces realized metrics without repeating its original search. A session stop can discard files that have not been exported.
