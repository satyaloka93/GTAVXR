// Run against the reconstructed launcher. The process starter captures the contract and never starts GTA.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Security.Cryptography;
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
    static void CheckMvgaSizes(Env env, Blobs blobs, PlaySession session, VersionManifest version) {
        string[] names={"hbaosettings.xml","visualsettings.dat","timecycle/timecycle_mods_1.xml"};
        string[] hashes={"2A52B04652DC0F49AE6694DD3C9EDF6E94DC8779302BF60ABA748BCA086356FF",
            "8CEE86C3092D7A486EC22B72B09F60ED30C5D54E6F727D0153F77611A17AF76B",
            "C4562078B4F796A41648422840A47FDFA76E00442977CC232B217BCAA35971FE"};
        int[] sizes={628,43930,411818};
        var originals=new List<FileRef>();
        string input=Path.Combine(env.DataRoot,"sample-data");
        var index=Path.Combine(env.DataRoot,"mvga-graphics-v1.json");
        for(int i=0;i<names.Length;++i)originals.Add(new FileRef { path="gtavxr_mvga147/common/data/"+names[i],sha256=hashes[i],bytes=sizes[i] });
        foreach(bool incompatible in new[]{true,false}){
            var refs=new List<FileRef>();
            for(int i=0;i<sizes.Length;++i){
                File.WriteAllBytes(input,new byte[sizes[i]+(incompatible&&i==2 ? 1 : 0)]);
                refs.Add(blobs.PutFile(input,originals[i].path));
            }
            Json.Atomic(index,refs);
            var mod=new ModManifest { id="mvga-2-65-vr",kind="mvga-native",files=originals };
            Call(session,"BuildSelection",new Profile(),version,new List<ModManifest>{mod},null);
            Check(mod.files.Select(f=>f.sha256).SequenceEqual((incompatible?originals:refs).Select(f=>f.sha256)),"MVGA selection must respect all native spans");
        }
        File.Delete(index);
        Console.WriteLine("PASS native MVGA sizes and all-or-nothing fallback");
    }
    static void Main(string[] args) {
        var env = Env.ForFixture(args[0]);
        var blobs = new Blobs(env);
        var session = new PlaySession(env);
        var version = new VersionManifest { id="gtavxr-1-0-5", embedded_release=true, script_host="switch",
            script_host_arg="-gtavxrScriptHost", runtime=new List<FileRef>(), files=new List<FileRef>(),
            neural=new NeuralContract(), launch=new LaunchContract {exe="Fixture.exe",args=new List<string>()} };
        CheckMvgaSizes(env,blobs,session,version);
        var assembly = typeof(PlaySession).Assembly;
        string expectedRider;
        using (var stream=assembly.GetManifestResourceStream("GtavxrSuite.Psvr2."+Rider))
        using (var sha=SHA256.Create()) {
            Check(stream!=null,"embedded rider");
            expectedRider=BitConverter.ToString(sha.ComputeHash(stream)).Replace("-","");
        }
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
        // The existing installation already has a fork runtime from an earlier drive.
        // Seed the fixture with a different, valid bridge in that same cache location.
        var cached = Path.Combine(Path.GetDirectoryName(stock),"psvr2-1.0.5-fork-bike-aim");
        Directory.CreateDirectory(cached);
        File.Copy(Path.Combine(stock,Bridge),Path.Combine(cached,Bridge));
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
            string settings="[VR]\r\nbutton_map_foot165="+(legacy ? "82" : "0")+"\r\n[Graphics]\r\nupscale=1";
            File.WriteAllText(r.vr_settings,settings);
            Call(session,"StageScripts",r,profile,version,mods);
            Check(r.scripts_placed.Count==1 && SafeFs.Hash(Path.Combine(retail,Rider))==expectedRider,"rider staging");
            ProcessStartInfo launch=null;
            session.Starter=info=>{launch=info;throw new OperationCanceledException("captured");};
            try { Call(session,"Launch",r,profile,version,mods,null); } catch(OperationCanceledException) {}
            Check(File.ReadAllText(r.vr_settings)==settings && !File.Exists(r.vr_settings+".fork-jump"),"launch replaced menu confirm or custom binding");
            // A previous launcher could leave its temporary override in a session awaiting recovery.
            if(legacy){
                File.WriteAllText(r.vr_settings+".fork-jump","");
                File.WriteAllText(r.vr_settings,VrIni.Set(settings,"button_map_foot165","83"));
                Call(session,"Capture",r,null);
                Check(VrIni.Get(File.ReadAllText(Path.Combine(Path.GetDirectoryName(r.vr_settings),"recovered-profile","vr-settings.ini")),"button_map_foot165")=="80","old session recovery lost another binding");
            }
            Check(launch!=null && launch.Arguments.Contains("-gtavxrScriptHost"),"script host argument");
            var vars=launch.EnvironmentVariables;
            Check(vars["GTAVXR_SCRIPTS_PATH"]==r.scripts_host && File.Exists(Path.Combine(r.scripts_host,"ScriptHookVDotNet3.dll")),"script host session");
            Check(vars["GTAVXR_DLSS_DIR"]==r.dlss_dir && vars["CHEEKY_OPENXR_LAYER_DISABLE"]=="1","launch environment");
            string bridge=vars["GTAVXR_BRIDGE_PATH"], folder=Path.GetDirectoryName(bridge);
            Check(SafeFs.Hash(bridge)=="D25C3A7F8BED833F666E696A328D0B94551E5A7CA4148E0E5677B23F168AC6D7","bridge");
            Check(SafeFs.Hash(Path.Combine(folder,Trainer))=="25A3DADF0BB524DF7353F3F1FFB4E93AB8947477438CBC74DFBBF7B546491B8F","trainer");
            Check(File.Exists(vars["GTAVXR_LOADER_PATH"]) && File.Exists(Path.Combine(folder,"GTAVXRHost.dll")),"runtime companions");
            Check(SafeFs.Hash(Path.Combine(stock,Bridge))=="72BE2E090D0423D2EB446F38868E71A395BB164EEA87F9D75CC4EA15DA0A7517","stock bridge");
            Check(SafeFs.Hash(Path.Combine(stock,Trainer))=="DDB783DD8ECA25E23D440EA9419B4A82377150BA92F2FCA78B95625E6DA71483","stock trainer");
            Call(session,"CaptureScripts",r,profile);
            Call(session,"ScriptsOut",r);
            Check(!File.Exists(Path.Combine(lib.ScriptsDir(profile.id),Rider)) && !File.Exists(Path.Combine(retail,Rider)) && File.ReadAllText(Path.Combine(retail,"retail.txt"))=="original","scripts cleanup");
            Check(lib.Mods().Count==0 && lib.Profile(profile.id).mods.Count==0,"profile mod list");
        }
        var oldRider=new ModManifest {id="legacy-crouch",kind="script",loadable=true,script_api="v3",script_files=new List<FileRef>{existing}};
        lib.SaveMod(oldRider);profile.mods.Add(oldRider.id);lib.SaveProfile(profile);
        var diagnostics=new List<string>();var omitted=new List<string>();
        var active=(List<ModManifest>)Call(session,"CompatibleMods",profile,version,new PlayOptions(),diagnostics,omitted);
        Check(active.Count==0 && diagnostics.Count==0 && omitted.Count==0 && lib.Profile(profile.id).mods.Contains(oldRider.id),"duplicate legacy rider preflight");
        oldRider.script_files.Add(existing);lib.SaveMod(oldRider);
        Call(session,"CompatibleMods",profile,version,new PlayOptions(),diagnostics,omitted);
        Check(omitted.Contains(oldRider.id) && diagnostics.Count!=0,"mixed script package escaped compatibility checks");
        Console.WriteLine("PASS legacy crouch selection and mixed package preflight");
        Console.WriteLine("PASS port session staging, launch contract, existing rider deduplication, graphics and stock runtime preservation, and scripts cleanup");
    }
}
