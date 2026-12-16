// Build beside the candidate GTAVXR.exe with .NET Framework csc, referencing
// GTAVXR.exe, System.IO.Compression.dll and System.IO.Compression.FileSystem.dll.
// Arguments are a fresh fixture directory and a locally exported native VisualV ZIP.
using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using GtavxrSuite;

class TestVisualvImport {
    static void Check(bool ok, string message) { if(!ok) throw new Exception(message); }
    static void Select(PlaySession session, Profile profile, VersionManifest version, List<ModManifest> mods) {
        try {
            typeof(PlaySession).GetMethod("BuildSelection", BindingFlags.NonPublic | BindingFlags.Instance)
                .Invoke(session, new object[]{profile, version, mods, null});
        } catch(TargetInvocationException e) { throw e.InnerException; }
    }
    static void Main(string[] args) {
        if(args.Length!=2 || Directory.Exists(args[0]) || !File.Exists(args[1]))
            throw new ArgumentException("Expected a fresh directory and native VisualV ZIP");
        var env=Env.ForFixture(args[0]);
        var lib=new Library(env);
        var session=new PlaySession(env);
        var importer=new Importers(env);
        var version=new VersionManifest { id="gtavxr-1-0-5", embedded_release=true, script_host="switch",
            mvga="switch", files=new List<FileRef>(), launch=new LaunchContract {args=new List<string>()} };
        var card=importer.ImportArchive(args[1]);
        Check(card.id=="visualv-1-630-vr" && card.kind=="mvga-native" && card.family=="visualv" &&
              card.WorksWith(version) && card.args.Single()=="-gtavxrMvga" && card.files.Count==31, "native card");
        Check(importer.ImportArchive(args[1]).added_utc==card.added_utc && lib.Mods().Count==1, "duplicate import");
        var profile=new Profile { mods=new List<string>{card.id} };
        var mods=session.ActiveMods(profile,version);
        Check(mods.Single().id==card.id, "card unavailable");
        // A stale MVGA overlay must never be parsed or applied to VisualV.
        File.WriteAllText(Path.Combine(env.DataRoot,"mvga-graphics-v1.json"),"invalid");
        Select(session,profile,version,mods);
        var layer=new GameLayer(env);
        layer.Apply(version,mods,null,false);
        Check(layer.Verify().Count==0 && layer.State().files.Count==31, "fixture verification");
        foreach(var f in card.files) {
            string dst=SafeFs.Under(env.GameDir,f.path);
            Check(f.path.StartsWith("gtavxr_mvga147/") && new FileInfo(dst).Length==f.bytes && SafeFs.Hash(dst)==f.sha256, f.path);
        }
        layer.Apply(version,new List<ModManifest>(),null,false);
        Check(card.files.All(f=>!File.Exists(SafeFs.Under(env.GameDir,f.path))), "removal");
        Console.WriteLine("PASS Add mod, repeat import, active profile, native argument, 31 staged files, MVGA isolation and removal");
        mods.Add(new ModManifest { id="mvga-2-65-vr",kind="mvga-native" });
        try { Select(session,profile,version,mods); throw new Exception("two native packs accepted"); }
        catch(InvalidDataException e) { Check(e.Message.Contains("only one native graphics"),"conflict warning"); }
        string bad=Path.Combine(env.DataRoot,"bad.zip");
        File.Copy(args[1],bad);
        using(var z=ZipFile.Open(bad,ZipArchiveMode.Update))
        using(var s=z.GetEntry(card.files[0].path).Open()) {
            int b=s.ReadByte(); s.Position=0; s.WriteByte((byte)(b^1));
        }
        try { importer.ImportArchive(bad); throw new Exception("accepted corrupt native pack"); }
        catch(InvalidDataException e) { Check(e.Message.StartsWith("NATIVE_GRAPHICS_HASH"),"missing corruption error"); }
        Check(lib.Mods().Count==1 && lib.Mod(card.id).files.First().sha256==card.files.First().sha256, "card damaged");
        string other=Path.Combine(env.DataRoot,"other.zip");
        using(var z=ZipFile.Open(other,ZipArchiveMode.Create))
        using(var w=new StreamWriter(z.CreateEntry("notes.txt").Open())) w.WriteLine("Ordinary ZIP");
        Check(importer.ImportArchive(other).kind=="archive", "ordinary ZIP route");
        Console.WriteLine("PASS conflict guard, corrupt payload rejection, original card intact, ordinary ZIP fallback");
    }
}
