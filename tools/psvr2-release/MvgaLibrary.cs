using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.IO.Compression;
using System.Security.Cryptography;
using System.Reflection;
using System.Text;
using System.Text.RegularExpressions;
using System.Xml;
using GtavxrSuite;
using GtavxrSuite.Content;

// Reuse the published launcher's location resolver, card importer, locks and
// verified blob store. All game content stays on the player's machine.
internal sealed class MvgaLibrary {
    const string Version="gtavxr-1-0-5";
#if VISUALV
    const string Card="visualv-1-630-original";
#else
    const string Card="mvga-2-65-vr";
    const string Original="5ED85D065A68584353C3E42F1DC67928584CBEA22A822E45EAE57FD24B0A8C0C";
    const string Prefix="gtavxr_mvga147/common/data/";
    static readonly string[] Members={"hbaosettings.xml","visualsettings.dat","timecycle/timecycle_mods_1.xml"};
    static readonly string[] Inputs={
        "2A52B04652DC0F49AE6694DD3C9EDF6E94DC8779302BF60ABA748BCA086356FF",
        "8CEE86C3092D7A486EC22B72B09F60ED30C5D54E6F727D0153F77611A17AF76B",
        "C4562078B4F796A41648422840A47FDFA76E00442977CC232B217BCAA35971FE"};
    static readonly UTF8Encoding Utf8=new UTF8Encoding(false,true);
#endif
    readonly Env env;
    readonly Library library;
    readonly string index;
    readonly bool automatic;
    public string Root {get{return env.DataRoot;}}
    public string Game {get{return env.GameDir;}}
    public bool Installed {get{return library.Mod(Card)!=null;}}
    public bool Overlay {get{return File.Exists(index);}}
    public readonly string Selected;
    public readonly List<KeyValuePair<string,string>> Profiles;
#if !VISUALV
    // Allow repacks only when the exact supported OIV is present once. Keep
    // the file open through ImportArchive so it cannot be replaced between checks.
    static bool CompatibleZip(FileStream stream){
        if(stream.Length>256L*1024*1024)return false;
        using(var sha=SHA256.Create()){
            if(BitConverter.ToString(sha.ComputeHash(stream)).Replace("-","")==Original)return true;
            stream.Position=0;
            try{
                using(var archive=new ZipArchive(stream,ZipArchiveMode.Read,true)){
                    if(archive.Entries.Count>4096)return false;
                    var files=archive.Entries.Where(x=>String.Equals(x.Name,"MAKE VISUALS GREAT AGAIN - 2.65.oiv",StringComparison.OrdinalIgnoreCase)).ToList();
                    if(files.Count!=1 || files[0].Length!=34808933)return false;
                    using(var member=files[0].Open()){
                        var bytes=new byte[34808933];
                        for(int i=0;i<bytes.Length;){
                            int n=member.Read(bytes,i,bytes.Length-i);
                            if(n==0)return false;
                            i+=n;
                        }
                        return member.ReadByte()==-1 && MvgaSetup.Hash(bytes)=="BDC384023637B6A1B8F855DD357409C255196EAA7E1D65919B5B3595D547438D";
                    }
                }
            }catch(InvalidDataException){return false;}
        }
    }
#endif
    static string ActiveRoot(){
        var t=MvgaSetup.Engine.GetType("GtavxrSuite.DataLocation",true);
        const BindingFlags flags=BindingFlags.Instance|BindingFlags.Public|BindingFlags.NonPublic;
        var resolver=Activator.CreateInstance(t,flags,null,new object[]{Env.DefaultDataRoot()},null);
        return (string)t.GetMethod("Resolve",flags).Invoke(resolver,null);
    }
    public MvgaLibrary(string root){
        if(typeof(Env).Assembly!=MvgaSetup.Engine)throw new IOException("A second launcher conflicts with the selected one. Move setup to Downloads and reopen it.");
        automatic=root==null;
        root=SafeFs.Root(root??ActiveRoot());
        if(!File.Exists(SafeFs.Under(root,"settings.json")))throw new IOException("Open GTAVXR first, finish Legacy setup and create a profile. No Suite settings were found in "+root);
        env=Env.Product(root);
        library=new Library(env);
        index=SafeFs.Under(root,"mvga-graphics-v1.json");
        var version=library.Version(Version);
        if(version==null || version.mvga!="switch")throw new IOException("Finish installing GTAVXR 1.0.5 in Suite before adding graphics packs.");
        Selected=env.LoadSettings().selected_profile;
        Profiles=library.Profiles().Where(p=>p.version==Version).Select(p=>new KeyValuePair<string,string>(p.id,p.name)).ToList();
        if(Profiles.Count==0)throw new IOException("Create a GTAVXR 1.0.5 profile in Suite first.");
    }
#if VISUALV
    public bool Enabled(string id){
        var profile=library.Profile(id);
        return profile!=null && profile.mods!=null && profile.mods.Contains(Card);
    }
    public string Description(string id){
        var mod=library.Mod(Card);
        return mod==null ? "VisualV has not been imported." : mod.name+"  |  "+(Enabled(id)?"Enabled":"Off");
    }
    void InstallVisual(Profile profile,string archive){
        var mod=library.Mod(Card);
        if(mod==null || !String.IsNullOrWhiteSpace(archive)){
            if(!File.Exists(archive))throw new IOException(MvgaSetup.SelectFile);
            SafeFs.NoLinks(archive);
            // Use only the fork's graphics importer. Never fall through to other mod types.
            var type=MvgaSetup.Engine.GetType("GtavxrSuite.Psvr2Release",true);
            var import=type.GetMethod("ImportNativeGraphics",BindingFlags.NonPublic|BindingFlags.Static);
            using(var stream=File.OpenRead(archive)){
                if(archive.EndsWith(".zip",StringComparison.OrdinalIgnoreCase)){
                    if(stream.Length<22 || stream.Length>256L*1024*1024)throw new IOException(MvgaSetup.SelectFile);
                    using(var zip=new ZipArchive(stream,ZipArchiveMode.Read,true)){
                        var manifest=zip.GetEntry("gtavxr-native-graphics.json");
                        if(manifest==null || manifest.Length>1024*1024 || (zip.Entries.Count!=32 && zip.Entries.Count!=56) ||
                           zip.Entries.Count(e=>e.FullName==manifest.FullName)!=1)throw new IOException(MvgaSetup.SelectFile);
                        using(var reader=new StreamReader(manifest.Open())){
                            var pack=new System.Web.Script.Serialization.JavaScriptSerializer().Deserialize<Dictionary<string,object>>(reader.ReadToEnd());
                            if(pack==null || !pack.ContainsKey("schema") || !pack.ContainsKey("id") ||
                               (pack["schema"] as string)!=(zip.Entries.Count==56?"gtavxr-native-graphics-v3":"gtavxr-native-graphics-v2") ||
                               (pack["id"] as string)!=Card)
                                throw new IOException(MvgaSetup.SelectFile);
                        }
                    }
                }else if(!archive.EndsWith(".oiv",StringComparison.OrdinalIgnoreCase))throw new IOException(MvgaSetup.SelectFile);
                mod=(ModManifest)import.Invoke(null,new object[]{env,archive});
            }
        }
        if(mod==null || mod.id!=Card || mod.kind!="visualv-native" || !mod.loadable || !mod.WorksWith(library.Version(Version)))
            throw new IOException("Expected VisualV 1.0.630. "+MvgaSetup.SelectFile);
        // Verify the same 31 or 55 entries and supported runtime that Suite will check at launch.
        var verify=MvgaSetup.Engine.GetType("GtavxrSuite.Psvr2Release",true).GetMethod("SessionSwaps",BindingFlags.NonPublic|BindingFlags.Static);
        verify.Invoke(null,new object[]{library.Version(Version),new List<ModManifest>{mod},new Blobs(env),env});
        Idle(env);
        if(profile.mods==null)profile.mods=new List<string>();
        profile.mods.RemoveAll(id=>id=="mvga-2-65-vr"||id=="visualv-1-630-vr");
        if(!profile.mods.Contains(Card))profile.mods.Add(Card);
        library.SaveProfile(profile);
    }
#else
    public string Description(string id){
        var p=library.Profile(id);
        return "MVGA in this profile: "+(!Installed?"not imported":p!=null&&p.mods!=null&&p.mods.Contains(Card)?"enabled":"off")+
            "     |     VR lighting: "+(Overlay?"configured":"off");
    }
#endif
    static void Idle(Env env){
        foreach(var app in Process.GetProcessesByName("GTAVXR")){
            using(app){
                if(!app.HasExited && app.Threads.Count>0)
                    throw new IOException("Close GTAVXR Suite (PID "+app.Id+") and try again.");
            }
        }
        if(new PlaySession(env).GameRunning())
            throw new IOException("Close GTA and try again. Checked "+String.Join(", ",env.GameProcessNames)+".");
        if(new GameLayer(env).Pending || new PlaySession(env).Unfinished().Count!=0)
            throw new IOException("Open GTAVXR Suite and finish session recovery first.");
    }
    public string Perform(string mode,string id,string archive){
        if(mode=="status")return Root+"\n"+Game+"\n"+Description(id);
        using(GameScope.Acquire(Root)){
            if(automatic&&!String.Equals(ActiveRoot(),Root,StringComparison.OrdinalIgnoreCase))
                throw new IOException("The Suite library changed. Reopen this installer.");
            Idle(env);
#if !VISUALV
            if(mode=="restore"){
                if(Overlay)SafeFs.DeleteName(index);
                return "Original lighting restored. Your MVGA card and profile selections are unchanged.";
            }
#endif
            if(!Profiles.Any(p=>p.Key==id))throw new IOException("Choose a 1.0.5 profile.");
            var profile=library.Profile(id);
            if(profile==null||profile.version!=Version||profile.id!=id)throw new IOException("The selected profile changed. Reopen setup.");
#if VISUALV
            if(mode=="restore"){
                if(profile.mods!=null && profile.mods.Remove(Card))library.SaveProfile(profile);
                return "VisualV disabled for "+profile.name+". Other mods remain as selected.";
            }
#endif
            if(!Directory.Exists(Game)||!File.Exists(Path.Combine(Game,"update","update.rpf")))
                throw new IOException("Select your GTA V Legacy installation in Suite first. Could not find update.rpf in "+Game);
            using(GameScope.Acquire(Game)){
                if(!String.Equals(env.LoadSettings().game_dir,Game,StringComparison.OrdinalIgnoreCase))
                    throw new IOException("The game folder changed. Reopen setup.");
#if VISUALV
                InstallVisual(profile,archive);
                return library.Mod(Card).name+" enabled for "+profile.name+". Open GTAVXR and play this profile.";
#else
                var mod=library.Mod(Card);
                if(mod==null){
                    if(library.Mods().Any(m=>m.family=="mvga")||File.Exists(SafeFs.Under(Root,"mods/"+Card+".json")))
                        throw new IOException("A different MVGA card is present. Review the existing card in Suite before importing.");
                    if(String.IsNullOrWhiteSpace(archive)||!File.Exists(archive)||!archive.EndsWith(".zip",StringComparison.OrdinalIgnoreCase))
                        throw new IOException("Choose Make Visuals Great Again - v2.65.zip. Keep the original ZIP intact. Do not select the OIV or the GTAVXR release.");
                    SafeFs.NoLinks(archive);
                    // Never pass unrelated archives to the generic mod importer.
                    using(var hold=File.OpenRead(archive)){
                        if(!CompatibleZip(hold))
                            throw new IOException("This archive does not contain the supported MVGA 2.65 package. Choose the original Make Visuals Great Again - v2.65.zip, not the GTAVXR ZIP.");
                        mod=new Importers(env).ImportArchive(archive);
                    }
                }
                if(mod==null||mod.id!=Card||mod.kind!="mvga-native"||!mod.loadable||mod.files==null||mod.files.Count!=31)
                    throw new IOException("Expected the native MVGA 2.65 card. Check Mods in GTAVXR.");
                var blobs=new Blobs(env);
                foreach(var file in mod.files)blobs.Verify(file.sha256,file.bytes);
                var overlay=Prepare(blobs,mod);
                Idle(env);
                bool enable=profile.mods==null||!profile.mods.Contains(Card);
                var prior=Overlay?File.ReadAllBytes(index):null;
                try{
                    Json.Atomic(index,overlay);
                    var saved=Json.Read<FileRef[]>(index);
                    if(saved.Length!=3||saved.Where((f,i)=>f.path!=overlay[i].path||f.bytes!=overlay[i].bytes||f.sha256!=overlay[i].sha256).Any())
                        throw new IOException("Could not verify lighting settings.");
                    bool removed=profile.mods!=null && profile.mods.RemoveAll(id2=>id2=="visualv-1-630-original"||id2=="visualv-1-630-vr")>0;
                    if(enable || removed){
                        if(profile.mods==null)profile.mods=new List<string>();
                        if(enable)profile.mods.Add(Card);
                        library.SaveProfile(profile);
                    }
                }catch{
                    if(prior==null){if(Overlay)SafeFs.DeleteName(index);}
                    else if(Overlay){
                        var tmp=index+"."+Guid.NewGuid().ToString("N")+".tmp";
                        try{File.WriteAllBytes(tmp,prior);File.Replace(tmp,index,null);}
                        finally{File.Delete(tmp);}
                    }
                    throw;
                }
                return "MVGA enabled for "+profile.name+". VR lighting verified.\n\nOpen GTAVXR and play that profile. To turn off the entire mod, clear Make Visuals Great Again in its Mods tab.";
#endif
            }
        }
    }
#if !VISUALV
    FileRef[] Prepare(Blobs blobs,ModManifest mod){
        var rpf=RpfArchive.Open(Path.Combine(Game,"update","update.rpf"),GtaKeys.Load(Game));
        var output=new FileRef[Members.Length];
        for(int i=0;i<Members.Length;++i){
            var source=mod.files.SingleOrDefault(f=>f.path==Prefix+Members[i]);
            if(source==null||source.sha256!=Inputs[i])throw new InvalidDataException("Unexpected MVGA input for "+Members[i]);
            if(i==2){output[i]=source;continue;}
            var entry=rpf.Find("common/data/"+Members[i]);
            if(entry==null)throw new IOException("GTA update is missing "+Members[i]);
            var text=Utf8.GetString(rpf.Extract(entry));
            if(i==1)text=Merge(text,File.ReadAllText(blobs.PathOf(source.sha256),Utf8));
            int remaining=checked((int)source.bytes)-Utf8.GetByteCount(text);
            if(remaining<0)throw new InvalidDataException("Lighting data exceeds the GTAVXR resource size for "+Members[i]);
            text+=new string(' ',remaining);
            if(i==0){
                using(var reader=XmlReader.Create(new StringReader(text),new XmlReaderSettings{DtdProcessing=DtdProcessing.Prohibit,XmlResolver=null}))
                    while(reader.Read()){}
            }
            string tmp=Path.Combine(env.Dir("scratch"),"lighting-"+Guid.NewGuid().ToString("N")+".tmp");
            try{
                File.WriteAllText(tmp,text,Utf8);
                var replacement=blobs.PutFile(tmp,source.path);
                blobs.Verify(replacement.sha256,source.bytes);
                output[i]=replacement;
            }finally{File.Delete(tmp);}
        }
        return output;
    }
    static string Key(string line){
        var m=Regex.Match(line,@"^\s*([\w.]+)\s+([-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?)(?:\s|$)");
        return m.Success?m.Groups[1].Value:null;
    }
    static string Merge(string stock,string mvga){
        var retail=new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
        var seen=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        var keys=new HashSet<string>(new[]{"car.defaultlight.day.emissive.on","car.defaultlight.night.emissive.on","car.dashlight.intensity"},StringComparer.OrdinalIgnoreCase);
        var lines=Regex.Split(stock,@"\r?\n");
        foreach(var line in lines){var key=Key(line);if(key!=null)retail[key]=line;}
        foreach(var key in keys)if(!retail.ContainsKey(key))throw new InvalidDataException("Missing retail lighting field "+key);
        var result=new List<string>();
        foreach(var line in Regex.Split(mvga,@"\r?\n")){
            var key=Key(line);if(key!=null)seen.Add(key);
            result.Add(keys.Contains(key)?retail[key]:line);
        }
        foreach(var line in lines){var key=Key(line);if(key!=null&&!seen.Contains(key))result.Add(line);}
        string text=String.Join("\r\n",result);
        if(Utf8.GetByteCount(text)>43930){
            text=Regex.Replace(text,@"(?m)[ \t]+(?=\r?$)","");
            text=Regex.Replace(text,@"(?m)^([ \t]*[\w.]+)[ \t]+(?=[-+.0-9])","$1\t");
        }
        return text;
    }
#endif
}
