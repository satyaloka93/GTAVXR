# Build and verify the 1.0.5 PSVR2 launcher

The published ZIP is a Windows MSDelta patch against the official 1.0.5 launcher. The original Suite bundle and its licensed retail content reader come from the player's own launcher. The three additional resources are the bridge, trainer and rider. The native pose adapter is embedded inside the rider.

1. Build the bridge in Release with x64 MSVC, CMake and OpenXR headers from `code/bridge`. Build the trainer with `code/trainer/build_psvr2_trainer.cmd` as described in the trainer README.
2. Build `tools/psvr2-crouch/native` with CMake, x64 MSVC and the Release configuration. Compile `tools/psvr2-crouch/Psvr2Crouch.cs` with the .NET Framework x64 C# compiler, using `/target:library /platform:x64 /reference:<path-to-ScriptHookVDotNet3.dll> /resource:<path-to-GtavxrBikePose105.dll>,GtavxrBikePose105.dll /out:GtavxrPsvr2Crouch.dll`. Use the SHVDN3 reference from the stock 1.0.5 runtime.
3. Run the command below in Windows PowerShell with Python 3 and the .NET Framework 4.8 SDK installed. The release build pins the bridge and trainer SHA-256 values in `Psvr2Release.cs`. For a new build, update those identities and the expected component hashes in `Test-PortSession.cs` to the binaries being qualified.
4. Run the switch test with a fresh disposable directory. It checks repeated switches, stock recovery, refusal of unknown files, session staging with an empty mod list and with a previous rider, the game-start environment and session cleanup. The fixture intercepts process creation.

```powershell
.\Build-Launcher.ps1 -Upstream C:\upstream\GTAVXR.exe -Bridge C:\build\bridge\gtavxr_native_openxr.dll -Trainer C:\build\trainer\gtavxr_trainer.dll -Rider C:\build\rider\GtavxrPsvr2Crouch.dll -Output C:\build\launcher
.\Test-Switch.ps1 -Package C:\build\launcher\package -Upstream C:\upstream\GTAVXR.exe -TestRoot C:\build\switch-test
```

The integration source is in `code/suite/src/Engine/Psvr2Release.cs` and `PlaySession.cs`. The public Suite source builds a fixture content provider. For the playable launcher, `assemble-overlay.py` links the compiled helper to the four corresponding call sites of the hash-verified upstream launcher. Release assets contain the delta, switcher, optional gaze shim, instructions and attribution.
