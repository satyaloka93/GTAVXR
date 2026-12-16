using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;
using System.Xml;
using GtavxrSuite;
using GtavxrSuite.Content;

// --oiv VisualV.oiv --export ZIP uses the fork's v2 builder and needs no MVGA card.
// --pack ZIP imports an original-texture ZIP and selects it in the chosen profile.
// The legacy v1 commands below are retained for the hybrid pack.
// VisualV 1.0.630 as a native card for the GTAVXR 1.0.5 runtime. The runtime mounts gtavxr_mvga147/ (switched on by
// -gtavxrMvga) with 31 fixed files and rejects any file whose length differs from its table, so VisualV's own files are
// fitted to those exact lengths. VisualV replaces the same files MVGA does; a profile uses one or the other.
//   VisualV:  hbaosettings.xml, visualsettings.dat, 12 weather timecycles, levels/gta5/weather.xml, and timecycle_mods_1.xml
//             (MVGA's modifier selection taken from VisualV's definitions, then more VisualV modifiers while they fit).
//   Retail:   the seven rain / thunder particle files (VisualV leaves them stock), read from the player's own game.
//   MVGA:     the three texture dictionaries (no retail or VisualV texture fits those binary lengths).
//   Runtime:  the five GTAVXR AO / shadow shaders, the same files the MVGA card uses.
// XML is shrunk only by removing comments and insignificant whitespace; every fitted document is parsed and compared
// with its source element by element. Padding is a trailing comment or whitespace after the root element.
// Nothing in the game folder is written. Usage: VisualvSetup.exe --launcher GTAVXR.exe [--library DIR] [--profile ID]
//   --export ZIP   writes a native graphics pack (gtavxr-native-graphics.json + the 31 gtavxr_mvga147/ files) for the
//                  launcher's Add mod (requires the NativeGraphicsPack importer); the library is only read.
//   --install      builds or reuses the card in the library directly, enables it and turns MVGA off in that profile.
//   --status | --restore (turns the VisualV card off and MVGA back on in that profile).
static class VisualvSetup {
    public static Assembly Engine;
    static int Main(string[] args){
        string launcher=null,library=null,profile=null,mode="status",zip=null,oiv=null;
        try{
            for(int i=0;i<args.Length;++i){
                switch(args[i]){
                    case "--install":case "--status":case "--restore":mode=args[i].Substring(2);break;
                    case "--launcher":launcher=args[++i];break;
                    case "--library":library=Path.GetFullPath(args[++i]);break;
                    case "--profile":profile=args[++i];break;
                    case "--oiv":oiv=Path.GetFullPath(args[++i]);break;
                    case "--pack":mode="pack";zip=Path.GetFullPath(args[++i]);break;
                    case "--export":mode="export";zip=Path.GetFullPath(args[++i]);break;
                    default:throw new ArgumentException("Unknown argument "+args[i]);
                }
            }
            if(launcher==null)throw new ArgumentException("--launcher <GTAVXR.exe> is required.");
            Engine=Assembly.LoadFrom(Path.GetFullPath(launcher));
            AppDomain.CurrentDomain.AssemblyResolve+=(s,e)=>e.Name==Engine.FullName?Engine:null;
            if(oiv!=null){
                if(mode!="export")throw new ArgumentException("--oiv requires --export ZIP");
                var method=Engine.GetType("GtavxrSuite.Psvr2Release",true).GetMethod("ExportVisualv",BindingFlags.Static|BindingFlags.NonPublic);
                if(method==null)throw new InvalidOperationException("This launcher does not support the original VisualV textures.");
                method.Invoke(null,new object[]{Env.Product(library??VisualvLibrary.ActiveRoot()),oiv,zip});
                Console.WriteLine("VisualV original textures, local use only: "+zip);
            }else Console.WriteLine(Run(library,profile,mode,zip));
            return 0;
        }catch(Exception e){
            Console.Error.WriteLine("FAILED: "+(e is TargetInvocationException&&e.InnerException!=null?e.InnerException:e).Message);
            return 1;
        }
    }
    static string Run(string library,string profile,string mode,string zip){
        var lib=new VisualvLibrary(library);
        return mode=="export"?lib.Export(zip):lib.Perform(mode,profile,zip);
    }
}

