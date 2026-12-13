# Phase 5A reproducible probes

Run from the repository root using Windows PowerShell. The probes generate their own fixtures in disposable temporary directories. No media collection, physical card, or device connection is used.

```powershell
py -3.14 -m venv build/phase5a/locked
$phase5Python = 'build/phase5a/locked/Scripts/python.exe'
& $phase5Python -m pip install --only-binary=:all: -r tools/phase5a/requirements-package.txt
& $phase5Python -m pip check
& $phase5Python tools/phase5a/qt_probe.py
& $phase5Python tools/phase5a/transfer_probe.py
```

The Qt probe opens and cancels three native Windows dialogs by default. Run with --interactive to choose the generated text file in the file pickers and the initial fixture directory in the folder picker. Use --no-dialogs for noninteractive Windows sessions without a desktop. The frozen program uses the same switches.

```powershell
& $phase5Python -m PyInstaller --onedir --noupx --noconfirm --specpath build/phase5a/locked-spec --workpath build/phase5a/locked-work --distpath build/phase5a/locked-dist tools/phase5a/qt_probe.py
& build/phase5a/locked-dist/qt_probe/qt_probe.exe --no-dialogs
```

Obtain the exact Gyan FFmpeg 9.1 Essentials Windows x64 release via the [publisher release archive](https://github.com/GyanD/codexffmpeg/releases). Verify ZIP SHA-256 B9BBBB3ACECE000CBEEC994F856649354E52C773807841E78908374B24D658FD before extracting into build/phase5a/ffmpeg. FFprobe must be alongside FFmpeg. The rolling Essentials URL used initially may now point to a newer build.

```powershell
$phase5FFmpeg = (Get-ChildItem build/phase5a/ffmpeg -Filter ffmpeg.exe -Recurse | Select-Object -First 1).FullName
& $phase5Python tools/phase5a/media_probe.py $phase5FFmpeg
```

AMF is optional hardware. The media probe reports failure for that leg on a machine without a working AMF encoder. The report distinguishes that result from earlier software checks.

Focused native host regressions can run in Ubuntu WSL with g++ installed.

```powershell
foreach ($phase5Suite in @('library-data','catalog-refresh-controller','parent-center-content','music-workflow','music-artwork-resolver','media-playback-workflow','media-playback-gamepad')) {
    wsl -d Ubuntu -- bash "device/working-ui/tests/run-$phase5Suite-tests.sh"
    if ($LASTEXITCODE) { throw "$phase5Suite failed" }
}
wsl -d Ubuntu -- bash device/working-ui/tests/run-mpv-output-config-regression-test.sh
if ($LASTEXITCODE) { throw 'MPV output regression failed' }
```

Read-only inventory used Get-Disk, Get-Partition, Get-Volume, Get-PSDrive and Get-CimInstance for video controllers and system memory. Correlate volumes with Get-Partition piped to Get-Volume for the selected disk; disk numbers and drive letters can change. Avoid publishing unique identifiers or unrelated volume names.

See the [feasibility report](../../docs/phase5/FEASIBILITY.md) for measured results and boundaries.
