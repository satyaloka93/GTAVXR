using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;

namespace GtavxrSuite {
    public static class MgReceiverContent {
        const string Owner="gxmgfit", Arg="-gtavxrContent=", Root="gtavxr_content/gxmgfit/";
        static readonly string[] Names={"w_mg_combatmgmk2.ydr","w_mg_combatmgmk2_hi.ydr"};
        static readonly string[] Hashes={"2D41F3152D997D211CCBBD9668A54FF311ED1696E00F2D725584E0381762C178","D48DA6D911BEB13E508AA6E9DCA4A4DBBD9947117FEF0F040B0B0EC18B10D1BD"};
        static bool Eq(string a,string b){return String.Equals(a,b,StringComparison.OrdinalIgnoreCase);}
        static bool IsModel(string s){s=Path.GetFileName(s);return Eq(s,Names[0])||Eq(s,Names[1]);}
        // Only the two exact, verified Legacy inputs below use these record boundaries.
        // Clone the whole animation chain so shared seats retain their own geometry,
        // entry/exit, unarmed, third-person and restricted animations.
        const string StockSeats="AE780F5470B4FFD2AA8636F764F70EECCEBF482742D59E88B00F12EC30E6C099";
        const string BisonSeats="A6BEA4924C6F2FD166D1DB66D9E95E8B1817F432FC7EB1159BE0075F9894ED9B";
        const string PassengerSeats="220C70DE17A9CCE9CBC00DFA6FE2D04E2C44F3EA0D498A9CF3132389D0C0B843";
        static string SeatHash(byte[] bytes){
            using(var hash=System.Security.Cryptography.SHA256.Create())
                return BitConverter.ToString(hash.ComputeHash(bytes)).Replace("-","");
        }
        static void SeatRecord(ref string data,string source,string clone,params string[] edits){
            string label="<Name>"+source+"</Name>";
            int pos=data.IndexOf(label,StringComparison.Ordinal);
            if(pos<0)throw new InvalidDataException(source);
            int begin=data.LastIndexOf("<Item type=",pos,StringComparison.Ordinal);
            const string close="\n    </Item>";
            int end=data.IndexOf(close,pos,StringComparison.Ordinal);
            if(begin<0 || end<0)throw new InvalidDataException(source);
            end+=close.Length;
            string body=data.Substring(begin,end-begin);
            if(clone!=null)body=body.Replace(label,"<Name>"+clone+"</Name>");
            for(int i=0;i<edits.Length;i+=2){
                string key=edits[i];
                int found=body.IndexOf(key,StringComparison.Ordinal);
                if(found<0 || body.LastIndexOf(key,StringComparison.Ordinal)!=found)throw new InvalidDataException(source);
                body=body.Replace(key,edits[i+1]);
            }
            data=clone==null ? data.Remove(begin,end-begin).Insert(begin,body) : data.Insert(end,"\r\n    "+body);
        }
        static string SeatRef(string name){return "ref=\""+name+"\"";}
        static void LinkSeat(ref string data,string seat,string alternate,params string[] layouts){
            foreach(string layout in layouts)
                SeatRecord(ref data,"LAYOUT_"+layout,null,SeatRef("SEAT_ANIM_"+seat+"_FRONT_RIGHT"),SeatRef("GXR_"+alternate+"_PS_SEAT"));
        }
        static void CopySeat(ref string data,string seat,string drive,string alternate,string family){
            SeatRecord(ref data,"SEAT_ANIM_"+seat+"_FRONT_RIGHT","GXR_"+alternate+"_PS_SEAT",
                SeatRef("DRIVEBY_"+drive+"_FRONT_RIGHT"),SeatRef("GXR_"+family+"_PS_INFO"));
        }
        static void CopyFamily(ref string data,string family,string seat,string anim){
            string clip=anim+"_DB_ANIM_INFO_ONE_HANDED_PS",prefix="GXR_"+family+"_PS_";
            SeatRecord(ref data,clip,prefix+"ANIM","passenger_left_handed@1h","passenger_right_handed@1h",
                "passenger_left_handed@smg","passenger_right_handed@smg");
            SeatRecord(ref data,"DRIVEBY_"+seat+"_FRONT_RIGHT",prefix+"INFO",
                SeatRef(clip),SeatRef(prefix+"ANIM")," LeftHandedFirstPersonAnims "," ");
            CopySeat(ref data,seat,seat,family,family);
        }
        internal static byte[] PassengerLayout(byte[] source){
            if(source==null)return null;
            string hash=SeatHash(source);
            if(hash!=StockSeats && hash!=BisonSeats)return null;
            string data=Encoding.ASCII.GetString(source);
            if(hash==StockSeats){
                CopyFamily(ref data,"BISON","STANDARD","STD");
                LinkSeat(ref data,"STANDARD","BISON","BISON");
            }
            LinkSeat(ref data,"STANDARD","BISON","STANDARD","STD_EXITFIXUP","STD_LOWROOF","STD_HABANERO");
            CopySeat(ref data,"STD_HIGHWINDOW","STANDARD","HIGHWINDOW","BISON");
            LinkSeat(ref data,"STD_HIGHWINDOW","HIGHWINDOW","STD_HIGHWINDOW");
            CopyFamily(ref data,"LOW","LOW","LOW");
            LinkSeat(ref data,"LOW","LOW","LOW","STD_STRATUM","LOW_SENTINEL2");
            CopyFamily(ref data,"VAN","VAN","VAN");
            LinkSeat(ref data,"VAN","VAN","VAN","VAN_PONY");
            CopyFamily(ref data,"RANGER","RANGER","RANGER");
            LinkSeat(ref data,"RANGER","RANGER","RANGER","RANGER_SWAT");
            CopySeat(ref data,"RANGER_SANDKING","RANGER","SANDKING","RANGER");
            LinkSeat(ref data,"RANGER_SANDKING","SANDKING","RANGER_SANDKING");
            return Encoding.ASCII.GetBytes(data);
        }
        static FileRef PassengerFile(Env env,Blobs blobs,string local,string relative){
            // A profile-specific input takes precedence over the retail archive.
            // Never overwrite an unrecognized layout or edit the player's RPF.
            try{
                if(File.Exists(local) && new FileInfo(local).Length>3*1024*1024)return null;
                byte[] source=File.Exists(local) ? File.ReadAllBytes(local) :
                    new Content.GameFiles(env.GameDir).Read("update/update.rpf","common/data/ai/vehiclelayouts.meta");
                byte[] output=PassengerLayout(source);
                if(output==null || SeatHash(output)!=PassengerSeats)return null;
                string temp=Path.GetTempFileName();
                try{
                    File.WriteAllBytes(temp,output);
                    var file=blobs.PutFile(temp,relative);
                    blobs.Verify(file.sha256,file.bytes);
                    return file;
                }finally{File.Delete(temp);}
            }catch(IOException){return null;}
             catch(InvalidDataException){return null;}
             catch(UnauthorizedAccessException){return null;}
             catch(NotSupportedException){return null;}
             catch(InvalidOperationException){return null;}
        }
        // Input mods and version are local to PlayOwned. Keep every original file in the
        // GameLayer plan, including the original suite manifest for independent launches.
        public static bool Apply(Profile profile,VersionManifest version,List<ModManifest> mods,Blobs blobs,Env env){
            if(profile==null || !Regex.IsMatch(profile.id??"", "^[A-Za-z0-9_-]{1,64}$") ||
               version==null || !version.embedded_release || version.id!="gtavxr-1-0-5" || version.script_host!="switch" ||
               typeof(VersionManifest).Assembly.GetManifestResourceInfo("GtavxrSuite.Psvr2.GtavxrPsvr2Crouch.dll")==null)return false;
            string local=Path.Combine(env.DataRoot,"psvr2-weapon-assets",profile.id);
            bool models=true;
            for(int i=0;i<Names.Length;i++)
                if(!File.Exists(Path.Combine(local,Names[i])))models=false;
            // This is a local, hash-checked derivative of the installed Legacy layout.
            // A content mod that owns the same layout always takes precedence.
            const string layoutRel="data/ai/vehiclelayouts.meta";
            string layoutPath=Path.Combine(env.DataRoot,"psvr2-seat-layouts",profile.id,"vehiclelayouts.meta");
            bool layout=File.Exists(layoutPath) || File.Exists(Path.Combine(env.GameDir,"update","update.rpf"));
            if(!models && !layout)return false;
            if(version.launch==null || version.launch.args==null || version.files==null)return false;
            foreach(string a in version.launch.args)if(a.StartsWith(Arg,StringComparison.OrdinalIgnoreCase))return false;
            ModManifest owner=null;string originalId=null;
            foreach(var m in mods){
                if(m.kind=="content-native"){if(owner!=null)return false;owner=m;}
                if(m.args!=null)foreach(string a in m.args)if(a.StartsWith(Arg,StringComparison.OrdinalIgnoreCase)){
                    if(m.kind!="content-native"||originalId!=null)return false;
                    originalId=a.Substring(Arg.Length);
                }
            }
            if(owner!=null && (owner.files==null || !Regex.IsMatch(originalId??"","^[a-zA-Z0-9_-]{1,40}$") || Eq(originalId,Owner)))return false;
            var combined=GameLayer.Desired(version,mods);
            foreach(var f in combined)if(f.path.StartsWith(Root,StringComparison.OrdinalIgnoreCase)||IsModel(f.path))return false;
            var extra=new List<FileRef>();
            string body="GTAVXR_CONTENT 1\n",folder="platform";bool platform=false;int mounts=0,files=0,streams=0,manifestCount=0;
            string common="common";bool hasCommon=false;
            if(owner!=null){
                string prefix="gtavxr_content/"+originalId+"/";
                foreach(var f in owner.files){
                    if(!f.path.StartsWith(prefix,StringComparison.OrdinalIgnoreCase))continue;
                    string rel=f.path.Substring(prefix.Length);
                    if(Eq(rel,"manifest.txt")){
                        if(++manifestCount!=1 || f.bytes>1024*1024)return false;
                        blobs.Verify(f.sha256,f.bytes);
                        body=File.ReadAllText(blobs.PathOf(f.sha256),Encoding.ASCII).Replace("\r\n","\n").TrimEnd('\n')+"\n";
                    }else extra.Add(new FileRef{path=Root+rel,bytes=f.bytes,sha256=f.sha256});
                }
                if(manifestCount!=1 || !body.StartsWith("GTAVXR_CONTENT 1\n",StringComparison.Ordinal))return false;
                foreach(string l in body.Split('\n')){
                    if(l.Length==0 || l=="GTAVXR_CONTENT 1")continue;
                    var v=l.Split('\t');
                    if(v.Length==3 && v[0]=="M"){
                        ++mounts;if(Eq(v[1],"dlcpacks:/"))return false;
                        if(Eq(v[1],"platform:/")){platform=true;folder=v[2];}
                        if(Eq(v[1],"common:/")){hasCommon=true;common=v[2];}
                    }else if(v.Length==5 && v[0]=="F"){
                        ++files;if(IsModel(v[2]))return false;
                        if(Eq(v[1],"common:/") && Eq(v[2].Replace('\\','/').TrimStart('/'),layoutRel))layout=false;
                    }
                    else if(v.Length==3 && v[0]=="S"){++streams;if(IsModel(v[1]))return false;}
                    else return false;
                }
            }
            if(!Regex.IsMatch(folder,"^[A-Za-z0-9_-]{1,63}$"))return false;
            int modelCount=models?Names.Length:0;
            if(models && !platform){body+="M\tplatform:/\tplatform\n";++mounts;}
            if(mounts>64 || files+modelCount>1024 || streams+modelCount>256)return false;
            if(layout && (!Regex.IsMatch(common,"^[A-Za-z0-9_-]{1,63}$") ||
                (mounts==64 && !hasCommon) || files+modelCount==1024))layout=false;
            if(!models && !layout)return false;
            for(int i=0;i<modelCount;++i){
                string p=Path.Combine(local,Names[i]); if(!Eq(SafeFs.Hash(p),Hashes[i]))return false;
                byte[] h=new byte[8];using(var input=File.OpenRead(p))if(input.Read(h,0,8)!=8)return false;
                uint ver=BitConverter.ToUInt32(h,4);if(Encoding.ASCII.GetString(h,0,4)!="RSC7" || ver==0||ver>255)return false;
                string rel="gtavxr_streamed/"+Names[i],dst=Root+folder+"/"+rel;
                var file=blobs.PutFile(p,dst);if(!Eq(file.sha256,Hashes[i]))return false;extra.Add(file);
                body+="F\tplatform:/\t"+rel+"\t"+file.bytes.ToString(System.Globalization.CultureInfo.InvariantCulture)+"\t"+ver.ToString(System.Globalization.CultureInfo.InvariantCulture)+"\n";
                body+="S\t"+Names[i]+"\tplatform:/"+rel+"\n";
            }
            var seat=layout ? PassengerFile(env,blobs,layoutPath,Root+common+"/"+layoutRel) : null;
            if(!models && seat==null)return false;
            if(seat!=null){
                extra.Add(seat);
                if(!hasCommon)body+="M\tcommon:/\tcommon\n";
                body+="F\tcommon:/\t"+layoutRel+"\t"+seat.bytes.ToString(System.Globalization.CultureInfo.InvariantCulture)+"\t0\n";
            }
            string tmp=Path.GetTempFileName();
            try {File.WriteAllText(tmp,body,Encoding.ASCII);extra.Add(blobs.PutFile(tmp,Root+"manifest.txt"));}
            finally{File.Delete(tmp);}
            var merged=new List<FileRef>(owner==null?version.files:owner.files);merged.AddRange(extra);
            var args=new List<string>(owner==null?version.launch.args:owner.args);
            if(owner!=null)args.RemoveAll(delegate(string a){return a.StartsWith(Arg,StringComparison.OrdinalIgnoreCase);});
            args.Add(Arg+Owner);
            if(owner==null){version.files=merged;version.launch.args=args;}
            else{owner.files=merged;owner.args=args;}
            return true;
        }
    }
}