internal sealed class VisualvLibrary {
    const string Original="visualv-1-630-original",Card="visualv-1-630-vr",MvgaCard="mvga-2-65-vr",Version="gtavxr-1-0-5",Slot="gtavxr_mvga147/";
    const string Credit=" VisualV 1.0.630 by _CP_ and robi29, fitted for the GTAVXR native mount ";
    // The VisualV 1.0.630 files used, as imported by Suite from the OIV (content/update.rpf/common/data/...).
    static readonly Dictionary<string,string> VisualV=new Dictionary<string,string>{
        {"hbaosettings.xml","4D81A35E3FB62D574A0BB64BA7BC3FA657FD6B914D3BC54E05902F9B1905BEDF"},
        {"visualsettings.dat","2D1EDD685D1B1DA04B345CC593EB50FC50F8631B25D26ECCB96B85489DAFB392"},
        {"timecycle/timecycle_mods_1.xml","A12F301E54441793525473BF81E85BCAD5C16131B13842FDAB5A2F6DD9913CDA"},
        {"levels/gta5/weather.xml","A7CBB61F648E4E178A2C6BA65AE300406F8C6FDB557192E8E84D66DABCED19B9"},
        {"timecycle/w_blizzard.xml","795259440862E8F8B6A91CC5BCF77D12AA51AF02282802E8FBDE43EAF1668C8F"},
        {"timecycle/w_clear.xml","E86F0A7AF1B9008C4583F63DAAD35A1F7FA54E2E7C0D9A78686BABC31F7000BC"},
        {"timecycle/w_clearing.xml","56C3825800415BA73765E5044DBCBDA1E20E3882A46838D53854BC9F7DCAC2D8"},
        {"timecycle/w_clouds.xml","2AAE112956A539FDDB70B0B608164749E752DC76767720E71B54BB8EA18A2707"},
        {"timecycle/w_extrasunny.xml","0B20D2B7D95D63FB01BAFAAA5487EC4B2BFEFB53EC9E6182CD22D1DE6F5CB3F0"},
        {"timecycle/w_foggy.xml","C0F373332AB8489D413FC94D7CD5902F20D643F3CC908EC74200BE80386F17FF"},
        {"timecycle/w_neutral.xml","89A0CDB00AEF6D91DDBC1C4DA3783A3B4EDA7F1BD469C98A6FA213D094C24086"},
        {"timecycle/w_overcast.xml","F64614DA9BE96A45BC2E75B952C8B039398B514B4C0CDC01FABF2D7EF52E87F0"},
        {"timecycle/w_rain.xml","FB199EAABE27C189242538FE711252B354D85D3E83E0CB50D19CDA00ADEDB665"},
        {"timecycle/w_smog.xml","86633682152FE49A5E88A66C709A75925463C43ADADECD821D3C34AA6EC24196"},
        {"timecycle/w_snow.xml","78994241656CC5BB92A7F7997FC93659C6457D924B49835E055B22804BF03798"},
        {"timecycle/w_thunder.xml","916C53AAB63AA4C75A1B10012BCF0A6BFB3E7DAD4107A2FC412874588E854BE1"}};
    static readonly UTF8Encoding Utf8=new UTF8Encoding(false,true);
    sealed class Job { public string path {get;set;} public int bytes {get;set;} public string sha256 {get;set;} public string base_path {get;set;} }
    sealed class Recipe { public List<Job> jobs {get;set;} }

    readonly Env env;readonly Library library;readonly string selected;
    readonly List<string> notes=new List<string>();
    string Root {get{return env.DataRoot;}}
    string Game {get{return env.GameDir;}}

    internal static string ActiveRoot(){
        var t=VisualvSetup.Engine.GetType("GtavxrSuite.DataLocation",true);
        const BindingFlags flags=BindingFlags.Instance|BindingFlags.Public|BindingFlags.NonPublic;
        var resolver=Activator.CreateInstance(t,flags,null,new object[]{Env.DefaultDataRoot()},null);
        return (string)t.GetMethod("Resolve",flags).Invoke(resolver,null);
    }
    public VisualvLibrary(string root){
        root=SafeFs.Root(root??ActiveRoot());
        if(!File.Exists(SafeFs.Under(root,"settings.json")))throw new IOException("No Suite settings in "+root+". Open GTAVXR first.");
        env=Env.Product(root);library=new Library(env);
        var version=library.Version(Version);
        if(version==null||version.mvga!="switch")throw new IOException("GTAVXR 1.0.5 with the native graphics mount is not installed in this library.");
        selected=env.LoadSettings().selected_profile;
    }
    static void Idle(Env env){
        if(Process.GetProcessesByName("GTAVXR").Length!=0||new PlaySession(env).GameRunning())
            throw new IOException("Close GTA and GTAVXR Suite, then try again.");
        if(new GameLayer(env).Pending||new PlaySession(env).Unfinished().Count!=0)
            throw new IOException("Open GTAVXR Suite and finish session recovery first.");
    }
    static string Hash(byte[] data){using(var sha=SHA256.Create())return BitConverter.ToString(sha.ComputeHash(data)).Replace("-","");}

