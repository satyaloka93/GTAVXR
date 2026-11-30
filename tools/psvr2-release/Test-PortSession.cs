// Run against the reconstructed launcher. The process starter captures the contract and never starts GTA.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using GtavxrSuite;

class TestPortSession {
    const string Rider = "GtavxrPsvr2Crouch.dll";
    const string Bridge = "gtavxr_native_openxr.dll";
    const string Trainer = "gtavxr_trainer.dll";
    static void Check(bool value, string message) { if (!value) throw new Exception(message); }
    static object Call(PlaySession session, string name, params object[] args) {
        try { return typeof(PlaySession).GetMethod(name, BindingFlags.NonPublic | BindingFlags.Instance).Invoke(session,args); }
        catch (TargetInvocationException e) { throw e.InnerException; }
    }
    static void Main(string[] args) {
        var env = Env.ForFixture(args[0]);
        var blobs = new Blobs(env);
        var session = new PlaySession(env);
        var version = new VersionManifest { id="gtavxr-1-0-5", embedded_release=true, script_host="switch",
            script_host_arg="-gtavxrScriptHost", runtime=new List<FileRef>(), files=new List<FileRef>(),
            neural=new NeuralContract(), launch=new LaunchContract {exe="Fixture.exe",args=new List<string>()} };
        var assembly = typeof(PlaySession).Assembly;
        var stock = Path.Combine(env.DataRoot,"runtime",version.id);
        using (var stream=assembly.GetManifestResourceStream("GtavxrSuite.Distribution.Bundle"))
        using (var bundle=new ZipArchive(stream)) {
            foreach (var entry in bundle.Entries.Where(e=>e.FullName.EndsWith(".dll") || e.FullName.StartsWith("scripthost/"))) {
                if (entry.Name=="") continue;
                var dest=Path.Combine(stock,entry.FullName);
                Directory.CreateDirectory(Path.GetDirectoryName(dest));
                entry.ExtractToFile(dest);
                version.runtime.Add(blobs.PutFile(dest,entry.FullName));
            }
        }
        var profile=new Profile { id="rider-test", mods=new List<string>() };
        var lib=new Library(env);
        lib.SaveProfile(profile);
        string retail=Path.Combine(env.GameDir,"scripts");
        Directory.CreateDirectory(retail);
        File.WriteAllText(Path.Combine(retail,"retail.txt"),"original");
        var existing=blobs.PutFile(Path.Combine(retail,"retail.txt"),Rider);
        foreach (bool legacy in new[]{false,true}) {
            var mods=new List<ModManifest>();
            if(legacy) mods.Add(new ModManifest { name="Old rider", kind="script", script_files=new List<FileRef>{existing} });
            var r=new SessionRecord { id=Ids.New(), script_host=true, session_mode="suite",settings_mode="suite",runtime_name="SteamVR", dlss_dir=env.Dir("dlss") };
            r.vr_settings=Path.Combine(env.Dir("sessions/"+r.id),"vr-settings.ini");
            File.WriteAllText(r.vr_settings,"[Graphics]\r\nupscale=1");
            Call(session,"StageScripts",r,profile,version,mods);
            Check(r.scripts_placed.Count==1 && SafeFs.Hash(Path.Combine(retail,Rider))=="E2C3DD7593E6E287195781CD213216771D23A64012763B02A2E31E53AFDBA08F","rider staging");
            ProcessStartInfo launch=null;
            session.Starter=info=>{launch=info;throw new OperationCanceledException("captured");};
            try { Call(session,"Launch",r,profile,version,mods,null); } catch(OperationCanceledException) {}
            Check(launch!=null && launch.Arguments.Contains("-gtavxrScriptHost"),"script host argument");
            var vars=launch.EnvironmentVariables;
            Check(vars["GTAVXR_SCRIPTS_PATH"]==r.scripts_host && File.Exists(Path.Combine(r.scripts_host,"ScriptHookVDotNet3.dll")),"script host session");
            Check(vars["GTAVXR_DLSS_DIR"]==r.dlss_dir && vars["CHEEKY_OPENXR_LAYER_DISABLE"]=="1","launch environment");
            string bridge=vars["GTAVXR_BRIDGE_PATH"], folder=Path.GetDirectoryName(bridge);
            Check(SafeFs.Hash(bridge)=="B238E4487F77C5D0A280CCBF8277FD5485264FE2B904CBA36AEE310240F97F96","bridge");
            Check(SafeFs.Hash(Path.Combine(folder,Trainer))=="87F19F826DD2083925C6314DAFC013CEC760AAA09CD7C218626F7D38C77E4D3B","trainer");
            Check(File.Exists(vars["GTAVXR_LOADER_PATH"]) && File.Exists(Path.Combine(folder,"GTAVXRHost.dll")),"runtime companions");
            Check(SafeFs.Hash(Path.Combine(stock,Bridge))=="72BE2E090D0423D2EB446F38868E71A395BB164EEA87F9D75CC4EA15DA0A7517","stock bridge");
            Check(SafeFs.Hash(Path.Combine(stock,Trainer))=="DDB783DD8ECA25E23D440EA9419B4A82377150BA92F2FCA78B95625E6DA71483","stock trainer");
            Call(session,"CaptureScripts",r,profile);
            Call(session,"ScriptsOut",r);
            Check(!File.Exists(Path.Combine(lib.ScriptsDir(profile.id),Rider)) && !File.Exists(Path.Combine(retail,Rider)) && File.ReadAllText(Path.Combine(retail,"retail.txt"))=="original","scripts cleanup");
            Check(lib.Mods().Count==0 && lib.Profile(profile.id).mods.Count==0,"profile mod list");
        }
        Console.WriteLine("PASS port session staging, launch contract, existing rider deduplication, graphics and stock runtime preservation, and scripts cleanup");
    }
}
