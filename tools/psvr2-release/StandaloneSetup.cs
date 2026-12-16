// Windows console wrapper. Embed only the release manifest, switcher and matching patch.
using System;
using System.Diagnostics;
using System.IO;
using System.Reflection;

class StandaloneSetup {
    static int Main(string[] args) {
        bool interactive = args.Length == 0;
        string temp = null;
        try {
            string mode = interactive ? "" : args[0];
            bool choose = false;
            if (interactive) {
                Console.WriteLine("GTAVXR PSVR2.10\n1. Install or update\n2. Restore upstream 1.0.5\n3. Check active launcher\n4. Choose a different launcher to install or update\nPress Enter to exit.");
                switch (Console.ReadLine()) {
                    case "1": mode = "Install"; break;
                    case "2": mode = "Upstream"; break;
                    case "3": mode = "Status"; break;
                    case "4": mode = "Install"; choose = true; break;
                    default: return 0;
                }
            }
            if (args.Length > 2 || (mode != "Install" && mode != "Upstream" && mode != "Status"))
                throw new ArgumentException("Usage: GTAVXR-PSVR2.10-Setup.exe [Install|Upstream|Status] [launcher.exe]");
            string launcher = args.Length == 2 ? Path.GetFullPath(args[1]) : null;
            if (launcher != null && !launcher.EndsWith(".exe", StringComparison.OrdinalIgnoreCase))
                throw new ArgumentException("Select the GTAVXR launcher executable.");
            temp = Path.Combine(Path.GetTempPath(), "GTAVXR-setup-" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(temp);
            foreach (string name in new[]{"Switch-GTAVXR.ps1","GTAVXR-PSVR2.delta","release.json"}) {
                using (Stream input = Assembly.GetExecutingAssembly().GetManifestResourceStream(name))
                using (var output = File.Create(Path.Combine(temp,name))) input.CopyTo(output);
            }
            string settings = Path.Combine(Environment.GetEnvironmentVariable("LOCALAPPDATA") ?? Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"GTAVXR-PSVR2","Switcher");
            string saved = Path.Combine(settings,"launcher-path.local.txt");
            string selection = Path.Combine(temp,"launcher-path.local.txt");
            string beside = Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"GTAVXR.exe");
            if (File.Exists(saved)) File.Copy(saved,selection);
            else if (File.Exists(beside)) File.WriteAllText(selection,beside);
            var start = new ProcessStartInfo(Path.Combine(Environment.SystemDirectory,@"WindowsPowerShell\v1.0\powershell.exe"));
            start.UseShellExecute = false;
            start.Arguments = "-NoProfile -ExecutionPolicy Bypass -File \"" + Path.Combine(temp,"Switch-GTAVXR.ps1") +
                "\" -Mode " + mode + (choose ? " -ChooseLauncher" : "") + (launcher == null ? "" : " -Launcher \"" + launcher + "\"");
            using (var child = Process.Start(start)) {
                child.WaitForExit();
                if (child.ExitCode == 0 && (launcher != null || File.Exists(selection))) {
                    Directory.CreateDirectory(settings);
                    File.WriteAllText(saved,launcher ?? File.ReadAllText(selection));
                }
                return child.ExitCode;
            }
        } catch (Exception e) {
            Console.Error.WriteLine(e.Message);
            return 1;
        } finally {
            if (temp != null && Directory.Exists(temp)) Directory.Delete(temp,true);
            if (interactive) { Console.WriteLine("Press Enter to close."); Console.ReadLine(); }
        }
    }
}