    public string Perform(string mode,string profileId,string zip){
        var p=library.Profile(profileId??selected);
        if(p==null||p.version!=Version)throw new IOException("Choose a GTAVXR 1.0.5 profile with --profile.");
        Func<string> state=()=>{var q=library.Profile(p.id);var m=q.mods??new List<string>();
            return Root+"\nProfile "+q.name+" ("+q.id+")\nVisualV original textures: "+(m.Contains(Original)?"enabled":"off")+"\nVisualV hybrid: "+(library.Mod(Card)==null?"not built":m.Contains(Card)?"enabled":"built, off")+
                "\nMVGA: "+(library.Mod(MvgaCard)==null?"not imported":m.Contains(MvgaCard)?"enabled":"off");};
        if(mode=="status")return state();
        using(GameScope.Acquire(Root)){
            Idle(env);
            p=library.Profile(p.id);
            if(p==null||p.version!=Version)throw new IOException("Profile changed during setup.");
            if(mode=="pack"){
                using(GameScope.Acquire(Game)){
                    Idle(env);
                    var original=new Importers(env).ImportArchive(zip);
                    if(original.id!=Original || original.kind!="visualv-native" || !original.WorksWith(library.Version(Version)))
                        throw new IOException("Expected the original-texture VisualV pack and a compatible launcher.");
                    var enabled=p.mods??new List<string>();
                    enabled.RemoveAll(id=>{
                        var item=library.Mod(id);
                        return id==Card || id==Original || (item!=null && (item.kind=="mvga-native" ||
                            (item.kind=="content-source" && item.family=="content-src-visualv10630")));
                    });
                    enabled.Add(Original);
                    p.mods=enabled;
                    library.SaveProfile(p);
                    return state();
                }
            }
            if(mode=="restore"){
                var m=p.mods??new List<string>();
                m.Remove(Card);m.Remove(Original);
                if(library.Mod(MvgaCard)!=null&&!m.Contains(MvgaCard))m.Add(MvgaCard);
                p.mods=m;library.SaveProfile(p);
                return "VisualV native card turned off; MVGA restored in this profile.\n"+state();
            }
            ModManifest card;
            using(GameScope.Acquire(Game))card=Build();
            var mods=p.mods??new List<string>();
            var source=library.Mods().Where(x=>x.kind=="content-source"&&x.family=="content-src-visualv10630").Select(x=>x.id).ToList();
            foreach(var id in new[]{MvgaCard,Original}.Concat(source))if(mods.Remove(id))notes.Add("turned off "+id+" in this profile");
            if(!mods.Contains(Card))mods.Add(Card);
            p.mods=mods;library.SaveProfile(p);
            return string.Join("\n",notes)+"\n"+state();
        }
    }

