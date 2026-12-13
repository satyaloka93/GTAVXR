# Build the standalone MVGA installer

On Windows x64 with .NET Framework 4.8, use Windows PowerShell in this source folder. Select the published PSVR2.8 GTAVXR.exe as the build reference. The build script verifies it by SHA-256. No game or mod files are embedded.

```powershell
.\Build-MvgaSetup.ps1 -Launcher $launcher -Output .\GTAVXR-MVGA-Setup.exe
```

For the end-to-end test, set the variables to an existing Suite library with GTAVXR 1.0.5 installed, the original MVGA 2.65 ZIP, and a new empty test location that does not yet exist. Close the launcher and game. The test copies the version manifest and five base shader blobs into that new folder, uses temporary profile records there and reads the configured game update. Its output stays in that private folder. Do not distribute those files.

```powershell
.\Test-MvgaSetup.ps1 -Setup (Resolve-Path .\GTAVXR-MVGA-Setup.exe).Path -Launcher $launcher -SourceLibrary $library -Zip $zip -Fresh $newFolder
```

Unattended modes are `--status`, `--install` and `--restore`. Use `--launcher` for a specific published PSVR2.8 executable. The active Suite library and selected profile are the defaults. Override them with `--library` and `--profile` (profile ID). Supply `--zip` when installing without an existing card. In PowerShell pipe the command through `Out-Host` to wait for the Windows application and see its output. Exit code 0 means success.
