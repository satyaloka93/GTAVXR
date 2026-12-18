// .NET Framework csc, alongside candidate GTAVXR.exe. Test roots must be new.
// Uses the installed baseline as read-only input. No game process is started.
using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using GtavxrSuite;

class TestVisualvOriginal {
    const string Baseline="A6776E715859B9299A2951018FE639198FA7B7CCEA5322985B6A06C99ABE390D";
    const string Alternate="557F42237BE80460B82DFBD712580B330936C939C0E20418434B5F76ED3435DD";
    const string Expanded="4F725325E9CEA41741FDD1AEBC2C750D00A54A8B3C17DED5536715270BEF3354";
    static string ReadName(byte[] image, int field) {
        long rva=BitConverter.ToInt64(image,field)-0x140000000L;
        int start=checked((int)(rva >= 0x41ec200 ? rva-0x41ec200+0x2bd5c00 : rva-0x3400));
        int end=Array.IndexOf(image,(byte)0,start,160);
        return System.Text.Encoding.ASCII.GetString(image,start,end-start);
    }
    static void Check(bool value,string message){ if(!value)throw new Exception(message); }
    static object Call(PlaySession session,string name,params object[] args){
        var type=session==null?typeof(PlaySession).Assembly.GetType("GtavxrSuite.Psvr2Release",true):typeof(PlaySession);
        try{return type.GetMethod(name,BindingFlags.NonPublic|BindingFlags.Instance|BindingFlags.Static).Invoke(session,args);}
        catch(TargetInvocationException e){throw e.InnerException;}
    }
    static void Reject(Action action,string message){
        try {action();} catch(InvalidDataException e){Check(e.Message.Contains(message),e.Message);return;}
        throw new Exception("Expected rejection "+message);
    }
    static void Main(string[] args){
        if((args.Length!=4 && args.Length!=5) || Directory.Exists(args[0]) || SafeFs.Hash(args[1])!=Baseline)
            throw new ArgumentException("Fresh root, 1.0.5 baseline, original pack ZIP and hybrid ZIP required, with optional extended ZIP");
        var env=Env.ForFixture(args[0]);
        var blobs=new Blobs(env);
        var importer=new Importers(env);
        var library=new Library(env);
        var session=new PlaySession(env);
        var layer=new GameLayer(env);
        var original=blobs.PutFile(args[1],"GTAVXR_SourceBaseline.exe");
        var version=new VersionManifest{id="gtavxr-1-0-5",mvga="switch",embedded_release=true,script_host="switch",
            files=new List<FileRef>{original},runtime=new List<FileRef>(),launch=new LaunchContract{exe=original.path,args=new List<string>()}};
        library.SaveVersion(version);
        var card=importer.ImportArchive(args[2]);
        Check(card.kind=="visualv-native" && card.WorksWith(version) && card.files.Count==31 && card.args.Single()=="-gtavxrMvga","card");
        Check(!card.WorksWith(new VersionManifest{mvga="switch"}) && importer.ImportArchive(args[2]).added_utc==card.added_utc,"wrong version / duplicate");
        bool extended=args.Length==5;
        string target=extended ? Expanded : Alternate;
        if(extended){
            var upgraded=importer.ImportArchive(args[4]);
            Check(upgraded.id==card.id && upgraded.added_utc==card.added_utc && upgraded.files.Count==55 &&
                  upgraded.WorksWith(version) && library.Mods().Count==1,"upgrade in place");
            card=upgraded;
        }
        var profile=new Profile{mods=new List<string>{card.id}};
        var mods=session.ActiveMods(profile,version);
        Check(mods.Count==1,"selection");
        var errors=new List<string>();
        var allowed=(List<ModManifest>)Call(session,"CompatibleMods",profile,version,new PlayOptions(),errors,new List<string>());
        Check(allowed.Count==1 && errors.Count==0,"preflight "+String.Join(",",errors));
        Call(session,"BuildSelection",profile,version,mods,null);
        var old=importer.ImportArchive(args[3]);
        Reject(()=>Call(session,"BuildSelection",profile,version,new List<ModManifest>{old,card},null),"only one");
        var baseline=new List<ModManifest>();
        Check(Call(null,"SessionSwaps",version,baseline,blobs,env)==null &&
              Call(null,"SessionSwaps",version,new List<ModManifest>{old},blobs,env)==null,"unexpected runtime change");
        var bad=library.Mod(card.id);
        bad.files.Last().bytes++;
        Reject(()=>Call(null,"SessionSwaps",version,new List<ModManifest>{bad},blobs,env),"VISUALV_CARD");
        string invalid=Path.Combine(env.DataRoot,"invalid.zip");
        File.Copy(args[extended?4:2],invalid);
        using(var zip=ZipFile.Open(invalid,ZipArchiveMode.Update)){
            var item=zip.GetEntry("gtavxr-native-graphics.json");
            string manifest;
            using(var reader=new StreamReader(item.Open()))manifest=reader.ReadToEnd();
            item.Delete();
            using(var writer=new StreamWriter(zip.CreateEntry("gtavxr-native-graphics.json").Open()))
                writer.Write(manifest.Replace(card.files.Last().sha256,new string('0',64)));
        }
        Reject(()=>importer.ImportArchive(invalid),"VISUALV_INVENTORY");
        Check(library.Mods().Count==2,"library");
        Console.WriteLine("PASS original ZIP, preflight, duplicate, other versions, conflict, modified card and manifest");
        string dest=Path.Combine(env.GameDir,original.path);
        foreach(bool crash in new[]{false,true}){
            layer.Apply(version,mods,null,false);
            var swaps=(List<ReplaceRef>)Call(null,"SessionSwaps",version,mods,blobs,env);
            Check(swaps.Single().sha256==target && swaps.Single().original_sha256==Baseline,"journal hashes");
            var rec=new SessionRecord{schema="gtavxr-suite2-session-v1",phase="STARTING",id=Ids.New(),game_dir=env.GameDir,
                version=version.id,mods=profile.mods,swaps=swaps,swapped=true};
            env.Dir("sessions/"+rec.id);
            Call(session,"Save",rec);
            Call(session,"SwapIn",rec,null);
            Check(SafeFs.Hash(dest)==target,"swap in");
            var image=File.ReadAllBytes(dest);
            int table=extended?0x2bd5c00:0x216d3a0;
            int stream=extended?table+55*24:0x23b3ce0;
            int textures=0;
            for(int i=0;i<card.files.Count;i++){
                var file=card.files[i];
                int row=table+i*24;
                string path=SafeFs.Under(env.GameDir,file.path);
                string name=ReadName(image,row)+ReadName(image,row+8);
                Check(file.path=="gtavxr_mvga147/"+name.Replace(":/","/"),"mount "+name);
                Check(SafeFs.Hash(path)==file.sha256 && new FileInfo(path).Length==BitConverter.ToUInt32(image,row+16),file.path);
                bool texture=name.EndsWith(".ytd");
                Check(BitConverter.ToInt32(image,row+20)==(texture?13:0),"resource kind "+name);
                if(texture){
                    int slot=stream+24*textures++;
                    Check(file.bytes==BitConverter.ToUInt32(image,slot+16) && ReadName(image,slot+8)==name &&
                        ReadName(image,slot)==Path.GetFileName(path),"stream "+name);
                }
            }
            Check(textures==(extended?4:3),"stream count");
            if(extended){
                Check(BitConverter.ToUInt32(image,0x2c78d60)==0x41ec000,"relocation page");
                for(int i=0;i<59;i++)for(int j=0;j<2;j++)
                    Check(BitConverter.ToUInt16(image,0x2c78d68+i*4+j*2)==0xa200+i*24+j*8,"relocation");
            }
            if(crash){
                Check(new PlaySession(env).Recover()!="GAME_RUNNING","recovery");
            }else{
                Call(session,"SwapOut",rec);
                rec.phase="CLOSED";Call(session,"Save",rec);
            }
            Check(session.Unfinished().Count==0 && SafeFs.Hash(dest)==Baseline && layer.Verify().Count==0,"restored");
            layer.Apply(version,new List<ModManifest>{old},null,false);
            Check(layer.Verify().Count==0 && SafeFs.Hash(dest)==Baseline,"hybrid");
            layer.Apply(version,baseline,null,false);
            Check(layer.Verify().Count==0 && !File.Exists(SafeFs.Under(env.GameDir,card.files[0].path)),"stock");
            Check(library.Version(version.id).files.Single().sha256==Baseline,"version");
            Console.WriteLine("PASS "+card.files.Count+" mounts and "+textures+" streams, "+(crash?"interrupted recovery":"normal restore")+", hybrid then stock");
        }
        if(extended){
            var restored=importer.ImportArchive(args[2]);
            Check(restored.files.Count==31 && restored.id==card.id && library.Mods().Count==2,"rollback card");
            Check(((List<ReplaceRef>)Call(null,"SessionSwaps",version,new List<ModManifest>{restored},blobs,env)).Single().sha256==Alternate,"rollback runtime");
            Console.WriteLine("PASS previous ZIP restores the previous runtime and card");
        }
    }
}
