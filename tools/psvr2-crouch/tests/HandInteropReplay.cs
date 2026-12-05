using System;
using System.Runtime.InteropServices;
using GTA.Math;

// Compile beside Psvr2Crouch.cs and run with the isolated hand_interop_probe DLL.
class HandInteropReplay {
    [DllImport("GtavxrBikePose105.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern void ArmHandReplay105();
    [DllImport("GtavxrBikePose105.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int ReadHandReplay105([Out] float[] xyz);
    static void CheckHands(uint model,int held,Matrix toPed,Vector3 l,Vector3 r,Vector3 lTrim,Vector3 rTrim){
        FixedViewRider.PublishBars(17,model,held,toPed,l,r);
        float[] xyz=new float[6];
        if(ReadHandReplay105(xyz)!=held)throw new Exception("Latch mask changed at the ABI");
        Vector3 left=toPed.TransformPoint((held&1)!=0 ? l+lTrim : l);
        Vector3 right=toPed.TransformPoint((held&2)!=0 ? r+rTrim : r);
        if((new Vector3(xyz[0],xyz[1],xyz[2])-left).Length()>1e-6f ||
           (new Vector3(xyz[3],xyz[4],xyz[5])-right).Length()>1e-6f)
            throw new Exception("Wrong native target for model "+model.ToString("X8")+" mask "+held);
    }
    static void Main(){
        ArmHandReplay105();
        Vector3 l=new Vector3(-.341f,.192f,.547f),r=new Vector3(.357f,.218f,.519f);
        Matrix toPed=Matrix.RotationX(.37f)*Matrix.Translation(new Vector3(.07f,-.12f,.22f));
        foreach(int held in new[]{0,1,3,2,0}){
            foreach(uint model in new uint[]{0xF9300CC5,0x63ABADE7,0x05283265,0x17420102,0}){
                CheckHands(model,held,Matrix.Identity,l,r,Vector3.Zero,Vector3.Zero);
                CheckHands(model,held,toPed,l,r,Vector3.Zero,Vector3.Zero);
            }
            foreach(bool turned in new[]{false,true}){
                var steer=Matrix.RotationZ(turned ? .41f : 0f);
                var left=steer.TransformPoint(new Vector3(-.35f,.24f,.52f));
                var right=steer.TransformPoint(new Vector3(.35f,.24f,.52f));
                CheckHands(0x806B9CC3,held,toPed,left,right,steer.TransformVector(new Vector3(.012f,-.020f,-.020f)),
                           steer.TransformVector(new Vector3(-.012f,-.020f,-.020f)));
                CheckHands(0x81E38F7F,held,toPed,left,right,steer.TransformVector(new Vector3(.010f,-.016f,-.030f)),
                           steer.TransformVector(new Vector3(-.010f,-.016f,-.030f)));
            }
        }
        FixedViewRider.PublishBars(17,0,1,toPed,l,r,true);
        if(ReadHandReplay105(new float[6])!=5)throw new Exception("Weapon hand or left grip lost across managed/native boundary");
        FixedViewRider.PublishBars(17,0,3,toPed,l,r);
        if(ReadHandReplay105(new float[6])!=3)throw new Exception("Weapon ownership survived holster");
        Console.WriteLine("Managed-to-native XYZ passed for corrected and reference bikes, all latch masks, turned bars and tilted rider frame. Vector3 stride "+Marshal.SizeOf(typeof(Vector3)));
    }
}