    // The 31 slot files in recipe order: path and exact bytes.
    List<KeyValuePair<string,byte[]>> Assemble(){
        Recipe recipe;
        using(var r=VisualvSetup.Engine.GetManifestResourceStream("GtavxrSuite.mvga-native-2-65.json")){
            if(r==null)throw new IOException("This launcher has no native graphics recipe.");
            using(var reader=new StreamReader(r))recipe=new JavaScriptSerializer().Deserialize<Recipe>(reader.ReadToEnd());
        }
        if(recipe.jobs==null||recipe.jobs.Count!=31)throw new IOException("Unexpected native graphics slot table.");
        var mvga=library.Mod(MvgaCard);
        if(mvga==null||mvga.kind!="mvga-native"||mvga.files==null||mvga.files.Count!=31)
            throw new IOException("Import Make Visuals Great Again first: its three texture dictionaries fill slots no other file fits.");
        var visualv=library.Mods().FirstOrDefault(x=>x.kind=="content-source"&&x.family=="content-src-visualv10630");
        if(visualv==null)throw new IOException("Import VisualV 1.0.630 (the OIV ZIP) in Suite first.");
        var blobs=new Blobs(env);
        var game=new GameFiles(Game);
        var payload=new List<KeyValuePair<string,byte[]>>();
        foreach(var job in recipe.jobs){
            if(!job.path.StartsWith(Slot,StringComparison.Ordinal))throw new IOException("Unexpected slot "+job.path);
            string rel=job.path.Substring(Slot.Length);
            byte[] fitted;string from;
            if(job.base_path!=null||rel.StartsWith("platform/textures/",StringComparison.Ordinal)){
                var keep=mvga.files.Single(f=>f.path==job.path);   // runtime shaders and MVGA textures, unchanged
                if(keep.bytes!=job.bytes)throw new IOException("MVGA card does not match slot "+rel);
                blobs.Verify(keep.sha256,keep.bytes);
                fitted=File.ReadAllBytes(blobs.PathOf(keep.sha256));
                if(Hash(fitted)!=keep.sha256.ToUpperInvariant())throw new IOException("Library file changed: "+rel);
                from=job.base_path!=null?"runtime  ":"MVGA     ";
            }else{
                string data=rel.Substring("common/data/".Length);
                try{
                    if(VisualV.ContainsKey(data)){
                        var src=ReadVisualV(visualv,data);
                        fitted=data=="timecycle/timecycle_mods_1.xml"?Modifiers(src,mvga,blobs,job.bytes):data.EndsWith(".dat")?PadDat(src,job.bytes):FitXml(src,job.bytes);
                        from="VisualV  ";
                    }else{
                        string where;
                        var retail=game.BaseOf("update/update.rpf",rel,out where);
                        if(retail==null)throw new IOException("Could not read the retail "+rel+" from the game.");
                        fitted=FitXml(retail,job.bytes);from="retail   ";
                    }
                }catch(Exception e){throw new IOException(rel+": "+e.Message,e);}
            }
            if(fitted.Length!=job.bytes)throw new IOException("Internal length error for "+rel);
            notes.Add(from+rel+" "+fitted.Length+" bytes");
            payload.Add(new KeyValuePair<string,byte[]>(job.path,fitted));
        }
        return payload;
    }
    public const string PackManifest="gtavxr-native-graphics.json";
    public string Export(string zip){
        if(File.Exists(zip))throw new IOException(zip+" already exists.");
        List<KeyValuePair<string,byte[]>> payload;
        using(GameScope.Acquire(Game))payload=Assemble();
        var manifest=new Dictionary<string,object>{{"schema","gtavxr-native-graphics-v1"},{"id",Card},{"name","VisualV (VR native)"},
            {"version","1.0.630 · native mount"},{"family","visualv"},{"category","graphics"},
            {"files",payload.Select(f=>new Dictionary<string,object>{{"path",f.Key},{"sha256",Hash(f.Value)},{"bytes",f.Value.Length}}).ToList()}};
        string tmp=zip+"."+Guid.NewGuid().ToString("N")+".tmp";
        try{
            using(var file=new FileStream(tmp,FileMode.CreateNew))
            using(var archive=new ZipArchive(file,ZipArchiveMode.Create)){
                using(var w=new StreamWriter(archive.CreateEntry(PackManifest).Open(),Utf8))w.Write(new JavaScriptSerializer().Serialize(manifest));
                foreach(var f in payload)using(var o=archive.CreateEntry(f.Key,CompressionLevel.Optimal).Open())o.Write(f.Value,0,f.Value.Length);
            }
            File.Move(tmp,zip);
        }finally{if(File.Exists(tmp))File.Delete(tmp);}
        // Read it back: every entry present once with its recorded hash.
        using(var archive=ZipFile.OpenRead(zip)){
            if(archive.Entries.Count!=32)throw new IOException("Pack verification failed (entries).");
            foreach(var f in payload){
                var e=archive.Entries.Single(x=>x.FullName==f.Key);
                using(var i=e.Open())using(var m=new MemoryStream()){i.CopyTo(m);if(Hash(m.ToArray())!=Hash(f.Value))throw new IOException("Pack verification failed: "+f.Key);}
            }
        }
        return string.Join("\n",notes)+"\nWrote "+zip+" ("+new FileInfo(zip).Length+" bytes, 31 files + "+PackManifest+").";
    }

