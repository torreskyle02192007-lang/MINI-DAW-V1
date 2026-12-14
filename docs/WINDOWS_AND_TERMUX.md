# Building the Windows app from your phone (GitHub + Termux)

You do not need a PC to *build* MiniDAW. GitHub compiles it on a Windows
machine in the cloud; Termux only pushes the code and fetches the result.

## One-time setup in Termux

```bash
termux-setup-storage                      # allow access to Downloads (tap Allow)
pkg update -y && pkg install -y git gh unzip python
cd ~ && rm -rf MiniDAW
unzip -o ~/storage/downloads/MiniDAW-Windows-Ready.zip
cd MiniDAW
bash tools/build_termux.sh
```

The script then:

1. asks you to log in to GitHub (choose **GitHub.com → HTTPS → Login with a web
   browser**, copy the one-time code, approve in the browser);
2. pushes the project to `torreskyle02192007-lang/MINI-DAW-V1` as one new commit
   on top of the existing history (no force-push);
3. waits for the **Windows x64 build** run (first build ≈ 15–25 min);
4. saves `MiniDAW-Windows-x64.zip` into your phone's Downloads folder.

To use another repo or branch: `MINIDAW_REPO=owner/name MINIDAW_BRANCH=main bash tools/build_termux.sh`

## Getting the app onto Windows

Every successful build on `main` updates a release called **MiniDAW (latest build)**:

`https://github.com/torreskyle02192007-lang/MINI-DAW-V1/releases/tag/latest`

Open that page on the PC, download `MiniDAW-Windows-x64.zip`, unzip it, and run
`MiniDAW.exe`. The app is unsigned, so Windows SmartScreen may warn: click
**More info → Run anyway**. The exe is statically linked, so no extra runtime
needs installing.

## What the cloud build does on every push

1. `tools/check_source.py` – source regression checks
2. CMake + MSVC x64 Release build (JUCE 8.0.4)
3. `MiniDAWTests.exe` – logic tests (arrangement undo/redo, project save/load)
4. starts `MiniDAW.exe` for 10 s as a smoke test (informational)
5. zips and publishes the release

If a build fails, open the run on the **Actions** tab (or let the Termux script
print the failing lines) and send the error text to Claude.

## Local build on Windows (optional)

```powershell
powershell -ExecutionPolicy Bypass -File tools\build_windows.ps1
```

## Honest limits

- Audio recording, VST3 hosting and MIDI hardware paths are compiled and the app
  starts, but they have not been exercised against real Windows audio hardware or
  third-party plug-ins in this build pipeline. Test those on a real PC.
- The `.exe` is not code-signed.
- This is the Windows desktop app; the Android port is still future work (see
  `Android/README.md`).
