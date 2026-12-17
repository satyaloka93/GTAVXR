# Build the GTAVXR PSVR2.11 standalone installer

Extract the archive. In Windows PowerShell on x64 Windows with .NET Framework 4.8 installed, open the extracted directory and run:

```powershell
.\Build-Standalone.ps1 -Package .\payload -Output .\GTAVXR-PSVR2.11-Setup.exe
.\New-PortableSwitcher.ps1 -Package .\payload -Output .\Portable-Switch.ps1
```

The first command compiles StandaloneSetup.cs using the Windows .NET Framework C# compiler. It embeds Switch-GTAVXR.ps1, the PSVR2.11 release manifest and the launcher delta. The second command produces a single PowerShell script with the same patch embedded. Keep the source Switch-GTAVXR.ps1 beside both build scripts.

The setup executable extracts its resources into a temporary directory, invokes Windows PowerShell, remembers a successful launcher selection and removes the temporary files. The switcher verifies the patch and reconstructed launcher before activating the selected build. To inspect an installed launcher without changing it, run the EXE and choose 3.
