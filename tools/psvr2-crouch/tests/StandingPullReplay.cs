using System;
using GTA.Math;

class StandingPullReplay {
    static void Main(){
        foreach(int side in new[]{-1,1}){
            Vector3 offset=new Vector3(.006f,-.035f,.01f);
            Vector3 last=offset;
            // Move sideways 23 cm, hold there, return through the start, then
            // overextend. A correction must never reverse controller movement.
            for(int i=0;i<=120;i++){
                float x=i<40?.23f*i/40f:i<50?.23f:i<90?.23f*(90-i)/40f:-(i-90)*.02f;
                Vector3 controller=new Vector3(side*x,0,0),npc,shift;
                bool held=GtavxrPedTouch.PullTargets(controller,offset,out npc,out shift);
                Vector3 displayed=controller+shift;
                if(i>0 && (displayed-last).Length()>.022f)throw new Exception("discontinuous display");
                if(Math.Abs(x)<=.35f && (npc-controller).Length()>.00001f)throw new Exception("pull lost tracking");
                if(held!=(Math.Abs(x)<=.55f) || npc.Length()>.3501f)throw new Exception("grip limit");
                if(Math.Abs(x)>.35f && shift.Length()>.00001f)throw new Exception("overextension pulled the hand back");
                last=displayed;
            }
        }
        Console.WriteLine("PASS left/right 23 cm lateral pull, dwell, reversal, overextension and detach.");
    }
}