    ModManifest Build(){
        var payload=Assemble();
        var blobs=new Blobs(env);
        var files=new List<FileRef>();
        foreach(var f in payload){
            string tmp=SafeFs.Under(env.Dir("scratch"),"visualv-"+Guid.NewGuid().ToString("N")+".tmp");
            FileRef made;
            try{File.WriteAllBytes(tmp,f.Value);made=blobs.PutFile(tmp,f.Key);}finally{File.Delete(tmp);}
            blobs.Verify(made.sha256,made.bytes);
            files.Add(new FileRef{path=f.Key,sha256=made.sha256,bytes=made.bytes});
        }
        var existing=library.Mod(Card);
        if(existing!=null&&existing.files!=null&&existing.files.Count==31&&!existing.files.Where((f,i)=>f.sha256!=files[i].sha256||f.path!=files[i].path).Any()){
            notes.Insert(0,"Reused the existing VisualV native card.");return existing;
        }
        var card=new ModManifest{id=Card,name="VisualV (VR native)",version="1.0.630 · native mount",category="graphics",
            added_utc=DateTime.UtcNow.ToString("o"),loadable=true,kind="mvga-native",files=files,args=new List<string>{"-gtavxrMvga"},family="visualv"};
        Idle(env);
        library.SaveMod(card);
        var saved=library.Mod(Card);
        if(saved==null||saved.files.Count!=31||saved.files.Where((f,i)=>f.sha256!=files[i].sha256).Any())throw new IOException("Could not verify the saved card.");
        notes.Insert(0,"Built the VisualV native card ("+Card+").");
        return saved;
    }

    byte[] ReadVisualV(ModManifest source,string data){
        string member="content/update.rpf/common/data/"+data;
        var entry=source.files.SingleOrDefault(f=>f.path==member);
        if(entry==null||!String.Equals(entry.sha256,VisualV[data],StringComparison.OrdinalIgnoreCase))
            throw new IOException("VisualV "+data+" is not the supported 1.0.630 file.");
        var bytes=File.ReadAllBytes(SafeFs.Under(Root,"content-src/"+source.id+"/"+member));
        if(Hash(bytes)!=VisualV[data])throw new IOException("VisualV "+data+" changed on disk.");
        return bytes;
    }

