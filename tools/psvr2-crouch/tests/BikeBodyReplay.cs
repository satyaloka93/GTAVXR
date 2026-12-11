using System;
using System.IO;
using System.Globalization;
using GTA.Math;

// Compile with Psvr2Crouch.cs and the installed ScriptHookVDotNet3.dll.
class BikeBodyReplay
{
    static void Check(bool passed,string name){if(!passed)throw new Exception(name);}
    static Vector3 V(float x,float y,float z){return new Vector3(x,y,z);}
    // The November 28 trace recorded the clavicles and head. Their midline approximates the
    // neck pivot for this replay; the game adapter resolves the actual SKEL_Neck_1 joint.
    static void Captured(Vector3 hip,Vector3 neck,Vector3 face,Vector3 eye,Vector3 a,Vector3 b,Vector3 gl,Vector3 gr){
        FixedViewRider.Fit fit;Matrix torso,head;
        Check(FixedViewRider.Solve(hip,neck,face,eye,a,b,gl,gr,.533f,.533f,.28f,out fit),"fixed-view solution");
        FixedViewRider.UpperTransforms(hip,neck,a,b,fit,out torso,out head);
        Vector3 corrected=head.TransformPoint(face);
        Check((corrected-eye).Length()<=.055f,"face at headset");
        Check((torso.TransformPoint(neck)-head.TransformPoint(neck)).Length()<.0001f,"neck stays joined");
        Vector3 fittedHip=torso.TransformPoint(hip),fittedNeck=torso.TransformPoint(neck);
        Vector3 sl=torso.TransformPoint(a),sr=torso.TransformPoint(b);
        Check(BikeBodyPose.CollarFits(eye,fittedNeck,sl,sr),"neck and highest shoulder clear neutral eyes");
        // Measured change from the free to the held stereo pair on these two bikes.
        Vector3 gripDelta=eye.X<.04f ? V(-.0123f,.0113f,-.0104f) : V(-.0051f,-.0137f,.0015f);
        foreach(Vector3 delta in new[]{gripDelta,V(0,.045f,-.035f),V(.035f,-.025f,0)}){
            Matrix lower,follow,followHead;
            Vector3 spine=torso.TransformPoint(V(.06f,-.035f,.758f));
            Vector3 liveEye=eye+delta;
            Check(FixedViewRider.FollowEye(fittedHip,spine,fittedNeck,corrected,liveEye,sl,sr,out lower,out follow,out followHead),"seated head tracking");
            Vector3 nextNeck=follow.TransformPoint(fittedNeck);
            Check((lower.TransformPoint(fittedHip)-fittedHip).Length()<.0001f,"seat holds through lean");
            Check((lower.TransformPoint(spine)-follow.TransformPoint(spine)).Length()<.0001f,"lumbar joint remains connected");
            Check((followHead.TransformPoint(fittedNeck)-nextNeck).Length()<.0001f,"neck remains joined during lean");
            float error=(followHead.TransformPoint(corrected)-liveEye).Length();
            Console.WriteLine("Lean {0}, face error {1:F2} mm, neck behind/below eyes {2:F1}/{3:F1} cm",delta,error*1000,(liveEye.Y-nextNeck.Y)*100,(liveEye.Z-nextNeck.Z)*100);
            Check(error<.003f && BikeBodyPose.CollarFits(liveEye,nextNeck,follow.TransformPoint(sl),follow.TransformPoint(sr)),"eyes and neck clear during lean");
            for(int side=0;side<2;side++){
                Vector3 shoulder=follow.TransformPoint(side==0 ? sl : sr);
                Vector3 wrist=side==0 ? V(-.2682f,.3115f,.5534f) : V(.2799f,.2997f,.5153f);
                Vector3 elbow,hand;
                Check(FixedViewRider.Limb(Vector3.Zero,V(0,.274f,0),V(0,.274f,-.259f),shoulder,wrist,V(side==0 ? -1:1,0,-.5f),out elbow,out hand)
                    && (hand-wrist).Length()<.001f,"shoulder can reach recorded held wrist without stretching");
            }
        }
        Check(!BikeBodyPose.CollarFits(eye,eye+V(0,.01f,-.15f),sl,sr),"reject collar ahead of eyes despite low shoulders");
        for(int h=0;h<2;h++){
            Vector3 shoulder=torso.TransformPoint(h==0 ? a : b),bar=h==0 ? gl : gr;
            Check(eye.Z-shoulder.Z>=.085f,"shoulder clearance");
            Vector3 elbow,end;
            Check(FixedViewRider.Limb(Vector3.Zero,V(0,.274f,0),V(0,.274f,-.259f),shoulder,bar,V(h==0?-1:1,0,-.5f),out elbow,out end),"arm solution");
            Check(Math.Abs((elbow-shoulder).Length()-.274f)<.0001f && Math.Abs((end-elbow).Length()-.259f)<.0001f,"preserve arm lengths");
            Check((end-bar).Length()<.013f,"bar reach");
        }
        Console.WriteLine("Face error {0:F1} cm, highest shoulder clearance {1:F1} cm, saddle slide {2:F1} cm",
            (corrected-eye).Length()*100,(eye.Z-Math.Max(torso.TransformPoint(a).Z,torso.TransformPoint(b).Z))*100,fit.Slide.Y*100);
    }
    static void ShoulderDiagnostic(){
        Matrix bike=Matrix.Translation(20,30,40),rider=Matrix.Translation(21,32,43);
        Matrix bone=Matrix.Translation(.25f,.5f,.75f),inverse=Matrix.Invert(bike);
        Vector3 raw=V(.25f,.5f,.75f),world=V(21.25f,32.5f,43.75f),local=V(1.25f,2.5f,3.75f);
        for(int fault=0;fault<3;fault++){
            Matrix actualRider=rider,actualBone=bone;
            if(fault==1)actualRider.M14=float.NaN;
            if(fault==2)actualBone.M41=float.NaN;
            Matrix toBike=actualRider*inverse;
            Vector3 input=V(actualBone.M41,raw.Y,raw.Z);
            string report=FixedViewRider.ShoulderTrace(19,actualBone,actualRider,bike,inverse,toBike,
                toBike.TransformPoint(input),world,local);
            Check(report.Contains("native_bike=1.25,2.5,3.75"),"independent native reference");
            Check(report.Contains(fault==0 ? "fit_xyz=1.25,2.5,3.75" : "fit_xyz=NaN,NaN,NaN"),"capture actual fit");
            Check(report.Contains(fault==2 ? "palette_xyz=NaN,0.5,0.75" : "palette_xyz=0.25,0.5,0.75"),"raw palette");
            Check(report.Contains(fault==2 ? "affine_xyz=NaN,NaN,NaN" : "affine_xyz=1.25,2.5,3.75"),"isolate frame padding from bone XYZ");
        }
        Console.WriteLine("Same-frame report distinguishes a clean shoulder, invalid frame padding and invalid bone XYZ.");
    }

