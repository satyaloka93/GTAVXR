// Isolated DLL for the managed ABI regression. No game objects or render hook.
#include "../native/bike_pose_105.cpp"

extern "C" __declspec(dllexport) void ArmHandReplay105() {
    hands.token=17;
}
extern "C" __declspec(dllexport) int ReadHandReplay105(float* xyz) {
    for(int h=0;h<2;++h){
        xyz[h*3]=hands.bars[h].x;
        xyz[h*3+1]=hands.bars[h].y;
        xyz[h*3+2]=hands.bars[h].z;
    }
    return int(hands.held) | (hands.weapon ? 4 : 0);
}
