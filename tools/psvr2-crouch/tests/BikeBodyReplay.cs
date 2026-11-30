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
    static void Main(string[] args){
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
        Console.WriteLine("Recorded Bati, bilateral clearance, grip geometry and wrist targeting passed.");
    }
}