    // Bati rider 3330, left upper-arm joint 53, captured 2026-11-29.
    static void RecordedBatiCoordinate(){
        Matrix rider=new Matrix(new float[]{-0.0252996515f,0.9821234f,0.186530545f,2.755107E-40f,-0.972551048f,0.0189932417f,-0.231913269f,1f,-0.231310248f,-0.1872778f,0.954684556f,1f,-831.7437f,164.895233f,69.0098953f,float.NaN}),bike=new Matrix(new float[]{-0.0252996515f,0.9821234f,0.186530545f,2.755107E-40f,-0.990926862f,0f,-0.134402141f,1f,-0.131999478f,-0.188238457f,0.9732124f,1f,-832.000061f,165f,68.42349f,0f});
        Vector3 bone=V(-0.155666113f,0.446443975f,0.2722435f),native=V(-0.155649558f,0.1388014f,0.7823764f);
        Matrix inverse;
        Matrix toBike=FixedViewRider.RiderToBike(rider,bike,out inverse);
        Vector3 fixedPoint=toBike.TransformPoint(bone);
        float error=(fixedPoint-native).Length();
        Check(float.IsNaN((rider*Matrix.Invert(bike)).TransformPoint(bone).Z),"reproduce the recorded failure");
        Check(error<.00002f,"agree with GTA's shoulder within 0.02 mm");
        Check((Matrix.Invert(toBike).TransformPoint(fixedPoint)-bone).Length()<.00002f,"correct bone write transform");
        Console.WriteLine("Recorded shoulder error {0:F4} mm",error*1000);
    }
    static void RebuildChildPose(){
        Matrix parent=Matrix.RotationZ(.6f)*Matrix.Translation(.10f,-.05f,.52f);
        Matrix local=Matrix.RotationX(-.42f)*Matrix.Translation(-.16f,.22f,.27f);
        Matrix animated=local*parent;
        Matrix fittedParent=parent*Matrix.RotationX(.26f)*Matrix.Translation(0,-.27f,-.024f);
        Matrix fittedChild=animated*Matrix.RotationY(.22f)*Matrix.Translation(.04f,-.25f,-.165f);
        Vector3 point=V(.02f,.07f,-.09f);
        Check((animated.TransformPoint(point)-fittedChild.TransformPoint(point)).Length()>.15f,"old global write is lost when rebuilt from the original local pose");
        Matrix packed=local;
        packed.M14=float.NaN;packed.M24=23;packed.M34=-19;packed.M44=0;
        Matrix corrected;
        Check(FixedViewRider.TryJointPose(packed,fittedChild,fittedParent,out corrected),"write relative to the fitted parent");
        Check(float.IsNaN(corrected.M14) && corrected.M24==23 && corrected.M34==-19 && corrected.M44==0,"preserve local pose metadata");
        corrected.M14=corrected.M24=corrected.M34=0;corrected.M44=1;
        Matrix rebuilt=corrected*fittedParent;
        Check((rebuilt.TransformPoint(point)-fittedChild.TransformPoint(point)).Length()<.00001f,"parent-relative correction survives the game rebuild order");
        Check(!FixedViewRider.TryJointPose(local,fittedChild,Matrix.Zero,out corrected),"reject singular parent");
        fittedChild.M42=float.NaN;
        Check(!FixedViewRider.TryJointPose(local,fittedChild,parent,out corrected),"reject nonfinite correction before writing");
    }
    static void RideSeatGeometry(string path){
        int checkedRows=0,accepted=0,firstClips=0;
        foreach(string line in File.ReadAllLines(path)){
            string[] fields=line.Split('\t');
            if(fields[0]=="model")continue;
            var points=new Vector3[8];
            Func<int,float> value=i=>float.Parse(fields[i],CultureInfo.InvariantCulture);
            for(int j=0;j<8;j++)points[j]=V(value(2+3*j),value(3+3*j),value(4+3*j));
            float ll=value(26),lr=value(27),travel=value(28);
            FixedViewRider.Fit fit;
            Check(!FixedViewRider.Solve(points[0],points[1],points[2],points[3],points[4],points[5],points[6],points[7],ll,lr,.28f,out fit),"reproduce original seat limit");
            bool found=FixedViewRider.Solve(points[0],points[1],points[2],points[3],points[4],points[5],points[6],points[7],ll,lr,travel,out fit);
            checkedRows++;
            if(fields[1]=="sit_low"){Check(found,fields[0]+" initial clip failed");firstClips++;}
            if(!found)continue;
            Matrix torso,head;
            FixedViewRider.UpperTransforms(points[0],points[1],points[4],points[5],fit,out torso,out head);
            Vector3 a=torso.TransformPoint(points[4]),b=torso.TransformPoint(points[5]);
            Check(-fit.Slide.Y<=travel && fit.Slide.Y<=.06f,"saddle envelope");
            Check((head.TransformPoint(points[2])-points[3]).Length()<=.0551f &&
                BikeBodyPose.CollarFits(points[3],torso.TransformPoint(points[1]),a,b),"face and collar clearance");
            Check((a-points[6]).Length()<=ll+.0001f && (b-points[7]).Length()<=lr+.0001f,"both wrists reachable");
            accepted++;
        }
        Check(checkedRows==22 && firstClips==8,"expected Carbon RS and BF400 ride samples");
        Console.WriteLine("Seat geometry: {0}/{1} alternatives passed; all {2} first clips passed",accepted,checkedRows,firstClips);
    }
    // This ride logged pelvis/neck geometry but no intermediate spine points.
    // Exercise the joint search across estimated pivots; the game supplies real joints.
    static void SingleSeat(string path){
        int rows=0;
        foreach(string line in File.ReadAllLines(path)){
            if(line.StartsWith("model"))continue;
            string[] fields=line.Split('\t');
            Func<int,float> v=i=>float.Parse(fields[i],CultureInfo.InvariantCulture);
            Vector3[] p=new Vector3[8];
            for(int i=0;i<p.Length;i++)p[i]=V(v(1+3*i),v(2+3*i),v(3+3*i));
            int solutions=0;
            foreach(float fraction in new[]{.18f,.35f,.50f}){
                Vector3 lumbar=p[0]+(p[1]-p[0])*fraction+V(0,-.015f,.015f);
                FixedViewRider.Fit fit;
                if(!FixedViewRider.Solve(p[0],p[1],p[2],p[3],p[4],p[5],p[6],p[7],v(25),v(26),v(27),out fit,lumbar))continue;
                Check(fit.Slide.Y>=0,"unsupported rearward movement");
                ++solutions;
            }
            Check(solutions>0,fields[0]+" has no articulated solution in replay");++rows;
        }
        Check(rows==12,"single-seat ride sample count");
        Console.WriteLine("Articulated fit feasible for all 12 ride samples using estimated lumbar pivots.");
    }
    static void Bicycle(bool road){
        // Two synthetic seated geometries in vehicle axes, with distinct bar heights and setbacks.
        Vector3 spine=V(0,-.10f,.63f),neck=road ? V(0,.21f,.88f) : V(0,-.04f,1.02f);
        Vector3 left=neck+V(-.19f,-.025f,-.04f),right=left+V(.38f,0,0);
        Vector3 face=neck+V(0,.12f,.14f);
        Vector3 barL=road ? V(-.21f,.52f,.64f) : V(-.28f,.31f,.80f);
        Vector3 barR=V(-barL.X,barL.Y,barL.Z);
        Matrix bend=Matrix.RotationAxis(V(1,0,0),(road ? .24f : -.24f));
        Vector3 eye=spine+bend.TransformVector(face-spine);
        FixedViewRider.Fit fit;
        Check(FixedViewRider.SolveBicycle(spine,neck,face,eye,left,right,barL,barR,.55f,.55f,out fit),"bicycle solve");
        Matrix trunk=Matrix.RotationAxis(V(1,0,0),fit.Torso*(float)Math.PI/180);
        Matrix head=Matrix.RotationAxis(V(1,0,0),fit.Neck*(float)Math.PI/180);
        Vector3 n=spine+trunk.TransformVector(neck-spine);
        Vector3 a=spine+trunk.TransformVector(left-spine),b=spine+trunk.TransformVector(right-spine);
        Check(fit.Slide==Vector3.Zero && Math.Abs(fit.Torso)>0 && (n+head.TransformVector(trunk.TransformVector(face-neck))-eye).Length()<.055f,"bicycle upper body fit");
        Check(BikeBodyPose.CollarFits(eye,n,a,b) && (barL-a).Length()<=.562f && (barR-b).Length()<=.562f,"bicycle collar and reach");
        Check(!FixedViewRider.SolveBicycle(spine,neck,face,eye,left,right,barL,barR+V(0,1,0),.55f,.55f,out fit),"unreachable bicycle bar");
        Console.WriteLine("Passed synthetic {0} bicycle geometry.",road ? "road" : "upright");
    }
    static void WeaponFire()
    {
        const int left=1, right=2, foot=4, car=12, aim=16, chord=32;
        // A tilted side-facing model, independent of head, wrist and vehicle heading.
        Vector3 root=V(-404.3f,127.6f,65.5f),dir=V(-.8f,0,.6f),axis;
        Vector3 muzzle=root+dir*.19f+V(0,.02f,.01f);
        Check(DriverShotTrigger.BarrelAxis(root,root+dir,muzzle,out axis) && (axis-dir).Length()<.0001f,"sideways weapon sights");
        Check(!DriverShotTrigger.BarrelAxis(root,root,muzzle,out axis) &&
              !DriverShotTrigger.BarrelAxis(root,root+dir,Vector3.Zero,out axis),"invalid or missing weapon transform");
        var bike=new DriverShotTrigger();
        Check(!bike.Update(42,11,62,true,1,200) && !bike.Update(42,11,30,true,10,200),"draw fired");
        Check(!bike.Update(42,11,28,true,20,200) && bike.Update(42,11,30,true,30,200),"released then deliberate bike shot");
        Check(!bike.Update(42,11,30,true,100,200) && bike.Update(42,11,30,true,230,200),"weapon shot interval");
        Check(!bike.Update(42,11,30,false,500,200) && !bike.Update(42,11,30,true,520,200),"tracking loss fired");
        Check(!bike.Update(42,11,28,true,530,200) && !bike.Update(42,12,30,true,550,200),"weapon swap fired");
        var guard = new DrivingFireGuard();
        Check(!guard.ObserveFrame(foot) && !guard.CheckOnFoot, "on-foot input before a drive");
        Check(!guard.ObserveFrame(car) && !guard.CheckOnFoot, "ordinary car weapons use game inputs");
        Check(guard.ObserveFrame(car|chord|right), "equip squeezes cannot fire");
        Check(guard.ObserveFrame(car|aim|left), "car brake cannot authorize a shot");
        Check(!guard.ObserveFrame(car|aim|right), "deliberate car trigger");
        Check(guard.ObserveFrame(car|aim|chord|right), "holster squeezes cannot fire");
        Check(!guard.ObserveFrame(foot|right) && guard.CheckOnFoot, "foot guard after car");
        Check(guard.BlockOnFoot(1, 100, foot|right), "inherited car trigger");
        Check(guard.BlockOnFoot(1, 100, foot), "idle firearm");
        Check(!guard.BlockOnFoot(1, 101, foot|right), "fresh trigger exactly on equip");
        Check(!guard.BlockOnFoot(1, 101, foot|right), "sustained fire");
        Check(guard.BlockOnFoot(1, 102, foot|right), "held trigger on weapon swap");
        Check(!guard.BlockOnFoot(1, 102, foot|right|left), "independent fresh left trigger");
        Check(guard.BlockOnFoot(1, 102, foot|right), "right trigger still inherited");
        Check(guard.BlockOnFoot(1, 102, foot), "right release");
        Check(!guard.BlockOnFoot(1, 102, foot|right), "right deliberately pressed again");
        Check(guard.BlockOnFoot(2, 102, foot|right), "actor swap with trigger held");
        Check(!guard.ObserveFrame(0) && !guard.CheckOnFoot, "inactive or stale VR input");
        Check(!guard.ObserveFrame(foot) && guard.CheckOnFoot &&
              guard.BlockOnFoot(2, 102, foot|right), "reacquiring a held controller");
        Check(DrivingFireGuard.IsFirearm(GTA.WeaponGroup.SMG) &&
              DrivingFireGuard.IsFirearm(GTA.WeaponGroup.Pistol) &&
              !DrivingFireGuard.IsFirearm(GTA.WeaponGroup.Unarmed) &&
              !DrivingFireGuard.IsFirearm(GTA.WeaponGroup.Thrown) &&
              !DrivingFireGuard.IsFirearm(GTA.WeaponGroup.Melee) &&
              !DrivingFireGuard.IsFirearm(GTA.WeaponGroup.FireExtinguisher), "on-foot firearm scope");
        Console.WriteLine("Car chord, brake, equip, held-trigger, swap and input-loss fire checks passed.");
        uint[] meleeWeapons={0x958A4A8Fu,0x6589186Au,0x99B507EAu,0x92A27487u,0xF9E6AA4Bu,0xDD5DF8D9u,
            0xDFE37640u,0x678B81B1u,0x8BB05FD7u,0xDAC00025u,0x84BD7BFDu,0x4E875F73u,0x19044EE0u,
            0xF9DCBF2Du,0xCD274149u,0x3813FC08u,0x440E4788u,0x94117305u,0xD8DF3C3Cu};
        foreach(uint weapon in meleeWeapons){
            var cues=PhysicalMeleeAudio.Voice(weapon,false);
            Check(cues.Family!=0 && cues.Swing!=0 && cues.Surface!=0 && cues.Ped!=0 && cues.Swing!=cues.Ped,
                  "missing cue for melee weapon "+weapon.ToString("X8"));
        }
        Check(PhysicalMeleeAudio.Voice(0x958A4A8Fu,true).Family==2 &&
              PhysicalMeleeAudio.Voice(0x99B507EAu,true).Family==3 &&
              PhysicalMeleeAudio.Voice(0xA2719263u,true).Family==0 &&
              PhysicalMeleeAudio.Voice(0x1B06D571u,false).Family==0 &&
              PhysicalMeleeAudio.Voice(0x11223344u,true).Family!=0,"melee family, fist, firearm or fallback route");
        Check(PhysicalMeleeAudio.Voice(0x958A4A8Fu,false).Ped==0x73DE0E18u &&
              PhysicalMeleeAudio.Voice(0x678B81B1u,false).Swing==0x9A55A479u,"bat torso and nightstick swipe cues");
        Check(PhysicalMeleeAudio.SwingLayer(0x958A4A8Fu)==PhysicalMeleeAudio.Voice(0x678B81B1u,true).Swing &&
              PhysicalMeleeAudio.SwingLayer(0x678B81B1u)==0,"bat swing layer must leave the baton untouched");
        foreach(uint weapon in new[]{0x1B06D571u,0x5EF9FEC4u,0x22D8FE39u,0xDB1AA450u})
            Check(GtavxrPedTouch.CompactGrip(weapon)==GtavxrPedTouch.SupportGrip.Pistol,"compact grip classification");
        foreach(uint weapon in new[]{0x13532244u,0xBD248B55u,0x14E5AFD5u})
            Check(GtavxrPedTouch.CompactGrip(weapon)==GtavxrPedTouch.SupportGrip.ForeEnd,"compact fore-end classification");
        Check(GtavxrPedTouch.CompactGrip(0x1D073A89u)==GtavxrPedTouch.SupportGrip.None,"preserve shotgun grip path");
        Vector3 micro,mini,microShape,miniShape;
        Check(GtavxrPedTouch.SupportSection(0x13532244u,out micro,out microShape),"Micro SMG mesh section");
        Check(GtavxrPedTouch.SupportSection(0xBD248B55u,out mini,out miniShape) && micro.X>mini.X &&
              micro.Z<0 && mini.Z>0 && microShape.X>miniShape.X,"compact receivers have distinct underside positions and widths");
        Vector3 handle,tip;
        Check(StunRodContact.FindEnds(new Vector3(-.04f,-.04f,-.24f),new Vector3(.04f,.04f,.32f),
              new Vector3(0,0,.24f),out handle,out tip) && handle.Z>0 && tip.Z<0,"rod handle reverses the dominant axis");
        Check(StunRodContact.FindEnds(new Vector3(-.24f,-.04f,-.04f),new Vector3(.32f,.04f,.04f),
              new Vector3(-.20f,0,0),out handle,out tip) && handle.X<0 && tip.X>0,"rod follows the attached model's axis");
        Check(!StunRodContact.FindEnds(Vector3.Zero,new Vector3(.05f,.05f,.05f),Vector3.Zero,out handle,out tip),
              "invalid model dimensions admit no strike");
        Check(StunRodContact.SweepAllowed(Vector3.Zero,new Vector3(0,.08f,0),33) &&
              !StunRodContact.SweepAllowed(Vector3.Zero,new Vector3(0,.8f,0),33) &&
              !StunRodContact.SweepAllowed(Vector3.Zero,new Vector3(0,.08f,0),86) &&
              !StunRodContact.SweepAllowed(Vector3.Zero,Vector3.Zero,33),"rod rejects held pose, warps and stale samples");
        Check(StunRodContact.ActiveStroke(1000,0,1040) && !StunRodContact.ActiveStroke(1000,1000,1040) &&
              !StunRodContact.ActiveStroke(0,0,1040) && !StunRodContact.ActiveStroke(1000,0,1351) &&
              StunRodContact.ActiveStroke(1400,1000,1410),"only one hit per deliberate rod stroke");
        Console.WriteLine("19 melee weapon cue routes, fist and firearm isolation, and custom melee fallback passed.");
    }
    static void Main(string[] args){
        var phone=new BikeHandsetTask();
        Check(phone.Update(true,true)==BikeHandsetTask.Action.None && !phone.Requested,"preserve native phone");
        Check(phone.Update(false,true)==BikeHandsetTask.Action.None,"leave independent incoming call alone");
        Check(phone.Update(true,false)==BikeHandsetTask.Action.Start && phone.Requested,"request driver browsing task");
        Check(phone.Update(true,false)==BikeHandsetTask.Action.None && phone.Update(true,true)==BikeHandsetTask.Action.None,"single request while opening");
        Check(phone.Update(false,true)==BikeHandsetTask.Action.Stop && phone.Update(false,true)==BikeHandsetTask.Action.None,"single stow while ending");
        Check(phone.Update(false,false)==BikeHandsetTask.Action.None && !phone.Requested,"release bike handset");
        Check(phone.Update(true,false)==BikeHandsetTask.Action.Start,"reopen after stow");
        Console.WriteLine("Passed bike handset task start, independently owned call, stow and reopen.");
        var sprint=new StickSprint();
        Check(!sprint.Down(false,10) && sprint.Down(true,11) && sprint.Down(true,110) &&
              !sprint.Down(true,111) && !sprint.Down(true,175) && sprint.Down(true,176) &&
              !sprint.Down(true,600) && sprint.Down(true,800) && !sprint.Down(false,801) &&
              sprint.Down(true,802),"full stick must produce fresh sprint edges at normal and low frame rates");
        uint pistol=(uint)GTA.WeaponHash.Pistol, unarmed=(uint)GTA.WeaponHash.Unarmed;
        string foot=GtavxrPsvr2Crouch.PictureContext(0,0,null,unarmed,true,unarmed);
        Check(foot.StartsWith("vehicle=on_foot equipped_weapon=Unarmed(0xA2719263)"),"unarmed picture on foot");
        string bike=GtavxrPsvr2Crouch.PictureContext(42,(uint)GTA.VehicleHash.Bati,"BATI",pistol,true,unarmed);
        Check(bike.Contains("vehicle=Bati(") && bike.Contains("vehicle_handle=42") &&
              bike.Contains("equipped_weapon=Unarmed(") && bike.Contains("selected_weapon=Pistol("),"bike picture with holstered selection");
        string custom=GtavxrPsvr2Crouch.PictureContext(13,0x11111111,"ADDONCAR",0x22222222,false,0);
        Check(custom.Contains("ADDONCAR(0x11111111)") && custom.Contains("equipped_weapon=unavailable") &&
              custom.Contains("unknown(0x22222222)"),"unlisted models and unreadable weapon");
        Check(GtavxrPsvr2Crouch.PictureContext(0,0,null,pistol,true,pistol).Contains("equipped_weapon=Pistol(0x1B06D571)"),"armed picture on foot");
        var feedback=new WeaponShotFeedback();
        Check(feedback.Observe(1,11,false,0,10,false,100,85)==0 &&
              feedback.Observe(1,11,false,2,10,false,110,85)==0,"drawing and trigger pressure alone");
        Check(feedback.Observe(1,11,false,2,9,false,120,85)==2 &&
              feedback.Observe(1,11,false,2,9,true,135,85)==0 &&
              feedback.Observe(1,11,false,2,8,true,205,85)==2,"one right pulse per actual round");
        Check(feedback.Observe(1,11,false,0,10,false,320,85)==0 &&
              feedback.Observe(1,11,false,1,10,false,400,85)==0 &&
              feedback.Observe(1,11,false,0,9,true,412,85)==1,"reload and left tap reported after release");
        Check(feedback.Observe(1,11,true,0,8,false,520,85)==0 &&
              feedback.Observe(1,11,true,2,7,false,530,85)==2,"vehicle shot");
        Check(feedback.Observe(1,12,false,0,1,false,630,85)==0 &&
              feedback.Observe(1,12,false,2,1,false,650,85)==0,"swap and dry trigger");
        Check(feedback.Observe(1,12,false,3,0,true,700,85)==3 &&
              WeaponShotFeedback.GripHand(.19f,.04f)==2 && WeaponShotFeedback.GripHand(.04f,.19f)==1 &&
              WeaponShotFeedback.GripHand(.07f,.08f)==2,"both triggers use actual grip or overlapping right grip");
        Console.WriteLine("Passed shot evidence, right and left recoil, automatic fire, reload, swap and driving.");
        GTA.Control drive;float amount;
        Check(DriverShotTrigger.DriveControl(1,GTA.VehicleType.Bicycle,out drive,out amount) && drive==GTA.Control.VehiclePushbikePedal && amount==1 &&
              DriverShotTrigger.DriveControl(-1,GTA.VehicleType.Bicycle,out drive,out amount) && drive==GTA.Control.VehiclePushbikeRearBrake &&
              DriverShotTrigger.DriveControl(.56f,GTA.VehicleType.Automobile,out drive,out amount) && drive==GTA.Control.VehicleAccelerate && Math.Abs(amount-.5f)<.001f &&
              DriverShotTrigger.DriveControl(-1,GTA.VehicleType.Automobile,out drive,out amount) && drive==GTA.Control.VehicleBrake &&
              DriverShotTrigger.DriveControl(1,GTA.VehicleType.Motorcycle,out drive,out amount) && drive==GTA.Control.VehicleAccelerate &&
              DriverShotTrigger.DriveControl(1,GTA.VehicleType.Boat,out drive,out amount) && drive==GTA.Control.VehicleAccelerate &&
              DriverShotTrigger.DriveControl(-1,GTA.VehicleType.Helicopter,out drive,out amount) && drive==GTA.Control.VehicleFlyThrottleDown &&
              DriverShotTrigger.DriveControl(1,GTA.VehicleType.Submarine,out drive,out amount) && drive==GTA.Control.VehicleSubThrottleUp &&
              !DriverShotTrigger.DriveControl(.1f,GTA.VehicleType.Bicycle,out drive,out amount) &&
              !DriverShotTrigger.DriveControl(2,GTA.VehicleType.Bicycle,out drive,out amount),"equipped bike pedal, throttle, brake and neutral");
        WeaponFire();
        Bicycle(false);Bicycle(true);
        if(args.Length>1)SingleSeat(args[1]);
        if(args.Length>0)RideSeatGeometry(args[0]);
        RebuildChildPose();
        RecordedBatiCoordinate();
        ShoulderDiagnostic();
        Captured(V(0.03630f,-0.27530f,0.61770f),
            V(0.07675f,0.18695f,0.74605f),
            V(0.09540f,0.41492f,0.87222f),
            V(0.00356f,0.02942f,0.81758f),
            V(-0.12660f,0.14640f,0.79380f),
            V(0.27460f,0.11740f,0.71390f),
            V(-0.27880f,0.39910f,0.50720f),
            V(0.27900f,0.39910f,0.50720f));
        Captured(V(0.03650f,-0.27500f,0.61750f),
            V(0.07640f,0.18805f,0.73985f),
            V(0.09410f,0.41693f,0.86324f),
            V(0.07008f,0.00827f,0.85721f),
            V(-0.12700f,0.14710f,0.78670f),
            V(0.27400f,0.11750f,0.70830f),
            V(-0.27890f,0.39920f,0.50760f),
            V(0.27890f,0.39930f,0.50760f));
        Vector3 eye=V(.01055f,.0547f,.80982f);
        Vector3 left=V(-.0744f,.0024f,1.0583f),right=V(.3363f,-.0002f,.9422f);
        Vector3 gl=V(-.2789f,.3992f,.5072f),gr=V(.2789f,.3992f,.5073f);
        Check(!BikeBodyPose.Fits(left,right,eye,gl,gr,.533f,.533f),"reject captured Bati shoulders");
        Vector3 drop=V(0,0,.33f);
        Check(BikeBodyPose.Fits(left-drop,right-drop,eye,gl,gr,.533f,.533f),"accept reachable shoulders below eyes");
        Check(!BikeBodyPose.Fits(left-drop,right,eye,gl,gr,.533f,.533f),"both shoulders must clear the eyes");
        Check(!BikeBodyPose.Fits(left-drop,right-drop,eye,gl,gl,.533f,.533f),"reject missing second grip");
        Check(!BikeBodyPose.Fits(left-drop,right-drop,eye,gl-V(0,1.15f,0),gr,.533f,.533f),"reject unreachable left grip");
        var wrist=V(-.28f,.36f,.55f);var knuckle=wrist+V(.01f,.08f,-.03f);
        var target=BikeBodyPose.WristTarget(gl,wrist,knuckle);
        Check((target+(knuckle-wrist)*.5f-gl).Length()<1e-5f,"target palm center");
        Vector3 testedEye=V(.0701f,.0083f,.8572f),testedHead=V(.0941f,.3268f,.7895f);
        Check(!BikeBodyPose.FaceFits(testedHead,testedEye),"reject the second captured bike despite shoulder clearance");
        Check(BikeBodyPose.FaceFits(testedEye,testedEye),"coincident eyes");
        Check(!BikeBodyPose.FaceFits(V(float.NaN,0,0),testedEye),"missing head cannot validate a fit");
        Vector3 bias=Vector3.Zero;
        for(int i=0;i<120;i++)bias=BikeBodyPose.ContactBias(bias,V(0,.049f,-.029f),.04f);
        Check(bias.Y>0 && bias.Z<0 && bias.Length()<=.05001f,"bounded signed palm correction");
        Check(BikeBodyPose.ContactBias(bias,V(.3f,0,0),.04f)==Vector3.Zero,"discard discontinuous target");
        Check(BikeBodyPose.DictionaryFor(0)==null,"unknown layout");
        Check(GtavxrPsvr2Crouch.UsesHandlebars(false,true,false) &&
              !GtavxrPsvr2Crouch.UsesHandlebars(false,false,false) &&
              GtavxrPsvr2Crouch.UsesHandlebars(true,false,false) &&
              GtavxrPsvr2Crouch.UsesHandlebars(false,false,true),"quadbike must use handlebars independently of the game's bike classification");
        Check(GtavxrPsvr2Crouch.UsesQuadBars(0x11F58A5Au,false) &&
              !GtavxrPsvr2Crouch.UsesQuadBars(0x806B9CC3u,false),"route the Stryder's real handlebars without classifying the Bagger as a quad");
        Check(BikeBodyPose.DictionaryFor(unchecked((int)0xA9178944u))=="veh@bike@quad@front@base" &&
              BikeBodyPose.DictionaryFor(0x286D4BA9)=="veh@bike@quad@front@base","quadbike riding clips");
        Console.WriteLine("Recorded Bati, bilateral clearance, grip geometry and wrist targeting passed.");
    }
}