    // ---- fitting
    static string Text(byte[] b){
        int start=b.Length>=3&&b[0]==0xEF&&b[1]==0xBB&&b[2]==0xBF?3:0;
        return Utf8.GetString(b,start,b.Length-start);
    }
    static string Shrink(string xml){
        xml=Regex.Replace(xml,"<!--.*?-->","",RegexOptions.Singleline);
        xml=Regex.Replace(xml,@">\s+<","><");
        return Regex.Replace(xml,@"\s+"," ").Trim();
    }
    // Exactly span bytes: body, then a trailing comment (or whitespace when there is no room for one) after the root.
    static byte[] Pad(string body,int span){
        int left=span-Utf8.GetByteCount(body);
        if(left<0)throw new IOException("Does not fit: "+(-left)+" bytes over.");
        string tail;
        if(left==0)tail="";
        else if(left<9)tail=new string(' ',left-1)+"\n";
        else{
            string open="\r\n<!--",close="-->";
            int room=left-open.Length-close.Length;
            string text=Credit.Length<=room?Credit+new string(' ',room-Credit.Length):new string(' ',room);
            tail=open+text+close;
        }
        var bytes=Utf8.GetBytes(body+tail);
        if(bytes.Length!=span)throw new IOException("Padding error.");
        return bytes;
    }
    static byte[] FitXml(byte[] source,int span){
        string text=Text(source);
        // Already short enough: keep the original bytes and only pad.
        string body=Utf8.GetByteCount(text)<=span?text.TrimEnd():Shrink(text);
        var fitted=Pad(body,span);
        Same(text,Text(fitted));
        return fitted;
    }
    static byte[] PadDat(byte[] source,int span){
        string text=Text(source);
        int left=span-Utf8.GetByteCount(text);
        if(left<0)throw new IOException("visualsettings.dat does not fit.");
        if(!text.EndsWith("\n"))throw new IOException("visualsettings.dat must end with a line break.");
        string tail=left==0?"":left<3?new string(' ',left):"#"+new string(' ',left-3)+"\r\n";
        var bytes=Utf8.GetBytes(text+tail);
        if(bytes.Length!=span)throw new IOException("Padding error.");
        return bytes;
    }
    // timecycle_mods_1: MVGA's selection of modifiers (which the native mount was sized for) from VisualV's own
    // definitions, then further VisualV modifiers in file order while they fit.
    // Empty modifiers are self-closing (<modifier name="x" ... />); the rest carry a body up to </modifier>.
    static readonly Regex Modifier=new Regex("<modifier\\s+name=\"([^\"]+)\"[^>]*?(?:/>|>.*?</modifier>)",RegexOptions.Singleline);
    byte[] Modifiers(byte[] source,ModManifest mvga,Blobs blobs,int span){
        string text=Text(source);
        var root=Regex.Match(text,"<timecycle_modifier_data[^>]*>");
        if(!root.Success)throw new IOException("VisualV timecycle_mods_1.xml has no modifier root.");
        var mvgaRef=mvga.files.Single(f=>f.path==Slot+"common/data/timecycle/timecycle_mods_1.xml");
        var priority=new HashSet<string>(Modifier.Matches(Text(File.ReadAllBytes(blobs.PathOf(mvgaRef.sha256)))).Cast<Match>().Select(m=>m.Groups[1].Value.Trim()));
        var all=Modifier.Matches(text).Cast<Match>().Select(m=>new{name=m.Groups[1].Value.Trim(),raw=m.Value,xml=Shrink(m.Value)}).ToList();
        int duplicates=all.Count-all.Select(m=>m.name).Distinct().Count();
        string head="<?xml version=\"1.0\" encoding=\"UTF-8\"?>"+root.Value,foot="</timecycle_modifier_data>";
        int budget=span-Utf8.GetByteCount(head+foot);
        // Selection by position; a name VisualV defines twice is taken once (its first definition, as the game reads it).
        var chosen=new SortedSet<int>();var names=new HashSet<string>();int used=0;
        foreach(bool first in new[]{true,false})
            for(int i=0;i<all.Count;++i){
                var m=all[i];
                if(names.Contains(m.name)||priority.Contains(m.name)!=first)continue;
                int n=Utf8.GetByteCount(m.xml);
                if(used+n>budget)continue;
                chosen.Add(i);names.Add(m.name);used+=n;
            }
        var body=new StringBuilder(head);
        foreach(int i in chosen)body.Append(all[i].xml);
        body.Append(foot);
        var fitted=Pad(body.ToString(),span);
        var check=new XmlDocument();check.LoadXml(Text(fitted).TrimStart());
        var outBlocks=Modifier.Matches(Text(fitted)).Cast<Match>().ToList();
        if(outBlocks.Count!=chosen.Count)throw new IOException("timecycle_mods_1 modifier count changed.");
        int k=0;foreach(int i in chosen)Same(all[i].raw,outBlocks[k++].Value);
        int inPriority=all.Where(m=>priority.Contains(m.name)).Select(m=>m.name).Distinct().Count(),fromPriority=chosen.Count(i=>priority.Contains(all[i].name));
        notes.Add("timecycle_mods_1: "+chosen.Count+" of VisualV's "+all.Select(m=>m.name).Distinct().Count()+" modifiers ("+fromPriority+" of the "+inPriority+
            " MVGA keeps, "+(chosen.Count-fromPriority)+" more"+(duplicates>0?"; "+duplicates+" duplicate definitions skipped":"")+")");
        return fitted;
    }

    // The fitted document must carry the same elements, attributes and text tokens as its source.
    static void Same(string a,string b){
        if(Canon(a)!=Canon(b))throw new IOException("Fitted XML differs from its source.");
    }
    static string Canon(string xml){
        var d=new XmlDocument{PreserveWhitespace=false};
        d.LoadXml(xml.TrimStart('﻿').Trim());
        var sb=new StringBuilder();Walk(d.DocumentElement,sb);return sb.ToString();
    }
    static void Walk(XmlNode n,StringBuilder sb){
        if(n.NodeType==XmlNodeType.Element){
            sb.Append('<').Append(n.Name);
            foreach(var a in n.Attributes.Cast<XmlAttribute>().OrderBy(x=>x.Name,StringComparer.Ordinal))
                sb.Append(' ').Append(a.Name).Append('=').Append(Regex.Replace(a.Value,@"\s+"," ").Trim());
            sb.Append('>');
            foreach(XmlNode c in n.ChildNodes)Walk(c,sb);
            sb.Append("</>");
        }else if(n.NodeType==XmlNodeType.Text||n.NodeType==XmlNodeType.CDATA){
            sb.Append(Regex.Replace(n.Value,@"\s+"," ").Trim());
        }
    }
}
