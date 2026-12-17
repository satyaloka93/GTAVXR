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
        var regularHinge=Matrix.Translation(.199424f,-.003891f,.078981f);
        Check(PhysicalMeleeAudio.RailLeverFeed(17,19,0,19) && !PhysicalMeleeAudio.RailLeverFeed(19,17,0,19) &&
              !PhysicalMeleeAudio.RailLeverFeed(17,19,1,19) && !PhysicalMeleeAudio.RailLeverFeed(17,19,0,0) &&
              !PhysicalMeleeAudio.RailLeverFeed(0,19,0,19) && !PhysicalMeleeAudio.RailLeverFeed(17,17,0,19),
              "railgun recorded empty lever pickup stages a round only once");
        Check(PhysicalMeleeAudio.RailLoadAccepted(97,129) && !PhysicalMeleeAudio.RailLoadAccepted(97,17) &&
              PhysicalMeleeAudio.RailLoadAccepted(17,161),"railgun physical insertion and quick reload");
        Check(!PhysicalMeleeAudio.RailLoadAccepted(97,65) && !PhysicalMeleeAudio.RailLoadAccepted(129,17) &&
              !PhysicalMeleeAudio.RailLoadAccepted(17,17) && !PhysicalMeleeAudio.RailLoadAccepted(0,161),
              "railgun drop, timeout, idle and initial equip cannot load a round");
        Check(PhysicalMeleeAudio.ValidFeedHinge(true,regularHinge) && !PhysicalMeleeAudio.ValidFeedHinge(false,regularHinge),"regular MG uses its own tray hinge");
        Check(PhysicalMeleeAudio.MgBoltGuide(17,17,0,50),"loaded box, closed cover, empty chamber");
        Check(!PhysicalMeleeAudio.MgBoltGuide(17,17,.85f,50),"cover still open");
        Check(!PhysicalMeleeAudio.MgBoltGuide(17,19,0,50),"holding cover");
        Check(PhysicalMeleeAudio.MgBoltGuide(19,21,0,50),"charging handle held");
        Check(!PhysicalMeleeAudio.MgBoltGuide(25,25,0,50),"chamber already loaded");
        Check(!PhysicalMeleeAudio.MgBoltGuide(65,17,0,50),"box still in hand");
        Check(!PhysicalMeleeAudio.MgBoltGuide(17,17,0,0),"empty box");
        Check(PhysicalMeleeAudio.MgBoltGuide(17,1,0,50),"coverless magazine-fed weapon");
        var bike=new DriverShotTrigger();
        Check(!bike.Update(42,11,62,true,1,200) && !bike.Update(42,11,30,true,10,200),"draw fired");
        Check(!bike.Update(42,11,28,true,20,200) && bike.Update(42,11,30,true,30,200),"released then deliberate bike shot");
        Check(!bike.Update(42,11,30,true,100,200) && bike.Update(42,11,30,true,230,200),"weapon shot interval");
        Check(!bike.Update(42,11,30,false,500,200) && !bike.Update(42,11,30,true,520,200),"tracking loss fired");
        Check(!bike.Update(42,11,28,true,530,200) && !bike.Update(42,12,30,true,550,200),"weapon swap fired");
        // Two passenger attempts drained the pistol before the SMG was selected.
        // The vehicle input path must never queue another reload on a partial clip.
        var passengerClock=new VehicleShotCadence();
        var passengerInput=new DriverShotTrigger();
        Check(!passengerInput.Update(132111,1,4,true,425490,0),"passenger neutral");
        passengerClock.RecordShotRequest(425510);
        int tries=0;
        for(int t=425520;t<=427220;t+=10){
            bool down=passengerInput.Update(132111,1,6,true,t,0);
            if(passengerClock.NeedsReloadInput(t,down,false))++tries;
        }
        Check(tries==1,"one reload input for an empty passenger pistol");
        passengerClock.MagazineLoaded();
        Check(passengerClock.Due(427223,375),"pistol available after refill");
        passengerClock.RecordShotRequest(427223);
        Check(!passengerClock.Due(427224,375),"respect pistol interval");
        passengerClock.Reset();passengerInput.Reset();
        Check(!passengerInput.Update(132111,2,6,true,459503,0),"held trigger across selection");
        Check(!passengerInput.Update(132111,2,4,true,459603,0),"released trigger on new selection");
        for(int t=460248;t<461448;t+=100){
            Check(passengerInput.Update(132111,2,6,true,t,0) && passengerClock.Due(t,100),"passenger held input when game reports ready");
            passengerClock.RecordShotRequest(t);
        }
        Console.WriteLine("PASS passenger empty pistol, bounded reload, selection and held input");
        var smg=new VehicleShotCadence();
        Check(smg.Due(1000,100),"first SMG shot");
        smg.RecordShotRequest(1000);
        Check(!smg.Due(1033,100) && smg.Due(1100,100),"respect full weapon interval");
        Check(!smg.NeedsReloadInput(1110,true,false) && !smg.NeedsReloadInput(2111,true,false),"allow normal autoreload");
        Check(!smg.NeedsReloadInput(2400,true,true) && !smg.NeedsReloadInput(2450,false,false),"no reload edge while reloading or trigger released");
        Check(smg.NeedsReloadInput(2500,true,false) && !smg.NeedsReloadInput(4000,true,false),"one fallback edge per empty magazine");
        smg.MagazineLoaded();
        Check(smg.Due(4010,100) && !smg.NeedsReloadInput(4500,true,false) && smg.NeedsReloadInput(5710,true,false),"second magazine");
        var guard = new DrivingFireGuard();
        Check(!guard.ObserveFrame(foot) && !guard.CheckOnFoot,"ordinary on-foot control");
        Check(!guard.ObserveFrame(car) && !guard.CheckOnFoot,"ordinary driver controls");
        Check(guard.ObserveFrame(car|aim|left),"braking does not fire");
        Check(guard.ObserveFrame(car|aim|chord|right),"draw chord does not fire");
        Check(!guard.ObserveFrame(0) && !guard.CheckOnFoot,"no input during transition");
        Check(!guard.ObserveFrame(foot|right) && guard.CheckOnFoot && guard.BlockOnFoot(foot|right),"car trigger held through exit");
        Check(!guard.BlockOnFoot(foot|left|right),"independent fresh trigger");
        Check(!guard.BlockOnFoot(foot),"release restores native reload immediately");
        foreach(int state in new[]{foot|right,foot|right,foot,foot|left,foot})
            Check(!guard.ObserveFrame(state) && !guard.CheckOnFoot,"native fire, swap and reload after exit");
        guard.ObserveFrame(car|aim);
        Check(!guard.ObserveFrame(foot|right) && !guard.CheckOnFoot,"fresh trigger on neutral car exit");
        guard.ObserveFrame(car|aim|right);
        Check(!guard.ObserveFrame(foot|right) && guard.CheckOnFoot && guard.BlockOnFoot(foot|right),"next drive guards its own trigger");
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
        Check(CarDrawCheck.ModelMatches(0x5778A9B1u,0x5778A9B1u) &&
            CarDrawCheck.ModelMatches(0x467B93FEu,0x5778A9B1u) &&
            !CarDrawCheck.ModelMatches(0xC103D44Au,0x5778A9B1u) && !CarDrawCheck.ModelMatches(0,0),
            "resident Micro SMG cannot fire for selected pistol; both pistol drawables accepted");
        var seats=new DriverSeatContinuity();
        Check(seats.Observe(0,9,21,9,-3)==1 && seats.Observe(100,9,21,0,-1)==1 &&
              seats.Observe(451,9,21,0,-1)==0,"bounded driver seat attachment continuity");
        Check(seats.Observe(500,9,21,9,-3)==1 && seats.Observe(510,9,21,0,0)==2 &&
              seats.Observe(520,9,21,0,-1)==0,"actual passenger transfer clears driver");
        Check(seats.Observe(600,9,21,9,-3)==1 && seats.Observe(605,10,21,0,-1)==0 &&
              seats.Observe(610,9,22,0,-1)==0,"driver identity must match");
        foreach(int car in new int[]{0,21}){
            var wheel=new WheelChoice();
            wheel.Observe(10,9,car,11,1,11,11,car!=0);
            wheel.Observe(20,9,car,11,1,11,22,car!=0);
            wheel.Observe(30,9,car,11,1,22,33,car!=0);
            Check(wheel.Release(40,9,car,11)==0 && wheel.Release(145,9,car,11)==33 &&
                  wheel.Release(150,9,car,11)==0,"latest same-sector weapon after native commit grace");
            wheel.Observe(200,9,car,11,1,11,11,car!=0);
            wheel.Observe(210,9,car,11,1,22,22,car!=0);
            wheel.Observe(220,9,car,11,2,44,44,car!=0);
            Check(wheel.Release(240,9,car,11)==0 && wheel.Release(345,9,car,11)==(car!=0 ? 44u : 0u) && !wheel.Active,"different final category supersedes cycle");
            wheel.Observe(300,9,car,11,1,11,11,car!=0);wheel.Observe(310,9,car,11,1,22,22,car!=0);
            wheel.Release(320,9,car,11);
            Check(wheel.Release(425,9,car,99)==0,"external selection wins");
            wheel.Observe(500,9,car,11,1,11,11,car!=0);wheel.Observe(515,9,car,11,1,22,22,car!=0);
            Check(wheel.Release(520,10,car,11)==0 && !wheel.Active,"actor change cancels wheel correction");
        }
        var cross=new WheelChoice();
        cross.Observe(100,9,21,11,1,11,11,true);cross.Observe(125,9,21,11,2,44,44,true);
        cross.Release(135,9,21,11);
        Check(cross.Release(240,9,21,11)==44,"drawn driver commits new category");
        cross.Observe(300,9,21,11,1,11,11);cross.Observe(325,9,21,11,1,22,22);
        Check(cross.Release(335,9,21,11)==0 && !cross.Active,"wheel never draws a holstered driver weapon");
        Console.WriteLine("PASS on-foot and driver same-sector selection, superseded selections and seat handoff");
        var draw=new CarDrawCheck();
        int drawStart=int.MaxValue-200;
        Check(draw.Poll(drawStart)==0 && draw.Poll(unchecked(drawStart+599))==0 &&
            draw.Poll(unchecked(drawStart+600))==1 && draw.Poll(unchecked(drawStart+2000))==0,"one delayed draw check across tick wrap");
        Check(!CarDrawCheck.Matches(0x1B06D571u,0x13532244u,true,true) &&
            !CarDrawCheck.Matches(0x1B06D571u,0x1B06D571u,false,true) &&
            !CarDrawCheck.Matches(0x1B06D571u,0x1B06D571u,true,false) &&
            CarDrawCheck.Matches(0x1B06D571u,0x1B06D571u,true,true),"vehicle switch needs current visible selection and clip");
        draw.Recheck(2300);
        Check(draw.HoldAim(2300) && draw.HoldAim(2499) && !draw.HoldAim(2500),"native aim recovery is bounded");
        Check(draw.Poll(2400)==0 && draw.Poll(2900)==2 && draw.Poll(5000)==0,"one readback after native equip");
        draw.Reset();Check(draw.Poll(6000)==0 && draw.Poll(6600)==1,"fresh draw after holster or seat change");
        // PCJ drive-by advanced the face from 4.5 to 16 cm ahead of the eye.
        // Test the correction with a rotated, moving rider frame and GTA's changed root pose.
        Matrix toBike=Matrix.RotationZ(.42f)*Matrix.Translation(V(.05f,-.24f,.41f));
        Matrix riding=Matrix.RotationX(.17f)*Matrix.Translation(V(0,-.09f,.75f));
        Matrix aiming=riding*Matrix.RotationX(-.2f)*Matrix.Translation(V(0,.115f,.04f));
        Matrix animatedPed=aiming*Matrix.Invert(toBike);
        Matrix bodyChange=FixedViewRider.ChangeToRidingRoot(animatedPed*toBike,riding);
        foreach(Vector3 point in new[]{Vector3.Zero,V(.19f,.01f,.12f),V(-.19f,.03f,.13f)}){
            Vector3 result=(animatedPed*toBike*bodyChange).TransformPoint(point);
            Check((result-riding.TransformPoint(point)).Length()<.0001f,"drive-by preserves mounted root and collar orientation");
        }
        for(int flags=0;flags<128;flags++)
            Check(StoryInteractions.ShowroomPlayable((flags&1)!=0,(flags&2)!=0,(flags&4)!=0,(flags&8)!=0,
                (flags&16)!=0,(flags&32)!=0,(flags&64)!=0)==(flags==3),"only live unobstructed showroom");
        Check(StoryInteractions.StoreView(true,false,0)==5 && StoryInteractions.StoreView(true,true,0)==6 &&
            StoryInteractions.StoreView(false,true,10)==0 && StoryInteractions.StoreView(true,true,4000)==5,
            "only a confirmed, current, playable smash can hold walking");
        for(int bits=0;bits<8;bits++){
            bool safe=(bits&1)!=0,gameplay=(bits&2)!=0,control=(bits&4)!=0;
            foreach(uint age in new uint[]{0,3999,4000,8000}){
                var fixedTask=new StoryInteractions.ScenePlan(StoryInteractions.TaskKind.Stationary,safe,gameplay,control,age);
                Check(fixedTask.Native==(safe && age<4000) &&
                    fixedTask.Follow==(safe && gameplay && age<4000) &&
                    fixedTask.LockWalk==(bits==7 && age<4000),"stationary animation permissions and timeout");
                var interactive=new StoryInteractions.ScenePlan(StoryInteractions.TaskKind.Interactive,safe,gameplay,control,age);
                Check(interactive.Native==safe && !interactive.LockWalk && !interactive.Follow,"native axes during interactive task");
                var walking=new StoryInteractions.ScenePlan(StoryInteractions.TaskKind.None,safe,gameplay,control,age);
                Check(!walking.Native && !walking.Follow && !walking.LockWalk,"return to walking on end");
            }
        }
        var selector=new StoryInteractions.Selector();
        Check(!selector.Update(0,12,true,true,true,false,false,false),"no selector takeover for ordinary Down");
        Check(!selector.Update(100,12,true,true,true,false,false,false),"still waiting for HUD");
        Check(selector.Update(140,12,true,true,true,false,true,false),"free roam HUD");
        Check(selector.Update(215,12,true,true,false,false,false,false),"one missing game sample");
        Check(!selector.Update(255,12,true,true,false,false,false,false),"stale confirmation releases selector");
        Check(!selector.Update(270,12,true,true,true,true,true,true),"canceled until release");
        selector.Reset();
        Check(selector.Update(300,12,true,true,false,true,false,false),"explicit prompt before native Down");
        Check(!selector.Update(310,13,true,true,true,true,true,true),"actor change cancels");
        Check(!selector.Update(320,13,false,true,true,true,true,true),"release");
        for(int t=340;t<=560;t+=20)
            Check(selector.Update(t,13,true,true,true,false,false,true)==(t>=540),"held mission selector without HUD");
        Check(!selector.Update(570,13,true,false,true,true,true,true),"pause or task cancels");
        selector.Reset();
        Check(selector.Update(590,13,true,true,true,true,false,false) &&
            !selector.Update(750,13,true,true,true,true,false,false),"stale XR delivery");
        selector.Reset();
        Check(!selector.Update(800,0,true,true,true,true,true,true),"missing actor");
        var handback=new StoryInteractions.Recovery();
        handback.Delivered(0);
        handback.NewActor();
        for(int t=100;t<950;t+=50)handback.Observe(t,false,.1f,1.9f,.7f,1.3f,-.5f);
        Check(handback.Pending,"new actor does not inherit old recenter suppression");
        handback.Scene(true);
        Check(!handback.Pending,"clip cancels pending origin change");
        handback.Scene(false);
        Check(!handback.Observe(960,false,.05f,.1f,.7f,.1f,-.9f),"healthy return needs no recenter");
        Console.WriteLine("PASS stationary and interactive scenes, handback, actor change, switch prompts, stale and canceled controls");
        var tutorial=new StoryInteractions.TutorialWheel();
        var vault=new Vector3(5296.688f,-5188.161f,83.523f);
        Check(StoryInteractions.SwitchPrompt(true,true,false,false,vault) &&
            StoryInteractions.SwitchPrompt(true,false,true,true,vault) &&
            !StoryInteractions.SwitchPrompt(false,true,true,true,vault) &&
            !StoryInteractions.SwitchPrompt(true,false,true,false,vault) &&
            !StoryInteractions.SwitchPrompt(true,false,true,true,new Vector3(5308.96f,-5207.28f,83.52f)),
            "only the prologue character tutorial");
        for(int t=0;t<700;t+=20)
            Check(tutorial.Select(t,true,65536)==(t>=400) && tutorial.Active,"acknowledge Down, then choose Trevor");
        Check(!tutorial.Select(705,true,0) && !tutorial.Active,"release is owned by GTA");
        Check(!tutorial.Select(710,true,65536) && !tutorial.Select(750,false,65536) && !tutorial.Active,"pause cancels");
        Check(!tutorial.Select(800,true,65536) && !tutorial.Select(1350,true,65536),"stale press never commits");
        Console.WriteLine("PASS Prologue selector hold, release, pause, stale input and mission boundaries");
        var cases=new StoryInteractions.Recovery();
        for(int i=0;i<3;i++){
            int start=1000+3000*i;
            cases.Scene(true);
            for(int t=start;t<start+700;t+=60)
                Check(!cases.Observe(t,true,.13f,1.69f,.71f,1.63f,-.46f,1.69f,1.65f),"no recenter during smash");
            cases.Scene(false);
            for(int t=start+750;t<start+1450;t+=60)
                cases.Observe(t,true,.13f,.03f,.64f,.1f,-.91f,2.31f,2.26f);
            Check(cases.Pending,"detect persistent raw drift after control returns");
            cases.Delivered(start+1460);
            for(int t=start+1500;t<start+2200;t+=60)
                Check(!cases.Observe(t,true,.22f,3.4f,.64f,3.45f,-.32f),"no loop after handback");
            for(int t=start+2220;t<start+3000;t+=60)
                Check(!cases.Observe(t,true,.22f,.15f,.64f,.1f,-.91f),"realigned");
        }
        for(int t=10000;t<11000;t+=60)
            Check(!cases.Observe(t,true,.42f,.42f,.67f,.38f,-.82f,.46f,.04f),"physical lean after handback");
        var origin=new StoryInteractions.Recovery();
        for(int t=0;t<1200;t+=60){
            Check(!origin.Observe(t,true,.31f,.12f,.61f,.10f,-.905f),"standing at case");
        }
        // Recorded store samples after the first case and later in the same aisle.
        Check(!origin.Observe(1200,true,.31f,.83f,.65f,.89f,-.67f),"single abnormal step");
        Check(!origin.Observe(1260,true,.31f,.88f,.65f,.94f,-.66f),"short movement");
        Check(!origin.Observe(1380,true,.31f,2.1f,.64f,2.14f,-.43f),"not settled yet");
        Check(origin.Observe(1500,true,.31f,4.70f,.66f,4.76f,-.27f),"store drift");
        origin.Delivered(1510);
        for(int t=1560;t<6600;t+=60)
            Check(!origin.Observe(t,true,.31f,3.1f,.67f,3.15f,-.3f),"no persistent recenter loop");
        for(int t=6600;t<7300;t+=60)
            Check(!origin.Observe(t,true,.31f,.11f,.67f,.1f,-.9f),"healthy reset");
        origin.Leave();
        for(int t=7300;t<8200;t+=60)
            Check(!origin.Observe(t,false,.95f,1.1f,.64f,1f,-.54f),"actual room movement");
        origin.Leave();
        for(int t=8300;t<8830;t+=60)
            Check(!origin.Observe(t,false,.2f,.18f,28f,.14f,-.9f),"wait for stable control");
        Check(origin.Observe(8890,false,.2f,.2f,28f,.14f,-.9f),"vertical spawn error");
        origin.Leave();
        Check(!origin.Observe(10000,false,.2f,4f,.65f,4f,-.39f),"new actor transition begins cleanly");
        for(int t=10060;t<10700;t+=60)
            origin.Observe(t,false,1.72f,5.6f,.6f,5.4f,-.26f);
        Check(origin.Pending,"stale tracking reference on handback");
        origin.Leave();
        for(int t=11000;t<11900;t+=60)
            Check(!origin.Observe(t,false,1.72f,1.76f,.6f,1.75f,-.89f),"room walking on handback");
        Console.WriteLine("PASS story origin, store recovery, real room movement, transition and duplicate guards");
        var store=new StoryInteractions();
        Check(StoryInteractions.InsideStore(V(-628.1f,-233.5f,38)) &&
            StoryInteractions.InsideStore(V(-617.9f,-230.7f,38)) &&
            !StoryInteractions.InsideStore(V(-623,-233,56)) &&
            !StoryInteractions.InsideStore(V(-623,-233,32)), "showroom floor");
        Check(!store.Tap(true,true,false,false,1),"ignore held at entry");
        store.Tap(true,false,false,false,2);
        Check(!store.Tap(true,true,false,false,3) && !store.Tap(true,true,false,true,12) &&
            !store.Tap(true,true,false,false,50),"native action wins");
        store.Tap(true,false,false,false,60);
        Check(!store.Tap(true,false,true,false,70) && store.Tap(true,false,false,false,96) &&
            !store.Tap(true,false,false,false,108),"bridge short tap exactly once");
        Check(!store.Tap(true,true,false,false,150) && store.Tap(true,true,false,false,180) &&
            !store.Tap(true,true,false,false,200),"pad fallback once while held");
        store.Tap(true,false,false,false,205);
        store.Tap(true,true,false,false,210);
        store.Tap(false,false,false,false,220);
        Check(!store.Tap(true,true,false,false,250),"cancel across pause");
        store.Tap(true,false,false,false,260);
        store.Tap(true,true,false,false,270);
        Check(!store.Tap(true,false,false,false,410),"stale action discarded");
        Check(StoryInteractions.CaseAction(false,false,false,false)==225 &&
            StoryInteractions.CaseAction(true,false,false,false)==51 &&
            StoryInteractions.CaseAction(false,false,true,false)==0 &&
            StoryInteractions.CaseAction(true,false,false,true)==0,"correct prompt action");
        Check(StoryInteractions.FilmView(false,false,true,false,true,false,false,true,false) &&
            StoryInteractions.FilmView(false,false,false,true,false,false,false,false,false) &&
            StoryInteractions.FilmView(false,false,true,false,false,true,true,true,false),"filming under control lock");
        Check(!StoryInteractions.FilmView(true,false,true,true,true,false,true,true,true) &&
            !StoryInteractions.FilmView(false,true,true,true,true,false,true,true,true) &&
            !StoryInteractions.FilmView(false,false,false,false,true,false,true,false,false),"pause, approach and intro");
        Check(StoryInteractions.RetryView(true,true,false,0,0) &&
            !StoryInteractions.RetryView(true,false,false,0,0) &&
            !StoryInteractions.RetryView(true,true,true,0,0) &&
            !StoryInteractions.RetryView(true,true,false,1,240) &&
            !StoryInteractions.RetryView(true,true,false,2,900),"bounded view retry");
        Check(StoryInteractions.Axis(0,false)==220 && StoryInteractions.Axis(1,false)==221 &&
            StoryInteractions.Axis(0,true)==218 && StoryInteractions.Axis(1,true)==219 &&
            StoryInteractions.Axis(2,false)==39,"both script layouts and zoom");
        {
            var casingLens=StoryInteractions.LensKind.Glasses;
            var video=StoryInteractions.LensKind.Video;
            var heli=StoryInteractions.LensKind.Helicopter;
            var phoneCam=StoryInteractions.LensKind.Snapmatic;
            foreach(var view in new[]{casingLens,video,heli,phoneCam}){
                Check(StoryInteractions.PadAxis(view,2,true)==39 &&
                    StoryInteractions.PadAxis(view,2,false)==39,"camera zoom survives inverted controls");
                Check(StoryInteractions.PadGroup(view)==((view==video || view==casingLens)?2:0),"camera input group");
            }
            Check(StoryInteractions.PadAxis(casingLens,0,true)==220 && StoryInteractions.PadAxis(casingLens,1,true)==221 &&
                  StoryInteractions.PadAxis(video,0,true)==218 && StoryInteractions.PadAxis(video,1,false)==221 &&
                  StoryInteractions.PadAxis(heli,0,false)==327 && StoryInteractions.PadAxis(heli,1,false)==328 &&
                  StoryInteractions.PadAxis(phoneCam,0,false)<0 && StoryInteractions.PadAxis(phoneCam,1,true)<0,
                  "casingLens framing independent of video layout, helicopter scan and native phone look");
            Check(StoryInteractions.GlassesActive(false,false,false,true,false,false,false,false,false) &&
                  StoryInteractions.GlassesActive(false,false,false,false,false,true,true,true,true) &&
                  !StoryInteractions.GlassesActive(false,false,true,true,false,true,true,true,true) &&
                  !StoryInteractions.GlassesActive(false,false,false,false,true,true,true,true,true) &&
                  !StoryInteractions.GlassesActive(false,false,false,false,false,true,true,true,false) &&
                  !StoryInteractions.GlassesActive(false,true,false,true,false,true,true,true,true) &&
                  !StoryInteractions.GlassesActive(true,false,false,true,false,true,true,true,true),
                  "casingLens after opening and after help, reject prompt, handback, remote view, car and pause");
            Check(StoryInteractions.PhonePreview(false,false,false,false,true,true,true) &&
                  !StoryInteractions.PhonePreview(false,true,false,false,true,true,true) &&
                  !StoryInteractions.PhonePreview(false,false,true,false,true,true,true) &&
                  !StoryInteractions.PhonePreview(false,false,false,true,true,true,true) &&
                  !StoryInteractions.PhonePreview(false,false,false,false,true,true,false) &&
                  !StoryInteractions.PhonePreview(false,false,false,false,true,false,true),
                  "phone preview excludes driving, calls, editor, hidden or disabled lens");
            Check(StoryInteractions.HeliPreview(false,true,true,true,true) &&
                  !StoryInteractions.HeliPreview(false,true,true,false,true) &&
                  !StoryInteractions.HeliPreview(false,true,true,true,false) &&
                  !StoryInteractions.HeliPreview(true,true,true,true,true),
                  "helicopter scan excludes pilot, idle and pause");
            Console.WriteLine("PASS camera zoom routing, active lenses and control handback");
        }
        Console.WriteLine("PASS Jewel Store floor, case button, video transition, stick routing");

        Check(GtavxrPsvr2Crouch.ResultAction(32|16|8,true,true,true,false)==215,"A routes to result continue");
        Check(GtavxrPsvr2Crouch.ResultAction(64,true,true,false,false)==216,"X routes to result expand");
        Check(GtavxrPsvr2Crouch.ResultAction(64,true,false,true,false)==216 &&
              GtavxrPsvr2Crouch.ResultAction(32,false,true,true,false)==215,"one result signal missing");
        Check(GtavxrPsvr2Crouch.ResultAction(32,true,false,false,false)==0 &&
              GtavxrPsvr2Crouch.ResultAction(32,false,true,false,false)==0 &&
              GtavxrPsvr2Crouch.ResultAction(64,false,false,true,false)==0 &&
              GtavxrPsvr2Crouch.ResultAction(32,true,true,true,true)==0 &&
              GtavxrPsvr2Crouch.ResultAction(96,true,true,true,false)==0 &&
              GtavxrPsvr2Crouch.ResultAction(16,true,true,true,false)==0,"unrelated or blocked result command");
        Console.WriteLine("PASS frontend endscreen 215/216, cached labels, inactive watcher, pause and unrelated buttons");
        var phone=new BikeHandsetTask();
        Check(phone.Update(true,true)==BikeHandsetTask.Action.None && !phone.Requested,"preserve native phone");
        Check(phone.Update(false,true)==BikeHandsetTask.Action.None,"leave independent incoming call alone");
        Check(phone.Update(true,false)==BikeHandsetTask.Action.Start && phone.Requested,"request driver browsing task");
        Check(phone.Update(true,false)==BikeHandsetTask.Action.None && phone.Update(true,true)==BikeHandsetTask.Action.None,"single request while opening");
        Check(phone.Update(false,true)==BikeHandsetTask.Action.Stop && phone.Update(false,true)==BikeHandsetTask.Action.None,"single stow while ending");
        Check(phone.Update(false,false)==BikeHandsetTask.Action.None && !phone.Requested,"release bike handset");
        Check(phone.Update(true,false)==BikeHandsetTask.Action.Start,"reopen after stow");
        Console.WriteLine("Passed bike handset task start, independently owned call, stow and reopen.");
        var climb=new ClimbApproach();
        var basePoint=new Vector3(3,5,7);
        for(int i=0;i<12;i++)
            Check(!climb.Update(7,i*100,true,basePoint+new Vector3(0,.15f*i,0),false),"clear walking changed heading");
        Check(!climb.Update(7,1200,true,basePoint,false) && !climb.Update(7,1300,true,basePoint,false) &&
            !climb.Update(7,1400,true,basePoint,false) && climb.Update(7,1500,true,basePoint,false),"stationary approach");
        Check(climb.Update(7,1600,true,basePoint,false) && !climb.Update(7,1610,false,basePoint,false),"stick release");
        Check(climb.Update(7,1620,false,basePoint,true) && !climb.Update(8,1630,true,basePoint,false) &&
            !climb.Update(8,2020,true,basePoint,false) && !climb.Update(0,2030,false,basePoint,false),"actor or timing transition");
        Console.WriteLine("PASS climb approach, free walking, ladder, release, pause and player switch");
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
