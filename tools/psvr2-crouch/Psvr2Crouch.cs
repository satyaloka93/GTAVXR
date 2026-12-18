// Reports crouch, bike seat and animated handlebar positions to the PSVR2 bridge.
// Build: csc /t:library /platform:x64 /r:ScriptHookVDotNet3.dll Psvr2Crouch.cs  (C# 5, .NET Framework 4.8)
using System;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using GTA;
using GTA.Math;
using GTA.Native;

// This script never yields or waits. Run its native calls on the script domain
// thread to avoid bouncing between a private script thread and the game thread.
[ScriptAttributes(NoScriptThread = true)]
public class GtavxrPsvr2Crouch : Script
{
    // Already loaded by GTAVXR; resolved by module name. Missing export (stock bridge) = the script stays idle.
    [DllImport("gtavxr_native_openxr.dll", CallingConvention = CallingConvention.Cdecl)]
    static extern int GtavxrPsvr2SetCrouch1(int state);

    [DllImport("gtavxr_native_openxr.dll", CallingConvention = CallingConvention.Cdecl)]
    static extern int GtavxrPsvr2SetBikeGrips1(int vehicle, [In] float[] points);

    [DllImport("gtavxr_native_openxr.dll", CallingConvention = CallingConvention.Cdecl)]
    static extern int GtavxrPsvr2SetBikeContact1(int vehicle, int valid, [In] float[] errors);

    [DllImport("gtavxr_native_openxr.dll", CallingConvention = CallingConvention.Cdecl)]
    static extern int GtavxrPsvr2SetBikeGrips2(int vehicle, uint model, [In] float[] points);

    [DllImport("gtavxr_native_openxr.dll", CallingConvention = CallingConvention.Cdecl)]
    static extern int GtavxrPsvr2SetBikeGrips3(int vehicle, uint model, [In] float[] points, [In] float[] arms);

    [DllImport("gtavxr_native_openxr.dll", CallingConvention = CallingConvention.Cdecl)]
    static extern int GtavxrPsvr2SetBikeFace1(int bike, uint model, int eyes, float x, float y, float z);
    [DllImport("gtavxr_native_openxr.dll", CallingConvention = CallingConvention.Cdecl)]
    static extern int GtavxrPsvr2SetBikeFace2(int bike, uint model, int eyes, float x, float y, float z,
        float pivotZ, float shoulderZ, float barX, float barY, float barZ);
    bool worldFaceExport = true;
    Vector3 worldBars;
    readonly float[] shoulderZ = new float[2];
    int lastFaceAttempt;
    bool faceExport = true;

    // The bridge requests two settled samples on mount or when the Trainer requests a refit.
    void SampleFace(int bike, int ped, int now)
    {
        if (!faceExport || unchecked((uint)(now-lastFaceAttempt)) < 200) return;
        lastFaceAttempt=now;
        if (Function.Call<float>(Hash.GET_ENTITY_SPEED,bike) > .8f) return;
        int left=Function.Call<int>(Hash.GET_ENTITY_BONE_INDEX_BY_NAME,ped,"FB_L_Eye_000");
        int right=Function.Call<int>(Hash.GET_ENTITY_BONE_INDEX_BY_NAME,ped,"FB_R_Eye_000");
        bool eyes=false;
        Vector3 pivot=new Vector3();
        if (left>0 && right>0 && left!=right)
        {
            Vector3 a=Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE,ped,left);
            Vector3 b=Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE,ped,right);
            float span=(a-b).Length();
            eyes=span>.035f && span<.09f;
            pivot=(a+b)*.5f;
        }
        if (!eyes)
        {
            int head=Function.Call<int>(Hash.GET_PED_BONE_INDEX,ped,0x796E);
            if (head<=0) return;
            pivot=Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE,ped,head);
        }
        Vector3 local=Function.Call<Vector3>(Hash.GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS,bike,pivot.X,pivot.Y,pivot.Z);
        if (worldFaceExport)
        {
            try {
                GtavxrPsvr2SetBikeFace2(bike,bikeModel,eyes ? 1 : 0,local.X,local.Y,local.Z,
                    pivot.Z,Math.Max(shoulderZ[0],shoulderZ[1]),worldBars.X,worldBars.Y,worldBars.Z);
                return;
            } catch (EntryPointNotFoundException) { worldFaceExport=false; }
        }
        try { GtavxrPsvr2SetBikeFace1(bike,bikeModel,eyes ? 1 : 0,local.X,local.Y,local.Z); }
        catch (EntryPointNotFoundException) { faceExport=false; }
    }

    bool riderExport = true;
    int riderPed;
    uint riderModel;
    int lastLengthCheck, lastBoneLookup;
    bool missingArmBones;
    // Per arm: upper arm pivot, forearm pivot, wrist pivot. A bent sample gives the
    // character's own segment lengths before the host's extension policy can scale them.
    static readonly int[] armTags = { 0xB1C5, 0xEEEB, 0x49D9, 0x9D4D, 0x6E5C, 0xDEAD };
    readonly int[] armBones = new int[6];
    readonly float[] armLengths = new float[2];
    readonly float[] arms = new float[8]; // left/right shoulder XYZ in bike space and segment sum
    bool modelExport = true;
    uint bikeModel;
    bool contactExport = Environment.GetEnvironmentVariable("GTAVXR_DIAGNOSTIC") == "1";
    const int BikeSampleMs = 40; // bridge expires marker reports at 150 ms
    int lastSampleTime,lastFootAttempt,classifiedVehicle;
    bool cycleVehicle,quadVehicle,carVehicle;
    int wheelIndex=-1,reportedCar;
    bool wheelExport=true,wheelMeasured;
    EntityBone wheelBone;
    readonly float[] wheelGeometry=new float[6];
    readonly float[] wheelControls=new float[3],freePalms=new float[6];
    bool observeCarPalms,carPalmExport=true;
    readonly FixedViewRider carHands=new FixedViewRider();
    Vector3 wheelPivotLocal,wheelShaftLocal;
    bool wheelFrameKnown,carControlExport=true;
    Vehicle driverVehicle;
    float steeringLockDegrees,wheelTravelDegrees;

    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrCarControl1(int car,[Out] float[] values,int direct,float wheelTravelDegrees);
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrCarControl2(int car,[Out] float[] values,int direct,float travel,
        int palmMask,ulong drawTick,[In] float[] palms);
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrCarWheel1(int vehicle,int running,int measured,[In] float[] geometry);

    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrPsvr2FireInput1();
    // Trainer Grenade Throw Mode launches with a script shot, which spends no ammo; take one round per throw here.
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern uint GtavxrPsvr2ThrowShots1(out uint weapon);
    bool throwShotsExport = true, throwShotsKnown;
    uint throwShotsSeen;
    void ConsumeTrainerThrows()
    {
        if (!throwShotsExport) return;
        uint weapon, shots;
        try { shots = GtavxrPsvr2ThrowShots1(out weapon); }
        catch (EntryPointNotFoundException) { throwShotsExport = false; return; }
        catch (DllNotFoundException) { throwShotsExport = false; return; }
        if (!throwShotsKnown) { throwShotsKnown = true; throwShotsSeen = shots; return; }
        uint thrown = unchecked(shots - throwShotsSeen);
        throwShotsSeen = shots;
        if (thrown == 0 || thrown > 8) return;
        Ped ped = Game.Player.Character;
        if (ped == null || !ped.Exists() || !Function.Call<bool>(Hash.HAS_PED_GOT_WEAPON, ped, weapon, false)) return;
        int left = Function.Call<int>(Hash.GET_AMMO_IN_PED_WEAPON, ped, weapon) - (int)thrown;
        if (left > 0) Function.Call(Hash.SET_PED_AMMO, ped, weapon, left, false);
        else Function.Call(Hash.REMOVE_WEAPON_FROM_PED, ped, weapon);
    }
    // Trainer Grenade Throw Mode aim arc. The Trainer computes it; its own draw calls do not appear in VR.
    // Drawn three ways while we learn what the headset shows: markers/lines, a light at the landing spot,
    // and world props (balls along the arc, a cone at the landing spot), which render like any scene object.
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrPsvr2ThrowArc1([Out] float[] points,int max,out int landed);
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrPsvr2ThrowNote1([MarshalAs(UnmanagedType.LPStr)] string text);
    bool throwArcExport = true, throwNoteExport = true;
    readonly float[] throwArc = new float[3*96];
    const int ArcBalls = 12;
    readonly Prop[] arcBalls = new Prop[ArcBalls];
    Prop arcCone;
    bool arcShown;
    int arcNoteAt;
    static readonly Model ArcBallModel = new Model("prop_tennis_ball");
    static readonly Model ArcConeModel = new Model("prop_roadcone02b");
    void ThrowNote(string text)
    {
        if (!throwNoteExport) return;
        try { GtavxrPsvr2ThrowNote1(text); }
        catch (EntryPointNotFoundException) { throwNoteExport = false; }
        catch (DllNotFoundException) { throwNoteExport = false; }
    }
    Prop ArcProp(ref Prop prop, Model model, Vector3 at)
    {
        if (prop == null || !prop.Exists())
        {
            if (!model.IsLoaded) { model.Request(); return null; }
            prop = Prop.Create(model, at, false, false);
            if (prop == null) return null;
            prop.IsCollisionEnabled = false;
            prop.IsPositionFrozen = true;
        }
        prop.Position = at;
        prop.IsVisible = true;
        return prop;
    }
    void HideArcProps()
    {
        foreach (var ball in arcBalls) if (ball != null && ball.Exists()) ball.IsVisible = false;
        if (arcCone != null && arcCone.Exists()) arcCone.IsVisible = false;
    }
    void DeleteArcProps()
    {
        for (int i = 0; i < ArcBalls; ++i) { if (arcBalls[i] != null && arcBalls[i].Exists()) arcBalls[i].Delete(); arcBalls[i] = null; }
        if (arcCone != null && arcCone.Exists()) arcCone.Delete();
        arcCone = null;
        ArcBallModel.MarkAsNoLongerNeeded(); ArcConeModel.MarkAsNoLongerNeeded();
    }
    void DrawTrainerArc()
    {
        if (!throwArcExport) return;
        int count, landed;
        try { count = GtavxrPsvr2ThrowArc1(throwArc, 96, out landed); }
        catch (EntryPointNotFoundException) { throwArcExport = false; return; }
        catch (DllNotFoundException) { throwArcExport = false; return; }
        if (count < 2)
        {
            if (arcShown) { HideArcProps(); arcShown = false; }
            return;
        }
        int now = Environment.TickCount;
        if (!arcShown || unchecked(now - arcNoteAt) >= 1000)
        {
            ThrowNote(String.Format(CultureInfo.InvariantCulture, "companion arc count={0} landed={1} balls={2} cone={3}",
                count, landed, Array.FindAll(arcBalls, b => b != null && b.Exists()).Length, arcCone != null && arcCone.Exists() ? 1 : 0));
            arcNoteAt = now;
        }
        arcShown = true;
        for (int i = 1; i < count; ++i)
        {
            int a = 3*(i-1), b = 3*i;
            Function.Call(Hash.DRAW_LINE,throwArc[a],throwArc[a+1],throwArc[a+2],throwArc[b],throwArc[b+1],throwArc[b+2],255,190,40,230);
            if ((i & 1) == 0 && !(landed != 0 && i == count-1))
                Function.Call(Hash.DRAW_MARKER,28,throwArc[b],throwArc[b+1],throwArc[b+2],0f,0f,0f,0f,0f,0f,
                    .035f,.035f,.035f,255,190,40,210,false,false,2,false,0,0,false);
        }
        // Balls spread evenly along the flight, skipping the first metre or so at the hand.
        int last = landed != 0 ? count - 2 : count - 1;
        for (int k = 0; k < ArcBalls; ++k)
        {
            int i = 2 + (int)((last - 2) * (k + 1) / (float)ArcBalls);
            if (last < 3 || i > last) { if (arcBalls[k] != null && arcBalls[k].Exists()) arcBalls[k].IsVisible = false; continue; }
            ArcProp(ref arcBalls[k], ArcBallModel, new Vector3(throwArc[3*i], throwArc[3*i+1], throwArc[3*i+2]));
        }
        if (landed == 0)
        {
            if (arcCone != null && arcCone.Exists()) arcCone.IsVisible = false;
            return;
        }
        int e = 3*(count-1);
        var hit = new Vector3(throwArc[e], throwArc[e+1], throwArc[e+2]);
        ArcProp(ref arcCone, ArcConeModel, hit);
        Function.Call(Hash.DRAW_LIGHT_WITH_RANGE, hit.X, hit.Y, hit.Z + .4f, 255, 40, 20, 2.5f, 12f);
        Function.Call(Hash.DRAW_MARKER,28,hit.X,hit.Y,hit.Z,0f,0f,0f,0f,0f,0f,
            .14f,.14f,.14f,255,60,40,230,false,false,2,false,0,0,false);
        Function.Call(Hash.DRAW_MARKER,25,hit.X,hit.Y,hit.Z+.03f,0f,0f,0f,0f,0f,0f,
            1.5f,1.5f,1f,255,60,40,170,false,false,2,false,0,0,false);
    }
    [DllImport("gtavxr_native_openxr.dll", CallingConvention=CallingConvention.Cdecl)]
    static extern void GtavxrScopedCameraFov1(float degrees);
    int nextScopeFov;
    internal static bool NativeScopeView;
    readonly DrivingFireGuard fireGuard = new DrivingFireGuard();
    bool fireInputExport = true, recoilExport = true, recoilArmed;
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern void GtavxrPsvr2WeaponFeedback1(int family,int handMask,int driver);
    readonly OutputArgument recoilClip=new OutputArgument();
    readonly WeaponShotFeedback shotFeedback=new WeaponShotFeedback();
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern void GtavxrPsvr2WeaponFeedback2(int family,int handMask,int driver,int kind);
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrPsvr2WeaponFeedback3(int family,int handMask,int driver,int kind,int gunMask);
    bool pullExport=true,wantGun,extendedShot=true;
    int sampledPed,nextGunSample,pullHand;
    uint sampledWeapon;
    int recoilFamily, senseShot;

    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrPsvr2DriverFireAim1(int vehicle,[Out] float[] ray);
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrPassengerFire1(int ped,[Out] float[] ray);
    bool passengerExport=true, passengerRequested;
    int aimPed,passengerVehicle;
    readonly DriverShotTrigger driverTrigger=new DriverShotTrigger();
    readonly float[] trackingRay=new float[6];
    readonly VehicleShotCadence vehicleCadence=new VehicleShotCadence();
    bool selectedSmg,driverSidearm,blockHiddenDriverShot;
    uint drawModel;
    readonly CarDrawCheck carDraw=new CarDrawCheck();
    int drawReceipts;
    readonly OutputArgument drawWeapon=new OutputArgument();
    uint fireWeapon;
    bool firearm, driverFireExport=true;
    int shotInterval, aimVehicle, aimLines, gunHandle, muzzleBone=-1;
    const int AimLogLimit=180;
    int lastShotTime, traceTime, sightEntity, sightHealth;
    int ReadSightHealth(){
        return sightEntity!=0 && Function.Call<bool>(Hash.DOES_ENTITY_EXIST,sightEntity)
            ? Function.Call<int>(Hash.GET_ENTITY_HEALTH,sightEntity) : -1;
    }
    Vector3 lastImpact, shotOrigin, shotAxis, traceStart, traceEnd;
    bool haveImpact, awaitingImpact, showingTrace;
    bool missingMuzzleLogged;

    void ResetDriverAim()
    {
        aimPed=aimVehicle=gunHandle=0; muzzleBone=-1;
        awaitingImpact=showingTrace=missingMuzzleLogged=false;
        driverTrigger.Reset();vehicleCadence.Reset();carDraw.Reset();
    }

    void AimLog(string line)
    {
        if(aimLines>=AimLogLimit || String.IsNullOrEmpty(sessionDirectory))return;
        ++aimLines;
        try { File.AppendAllText(Path.Combine(sessionDirectory,"driveby-aim.log"),line+Environment.NewLine); }
        catch(IOException) {} catch(UnauthorizedAccessException) {}
    }

    static bool IsDriverSidearm(uint weapon,WeaponGroup group){
        return group==WeaponGroup.Pistol || weapon==0x3656C8C1u || weapon==0x13532244u ||
                weapon==0xDB1AA450u || weapon==0xBD248B55u || weapon==0x14E5AFD5u;
    }

    bool SelectedFirearm(Ped ped,out uint weapon)
    {
        weapon=Function.Call<uint>(Hash.GET_SELECTED_PED_WEAPON,ped);
        if(weapon!=fireWeapon){
            fireWeapon=weapon;gunHandle=0;missingMuzzleLogged=false;
            awaitingImpact=showingTrace=false;
            var group=(WeaponGroup)Function.Call<uint>(Hash.GET_WEAPONTYPE_GROUP,weapon);
            driverTrigger.Reset();vehicleCadence.Reset();
            selectedSmg=group==WeaponGroup.SMG;
            // DRIVEBY_DEFAULT_ONE_HANDED in the retail vehicle layouts.
            driverSidearm=IsDriverSidearm(weapon,group);
            carDraw.Reset();
            drawModel=driverSidearm ? Function.Call<uint>(Hash.GET_WEAPONTYPE_MODEL,weapon) : 0;
            firearm=DrivingFireGuard.IsFirearm(group);
            senseShot=group==WeaponGroup.Shotgun ? 4 :
                group==WeaponGroup.SMG || group==WeaponGroup.AssaultRifle || group==WeaponGroup.MG || weapon==0x22D8FE39u ? 2 :
                group==WeaponGroup.Sniper || group==WeaponGroup.Heavy ? 3 : 1;
            recoilFamily=group==WeaponGroup.SMG || group==WeaponGroup.Stungun ? 1 :
                group==WeaponGroup.Shotgun || group==WeaponGroup.Sniper || group==WeaponGroup.Heavy ? 3 : 2;
            if(firearm){
                float seconds=Function.Call<float>(Hash.GET_WEAPON_TIME_BETWEEN_SHOTS,weapon);
                shotInterval=seconds>0 && seconds<60 ? Math.Max(1,(int)Math.Ceiling(seconds*1000)) : 200;
            }
        }
        return firearm;
    }

    // Use the same barrel convention as the trainer's VR laser. GTA weapon objects
    // point along local +X. Their ordinary entity "forward" is a different axis.
    bool ReadSights(Ped ped,out Vector3 muzzle,out Vector3 axis)
    {
        muzzle=axis=Vector3.Zero;
        int gun=Function.Call<int>(Hash.GET_CURRENT_PED_WEAPON_ENTITY_INDEX,ped,0);
        if(gun==0 || !Function.Call<bool>(Hash.DOES_ENTITY_EXIST,gun))return false;
        if(gun!=gunHandle || muzzleBone<0){
            gunHandle=gun;
            muzzleBone=Function.Call<int>(Hash.GET_ENTITY_BONE_INDEX_BY_NAME,gun,"Gun_Muzzle");
            if(muzzleBone<0)muzzleBone=Function.Call<int>(Hash.GET_ENTITY_BONE_INDEX_BY_NAME,gun,"gun_vfx_projtrail");
        }
        if(muzzleBone<0)return false;
        muzzle=Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE,gun,muzzleBone);
        Vector3 root=Function.Call<Vector3>(Hash.GET_ENTITY_COORDS,gun,false);
        Vector3 x=Function.Call<Vector3>(Hash.GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS,gun,1f,0f,0f);
        return DriverShotTrigger.BarrelAxis(root,x,muzzle,out axis);
    }

    static Vector3 SightTarget(Ped ped,Vector3 muzzle,Vector3 axis,float range,out int sightEntity)
    {
        sightEntity=0;
        Vector3 end=muzzle+axis*range;
        // Resolve close-range parallax on the firing tick. Only probe when firing.
        int probe=Function.Call<int>(Hash.START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE,
            muzzle.X,muzzle.Y,muzzle.Z,end.X,end.Y,end.Z,-1,ped,7);
        using(var hit=new OutputArgument())
        using(var position=new OutputArgument())
        using(var normal=new OutputArgument())
        using(var entity=new OutputArgument()){
            if(probe!=0 && Function.Call<int>(Hash.GET_SHAPE_TEST_RESULT,probe,hit,position,normal,entity)==2 &&
                hit.GetResult<int>()!=0){
                Vector3 surface=position.GetResult<Vector3>();
                if(Vector3.Dot(surface-muzzle,axis)>0f){
                    sightEntity=entity.GetResult<int>();
                    return surface;
                }
            }
        }
        return end;
    }

    internal static bool ReadImpact(Ped ped,out Vector3 hit)
    {
        using(var coord=new OutputArgument()){
            bool found=Function.Call<bool>(Hash.GET_PED_LAST_WEAPON_IMPACT_COORD,ped,coord);
            hit=found ? coord.GetResult<Vector3>() : Vector3.Zero;
            return found;
        }
    }

    void UpdateShotTrace(Ped ped,int now)
    {
        if(awaitingImpact){
            if(unchecked((uint)(now-lastShotTime))>150)awaitingImpact=false;
            else{
                Vector3 hit;
                if(ReadImpact(ped,out hit) && (!haveImpact || (hit-lastImpact).LengthSquared()>.0001f)){
                    awaitingImpact=false; traceStart=shotOrigin;traceEnd=hit;traceTime=now;showingTrace=true;
                    if(aimLines<AimLogLimit)AimLog(String.Format(CultureInfo.InvariantCulture,
                        "{0} impact vehicle={1} gun={2} muzzle={3} barrel={4} hit={5} sightEntity={6} healthBefore={7} healthNow={8}",
                        now,aimVehicle,gunHandle,shotOrigin,shotAxis,hit,sightEntity,sightHealth,ReadSightHealth()));
                }
            }
        }
        if(showingTrace){
            uint age=unchecked((uint)(now-traceTime));
            if(age>=45){showingTrace=false;return;}
            Function.Call(Hash.DRAW_LINE,traceStart.X,traceStart.Y,traceStart.Z,traceEnd.X,traceEnd.Y,traceEnd.Z,
                255,224,165,190-(int)age*4);
        }
    }

    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern float GtavxrPsvr2BikeDriveStick1(int vehicle);
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern float GtavxrPhoneDriveStick1(out int hostPhone);
    bool driveStickExport=true,phoneStickExport=true;
    VehicleType driveVehicleType;
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern void GtavxrBikePhone1(int vehicle);
    bool bikePhoneExport=true;
    int reportedPhoneBike;

    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrBikeHandsetState1(int vehicle);
    readonly BikeHandsetTask handset=new BikeHandsetTask();
    int handsetBike,handsetPed;
    string handsetStatus;
    bool handsetExport=true;
    static bool AnsweredPhone(Ped ped){
        return Function.Call<bool>(Hash.IS_MOBILE_PHONE_CALL_ONGOING) &&
            !Function.Call<bool>(Hash.IS_PED_RINGTONE_PLAYING,ped);
    }
    void LogHandset(string status){
        if(status==handsetStatus)return;
        handsetStatus=status;
        if(String.IsNullOrEmpty(sessionDirectory))return;
        try{File.AppendAllText(Path.Combine(sessionDirectory,"bike-handset.log"),
            Environment.TickCount+" bike="+handsetBike+" ped="+handsetPed+" "+status+Environment.NewLine);}
        catch(IOException){}
        catch(UnauthorizedAccessException){}
    }
    void CloseHandset(){
        if(handsetBike==0)return;
        if(handset.Requested && Function.Call<bool>(Hash.DOES_ENTITY_EXIST,handsetPed) &&
           Function.Call<bool>(Hash.IS_PED_RUNNING_MOBILE_PHONE_TASK,handsetPed))
            Function.Call(Hash.TASK_USE_MOBILE_PHONE,handsetPed,false,2);
        LogHandset("closed");
        handset.Reset();handsetBike=handsetPed=0;
    }
    const int DisableCellphoneAnimations = 198;

    void AllowBikePhoneAnimation()
    {
        if (handsetBike == 0 || !handsetExport) return;
        // The stock motorcycle task reapplies this reset flag every game frame.
        // The 40 ms rider geometry sample cannot keep the phone task animating.
        if ((GtavxrBikeHandsetState1(handsetBike) & 6) != 2) return;
        Ped ped = Game.Player.Character;
        if (ped == null || ped.Handle != handsetPed || !ped.Exists() || !ped.IsAlive ||
            Function.Call<int>(Hash.GET_VEHICLE_PED_IS_IN, ped, false) != handsetBike ||
            Function.Call<int>(Hash.GET_PED_IN_VEHICLE_SEAT, handsetBike, -1, false) != handsetPed ||
            !Function.Call<bool>(Hash.IS_PED_RUNNING_MOBILE_PHONE_TASK, ped)) return;
        Function.Call(Hash.SET_PED_RESET_FLAG, ped, DisableCellphoneAnimations, false);
    }
    void UpdateHandset(Ped ped,int bike){
        if(handsetBike!=0 && (bike!=handsetBike || ped==null || ped.Handle!=handsetPed || !ped.IsAlive))CloseHandset();
        if(bike==0 || !handsetExport || ped==null || !ped.IsAlive)return;
        int state;
        try{state=GtavxrBikeHandsetState1(bike);}
        catch(EntryPointNotFoundException){handsetExport=false;return;}
        if(state<0){handsetExport=false;LogHandset("unsupported native phone state");return;}
        bool host=(state&1)!=0,created=(state&2)!=0,stowing=(state&4)!=0;
        if(handsetBike==0 && !host && !created)return;
        bool wanted=created && !stowing && (host || AnsweredPhone(ped));
        if(handsetBike==0 && !wanted && !host)return;
        handsetBike=bike;handsetPed=ped.Handle;
        bool running=Function.Call<bool>(Hash.IS_PED_RUNNING_MOBILE_PHONE_TASK,ped);
        var action=handset.Update(wanted,running);
        if(action==BikeHandsetTask.Action.Start || action==BikeHandsetTask.Action.Stop){
            // Mode 2 creates the same secondary browsing task as CTaskPlayerDrive.
            // GTA's phone script still owns the model, app, navigation and call state.
            Function.Call(Hash.TASK_USE_MOBILE_PHONE,ped,action==BikeHandsetTask.Action.Start,2);
        }
        if(wanted || host || running || handset.Requested){
            // This getter reads the same held-object slot the stock phone task fills.
            int prop=running ? Function.Call<int>(Hash.GET_CURRENT_PED_WEAPON_ENTITY_INDEX,ped,0) : 0;
            bool exists=prop!=0 && Function.Call<bool>(Hash.DOES_ENTITY_EXIST,prop);
            uint model=exists ? Function.Call<uint>(Hash.GET_ENTITY_MODEL,prop) : 0;
            bool visible=exists && Function.Call<bool>(Hash.IS_ENTITY_VISIBLE,prop);
            bool attached=exists && Function.Call<bool>(Hash.IS_ENTITY_ATTACHED_TO_ENTITY,prop,ped);
            LogHandset("host="+host+" created="+created+" stowing="+stowing+" task="+running+
                " action="+action+" held_model="+model.ToString("X8")+" visible="+visible+" attached="+attached);
        }else CloseHandset();
    }
    static bool PhoneInHand(Ped ped){
        return Function.Call<bool>(Hash.IS_PED_RUNNING_MOBILE_PHONE_TASK,ped) ||
            Function.Call<bool>(Hash.GET_PED_RESET_FLAG,ped,4) || // UsingMobilePhone
            AnsweredPhone(ped);
    }
    void ReportBikePhone(int driver,Ped ped){
        if(!bikePhoneExport)return;
        // Our secondary task must never keep phone ownership alive after the app closes.
        int phone=driver!=0 && (handset.Requested && handsetBike==driver ?
            AnsweredPhone(ped) : PhoneInHand(ped)) ? driver : 0;
        if(phone==0 && reportedPhoneBike==0)return;
        try{GtavxrBikePhone1(phone);reportedPhoneBike=phone;}
        catch(EntryPointNotFoundException){bikePhoneExport=false;}
    }

    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern float GtavxrDriverBrake1(int vehicle);
    bool brakeExport=true;
    float stickBrakeAmount;
    int brakeLogVehicle,brakeLogCount;
    bool braking;
    void ApplyDriverBrake(int input){
        int vehicle=reportedCar!=0 ? reportedCar : lastBike;
        if(!brakeExport || vehicle==0 || vehicle!=classifiedVehicle || Game.IsPaused){braking=false;return;}
        float pressure;
        try{pressure=GtavxrDriverBrake1(vehicle);}
        catch(EntryPointNotFoundException){brakeExport=false;return;}
        if(!(pressure>0)){braking=false;return;}
        Ped ped=Game.Player.Character;
        if(ped==null || !ped.Exists() || !ped.IsAlive ||
           Function.Call<int>(Hash.GET_PED_IN_VEHICLE_SEAT,vehicle,-1,false)!=ped.Handle ||
           !Function.Call<bool>(Hash.IS_PLAYER_CONTROL_ON,Game.Player.Handle))return;
        Control brake=cycleVehicle ? Control.VehiclePushbikeRearBrake : Control.VehicleBrake;
        if((input&16)==0){
            Function.Call(Hash.DISABLE_CONTROL_ACTION,0,(int)Control.VehicleAim,true);
            Function.Call(Hash.DISABLE_CONTROL_ACTION,0,(int)Control.Aim,true);
        }
        if(cycleVehicle)Function.Call(Hash.ENABLE_CONTROL_ACTION,0,(int)brake,true);
        bool accepted=Function.Call<bool>(Hash.SET_CONTROL_VALUE_NEXT_FRAME,0,(int)brake,Math.Max(pressure,stickBrakeAmount));
        if(brakeLogVehicle!=vehicle){brakeLogVehicle=vehicle;brakeLogCount=0;braking=false;}
        if(!braking && brakeLogCount<4 && !String.IsNullOrEmpty(sessionDirectory)){
            brakeLogCount++;
            AimLog(String.Format(CultureInfo.InvariantCulture,
                "L2 brake vehicle={0} control={1} pressure={2:F3} accepted={3} driveby={4}",
                vehicle,brake,pressure,accepted,(input&16)!=0));
        }
        braking=true;
    }

    void ApplyPhoneStick(){
        if(!phoneStickExport || classifiedVehicle==0)return;
        int hostPhone;
        float y;
        try{y=GtavxrPhoneDriveStick1(out hostPhone);}
        catch(EntryPointNotFoundException){phoneStickExport=false;return;}
        if(y==2f || Game.IsPaused)return;
        Ped ped=Game.Player.Character;
        if(ped==null || !ped.Exists() || !ped.IsAlive)return;
        int vehicle=Function.Call<int>(Hash.GET_VEHICLE_PED_IS_IN,ped,false);
        if(vehicle!=classifiedVehicle || VehicleRole(ped,vehicle)!=1)return;
        if(hostPhone!=0 || PhoneInHand(ped) || Function.Call<bool>(Hash.IS_PED_RINGTONE_PLAYING,ped))
            WriteDriverStick(vehicle,y,"phone");
    }
    int driveLogVehicle,driveLogTime,driveLogCount;
    string driveLogSource;

    void ApplyDriverStick(int vehicle){
        if(!driveStickExport || vehicle!=classifiedVehicle || (!carVehicle && vehicle!=lastBike))return;
        float y;
        try{y=GtavxrPsvr2BikeDriveStick1(vehicle);}
        catch(EntryPointNotFoundException){driveStickExport=false;return;}
        WriteDriverStick(vehicle,y,"weapon");
    }

    void WriteDriverStick(int vehicle,float y,string source){
        Control control;float amount;
        if(DriverShotTrigger.DriveControl(y,driveVehicleType,out control,out amount) &&
           Function.Call<bool>(Hash.IS_PLAYER_CONTROL_ON,Game.Player.Handle) && !Game.IsPaused)
        {
            if(y<0)stickBrakeAmount=amount;
            bool bicyclePhone = driveVehicleType == VehicleType.Bicycle && source == "phone";
            // Phone navigation can mask the bicycle action even with a full stick request.
            // GTA resets control overrides each frame. Restore only the requested pedal or brake.
            if (bicyclePhone)
                Function.Call(Hash.ENABLE_CONTROL_ACTION, 0, (int)control, true);
            bool accepted = Function.Call<bool>(Hash.SET_CONTROL_VALUE_NEXT_FRAME,0,(int)control,amount);
            // Sample during the first few pushes in each vehicle. GTA's pad
            // readback and speed distinguish input delivery from wheel spin.
            int now=Game.GameTime;
            if(driveLogVehicle!=vehicle || driveLogSource!=source){driveLogVehicle=vehicle;driveLogSource=source;driveLogCount=0;}
            if(driveLogCount<5 && (driveLogCount==0 || unchecked((uint)(now-driveLogTime))>=1000) &&
               !String.IsNullOrEmpty(sessionDirectory)){
                ++driveLogCount;driveLogTime=now;
                float pad=Function.Call<float>(Hash.GET_CONTROL_NORMAL,0,(int)control);
                float speed=Function.Call<float>(Hash.GET_ENTITY_SPEED,vehicle);
                string line=String.Format(CultureInfo.InvariantCulture,
                    "{0} vehicle={1} type={2} left_y={3:F2} control={4} requested={5:F2} pad_now={6:F2} speed_mps={7:F2} source={8}",
                    now,vehicle,driveVehicleType,y,control,amount,pad,speed,source);
                if (bicyclePhone) {
                    bool enabled = Function.Call<bool>(Hash.IS_CONTROL_ENABLED,0,(int)control);
                    float raw = Function.Call<float>(Hash.GET_DISABLED_CONTROL_NORMAL,0,(int)control);
                    line += String.Format(CultureInfo.InvariantCulture," enabled={0} accepted={1} raw_pad={2:F2}",enabled,accepted,raw);
                }
                try{File.AppendAllText(Path.Combine(sessionDirectory,"driver-stick.log"),line+Environment.NewLine);}
                catch(IOException){} catch(UnauthorizedAccessException){}
            }
        }
    }

    [DllImport("gtavxr_native_openxr.dll", EntryPoint="GtavxrManualChamberState1", CallingConvention=CallingConvention.Cdecl)]
    static extern uint ReadDrivebyChamber(out ulong token);
    int lastDrivebyTrace, lastDrivebyClip=-2, drivebyTraceCount;
    void TraceDriverMagazine(Ped ped,int vehicle,uint weapon,int input,bool tracked,bool reloading,int now){
        if(String.IsNullOrEmpty(sessionDirectory) || drivebyTraceCount>=1800)return;
        int clip=Function.Call<bool>(Hash.GET_AMMO_IN_CLIP,ped,weapon,recoilClip) ? recoilClip.GetResult<int>() : -1;
        if(clip==lastDrivebyClip && unchecked((uint)(now-lastDrivebyTrace))<100)return;
        lastDrivebyTrace=now;lastDrivebyClip=clip;++drivebyTraceCount;
        ulong token;uint chamber=ReadDrivebyChamber(out token);
        int total=Function.Call<int>(Hash.GET_AMMO_IN_PED_WEAPON,ped,weapon);
        int entity=Function.Call<int>(Hash.GET_CURRENT_PED_WEAPON_ENTITY_INDEX,ped,0);
        bool ready=Function.Call<bool>(Hash.IS_PED_WEAPON_READY_TO_SHOOT,ped);
        string record=String.Format(CultureInfo.InvariantCulture,
            "{0} vehicle={1} weapon={2:X8} entity={3} input={4} tracked={5} clip={6} total={7} reload={8} ready={9} chamber={10} token={11}",
            now,vehicle,weapon,entity,input,tracked,clip,total,reloading,ready,chamber,token);
        try{File.AppendAllText(Path.Combine(sessionDirectory,"driveby-magazine.log"),record+Environment.NewLine);}
        catch(IOException){}catch(UnauthorizedAccessException){}
    }

    bool observedDriver, traceFoot;
    int exitTime, lastFootSample, footRows;
    void TraceExitWeapons(int input, bool blocked){
        int now=Game.GameTime;
        if((input&8)!=0){observedDriver=true;traceFoot=false;return;}
        if(observedDriver){
            observedDriver=false;traceFoot=true;exitTime=now;lastFootSample=unchecked(now-100);
        }
        if(!traceFoot || footRows>=3000 || unchecked((uint)(now-exitTime))>120000 ||
           unchecked((uint)(now-lastFootSample))<100 || String.IsNullOrEmpty(sessionDirectory))return;
        lastFootSample=now;
        Ped ped=Game.Player.Character;
        if(ped==null || !ped.Exists() || !Function.Call<bool>(Hash.IS_PED_ON_FOOT,ped))return;
        uint weapon=Function.Call<uint>(Hash.GET_SELECTED_PED_WEAPON,ped);
        int clip=Function.Call<bool>(Hash.GET_AMMO_IN_CLIP,ped,weapon,recoilClip) ? recoilClip.GetResult<int>() : -1;
        int total=Function.Call<int>(Hash.GET_AMMO_IN_PED_WEAPON,ped,weapon);
        ulong token;uint chamber=ReadDrivebyChamber(out token);
        string record=String.Format(CultureInfo.InvariantCulture,
            "{0} weapon={1:X8} input={2} guard={3} clip={4} total={5} ready={6} reload={7} shooting={8} chamber={9} token={10}",
            now,weapon,input,blocked,clip,total,Function.Call<bool>(Hash.IS_PED_WEAPON_READY_TO_SHOOT,ped),
            Function.Call<bool>(Hash.IS_PED_RELOADING,ped),Function.Call<bool>(Hash.IS_PED_SHOOTING,ped),chamber,token);
        ++footRows;
        try{File.AppendAllText(Path.Combine(sessionDirectory,"post-drive-weapons.log"),record+Environment.NewLine);}
        catch(IOException){}catch(UnauthorizedAccessException){}
    }

    void ReleasePassenger(){
        if(passengerRequested && passengerExport)GtavxrPassengerFire1(0,trackingRay);
        passengerRequested=false;
    }

    void EndVehicleAim(){
        ReleasePassenger();
        ResetDriverAim();
    }

    void CheckCarDraw(Ped ped,int vehicle,uint weapon,int now,bool reloading){
        int stage=carDraw.Poll(now);
        if(stage==0){
            // Native VehicleAim is a held action. Allow a short draw animation
            // after wheel release. Never inject attack or retain a global aim flag.
            if(carDraw.HoldAim(now) && !reloading && !NativeWeaponWheelOpen() &&
               !Function.Call<bool>(Hash.GET_MISSION_FLAG) &&
               !Function.Call<bool>(Hash.IS_PED_RUNNING_MOBILE_PHONE_TASK,ped) &&
               Function.Call<bool>(Hash.IS_CONTROL_ENABLED,0,(int)Control.VehicleAim))
                Function.Call(Hash.SET_CONTROL_VALUE_NEXT_FRAME,0,(int)Control.VehicleAim,1f);
            return;
        }
        int entity=Function.Call<int>(Hash.GET_CURRENT_PED_WEAPON_ENTITY_INDEX,ped,0);
        bool clip=Function.Call<bool>(Hash.GET_AMMO_IN_CLIP,ped,weapon,recoilClip);
        uint current=Function.Call<bool>(Hash.GET_CURRENT_PED_WEAPON,ped,drawWeapon,true) ? drawWeapon.GetResult<uint>() : 0;
        bool visible=entity!=0 && Function.Call<bool>(Hash.IS_ENTITY_VISIBLE,entity) && Function.Call<int>(Hash.GET_ENTITY_ALPHA,entity)>0;
        uint model=entity!=0 ? Function.Call<uint>(Hash.GET_ENTITY_MODEL,entity) : 0;
        bool matched=CarDrawCheck.Matches(weapon,current,clip,visible) && CarDrawCheck.ModelMatches(model,drawModel);
        if(stage==1 && matched)return;
        bool mission=Function.Call<bool>(Hash.GET_MISSION_FLAG);
        bool aimEnabled=Function.Call<bool>(Hash.IS_CONTROL_ENABLED,0,(int)Control.VehicleAim);
        bool builtInWeapon=Function.Call<bool>(Hash.DOES_VEHICLE_HAVE_WEAPONS,vehicle);
        bool inventory=Function.Call<bool>(Hash.HAS_PED_GOT_WEAPON,ped,weapon,false) &&
            Function.Call<int>(Hash.GET_AMMO_IN_PED_WEAPON,ped,weapon)>0;
        bool retry=stage==1 && !matched && !reloading && !Game.IsPaused &&
            !mission && Game.Player.CanControlCharacter && aimEnabled && !builtInWeapon && inventory &&
            !Function.Call<bool>(Hash.IS_CUTSCENE_ACTIVE) && !NativeWeaponWheelOpen() &&
            !Function.Call<bool>(Hash.IS_PED_RUNNING_MOBILE_PHONE_TASK,ped);
        if(retry){
            Function.Call(Hash.SET_CURRENT_PED_WEAPON,ped,weapon,true);
            Function.Call(Hash.SET_CONTROL_VALUE_NEXT_FRAME,0,(int)Control.VehicleAim,1f);
            if(entity!=0 && !visible && CarDrawCheck.ModelMatches(model,drawModel))
                Function.Call(Hash.SET_PED_CURRENT_WEAPON_VISIBLE,ped,true,false,false,false);
            carDraw.Recheck(now);
        }
        if(drawReceipts<60 && !String.IsNullOrEmpty(sessionDirectory)){
            ++drawReceipts;
            string record=now+" vehicle="+vehicle+" model="+unchecked((uint)Function.Call<int>(Hash.GET_ENTITY_MODEL,vehicle)).ToString("X8")+
                " layout="+Function.Call<uint>(Hash.GET_VEHICLE_LAYOUT_HASH,vehicle).ToString("X8")+" weapon="+weapon.ToString("X8")+
                " current="+current.ToString("X8")+" entity="+entity+" entity_model="+model.ToString("X8")+
                " expected_model="+drawModel.ToString("X8")+
                " visible="+visible+" clip_valid="+clip+" driveby="+Function.Call<bool>(Hash.IS_PED_DOING_DRIVEBY,ped)+
                " check="+stage+" native_equip_requested="+retry+" mission="+mission+" native_aim_enabled="+aimEnabled+
                " built_in_weapon="+builtInWeapon+" owned_with_ammo="+inventory+" reloading="+reloading;
            try{File.AppendAllText(Path.Combine(sessionDirectory,"car-draw.log"),record+Environment.NewLine);}
            catch(IOException){}catch(UnauthorizedAccessException){}
        }
    }

    readonly DriverSeatContinuity driverSeat=new DriverSeatContinuity();
    int sampledSeatFrame=-1,sampledSeatPed,sampledSeatCar,sampledRole;
    int VehicleRole(Ped ped,int car){
        int frame=Game.FrameCount;
        if(frame==sampledSeatFrame && ped.Handle==sampledSeatPed && car==sampledSeatCar)return sampledRole;
        int owner=Function.Call<int>(Hash.GET_PED_IN_VEHICLE_SEAT,car,-1,false);
        int attachment=(int)VehicleSeat.None;
        if(owner==0 && Function.Call<bool>(Hash.IS_PED_SITTING_IN_VEHICLE,ped,car))attachment=(int)ped.SeatIndex;
        sampledRole=driverSeat.Observe(Environment.TickCount,ped.Handle,car,owner,attachment);
        sampledSeatFrame=frame;sampledSeatPed=ped.Handle;sampledSeatCar=car;return sampledRole;
    }

    void ApplyDrivebyAim(int input)
    {
        bool driverInput=(input&28)==28 && driverFireExport;
        if(!driverInput && (!passengerExport || passengerVehicle==0)){
            EndVehicleAim();return;
        }
        Ped ped=Game.Player.Character;
        if(ped==null || !ped.Exists() || !ped.IsAlive){EndVehicleAim();return;}
        int vehicle=Function.Call<int>(Hash.GET_VEHICLE_PED_IS_IN,ped,false);
        if(vehicle==0){EndVehicleAim();return;}
        int role=VehicleRole(ped,vehicle);
        if(role==0){EndVehicleAim();return;}
        bool passenger=role==2;
        if(passenger){
            if(!passengerExport || vehicle!=classifiedVehicle || !carVehicle || Game.IsPaused ||
               !Function.Call<bool>(Hash.IS_PLAYER_CONTROL_ON,Game.Player.Handle) ||
               Function.Call<bool>(Hash.IS_PED_RUNNING_MOBILE_PHONE_TASK,ped) ||
               Function.Call<bool>(Hash.IS_PLAYER_SWITCH_IN_PROGRESS) || NativeWeaponWheelOpen() ||
               !Function.Call<bool>(Hash.IS_CONTROL_ENABLED,0,(int)Control.VehiclePassengerAttack) ||
               !(Function.Call<bool>(Hash.IS_CONTROL_PRESSED,0,(int)Control.VehiclePassengerAim) ||
                 Function.Call<bool>(Hash.IS_PED_DOING_DRIVEBY,ped))){
                EndVehicleAim();return;
            }
        }else{
            if(!driverInput){EndVehicleAim();return;}
            if(passengerRequested)EndVehicleAim();
            ApplyDriverStick(vehicle);
        }
        if(vehicle!=aimVehicle || ped.Handle!=aimPed || passenger!=passengerRequested){
            ResetDriverAim();aimVehicle=vehicle;aimPed=ped.Handle;
        }
        uint weapon;
        if(!SelectedFirearm(ped,out weapon)){EndVehicleAim();return;}
        int now=Game.GameTime;
        UpdateShotTrace(ped,now);
        bool tracked;
        if(passenger){
            if(!passengerRequested){
                Vector3 firstMuzzle,firstAxis;
                if(!ReadSights(ped,out firstMuzzle,out firstAxis)){EndVehicleAim();return;}
            }
            try{input=GtavxrPassengerFire1(ped.Handle,trackingRay);}
            catch(EntryPointNotFoundException){passengerExport=false;EndVehicleAim();return;}
            passengerRequested=true;
            tracked=(input&4)!=0;
        }else{
            try { tracked=GtavxrPsvr2DriverFireAim1(vehicle,trackingRay)!=0; }
            catch(EntryPointNotFoundException){driverFireExport=false;return;}
        }
        bool ready=tracked && Function.Call<bool>(Hash.IS_PLAYER_CONTROL_ON,Game.Player.Handle) && !Game.IsPaused;
        if(passenger && ready){
            // Keep the trigger unarmed until the passenger animation actually
            // displays the item. A hidden object can still have valid bones.
            int shown=Function.Call<int>(Hash.GET_CURRENT_PED_WEAPON_ENTITY_INDEX,ped,0);
            ready=shown!=0 && Function.Call<bool>(Hash.IS_ENTITY_VISIBLE,shown);
        }
        bool reloading=Function.Call<bool>(Hash.IS_PED_RELOADING,ped);
        if(!passenger && ready && driverSidearm && classifiedVehicle==vehicle && (carVehicle || lastBike==vehicle))
            CheckCarDraw(ped,vehicle,weapon,now,reloading);
        if(!passenger && driverSidearm && (input&2)!=0 && (input&32)==0){
            int shown=Function.Call<int>(Hash.GET_CURRENT_PED_WEAPON_ENTITY_INDEX,ped,0);
            bool matching=shown!=0 && Function.Call<bool>(Hash.IS_ENTITY_VISIBLE,shown) &&
                Function.Call<int>(Hash.GET_ENTITY_ALPHA,shown)>0 &&
                CarDrawCheck.ModelMatches(Function.Call<uint>(Hash.GET_ENTITY_MODEL,shown),drawModel) &&
                Function.Call<bool>(Hash.GET_CURRENT_PED_WEAPON,ped,drawWeapon,true) && drawWeapon.GetResult<uint>()==weapon;
            if(!matching)ready=false;
            // Both GTA and the script can produce a shot. After a hidden draw
            // fails, keep both paths gated until a fresh physical trigger press.
            if(!matching || blockHiddenDriverShot){blockHiddenDriverShot=true;ready=false;}
        }
        bool carSmg=selectedSmg && carVehicle && classifiedVehicle==vehicle;
        if(passenger || carSmg)TraceDriverMagazine(ped,vehicle,weapon,input,tracked,reloading,now);
        // A forced reload on an empty pistol can persist across a passenger
        // selection change. Use the same bounded input path for every vehicle
        // selection, including the one used before switching to an SMG.
        bool held=driverTrigger.Update(vehicle,weapon,input,ready,now,0);
        if(!ready || (input&32)!=0)return;
        if(!Function.Call<bool>(Hash.GET_AMMO_IN_CLIP,ped,weapon,recoilClip))return;
        int rounds=recoilClip.GetResult<int>();
        if(rounds<0)return;
        if(rounds==0){
            if(vehicleCadence.NeedsReloadInput(now,held,reloading) &&
               Function.Call<int>(Hash.GET_AMMO_IN_PED_WEAPON,ped,weapon)>0){
                bool accepted=Function.Call<bool>(Hash.SET_CONTROL_VALUE_NEXT_FRAME,0,(int)Control.Reload,1f);
                AimLog(now+" empty magazine reload input weapon="+weapon.ToString("X8")+" accepted="+accepted);
            }
            return;
        }
        vehicleCadence.MagazineLoaded();
        if(!held || reloading || !vehicleCadence.Due(now,shotInterval) ||
           (carSmg && !Function.Call<bool>(Hash.IS_PED_WEAPON_READY_TO_SHOOT,ped)))return;
        Vector3 muzzle,axis;
        if(!ReadSights(ped,out muzzle,out axis)){
            if(!missingMuzzleLogged){AimLog("Missing weapon muzzle vehicle="+vehicle+" weapon="+weapon+" gun="+gunHandle);missingMuzzleLogged=true;}
            return;
        }
        float range=Function.Call<float>(Hash.GET_MAX_RANGE_OF_CURRENT_PED_WEAPON,ped);
        if(!(range>0 && range<=10000))range=100f;
        // Native right-hand animation includes per-model offsets from the raw
        // controller pose. Use its rendered frame just as we do for drivers.
        // Keep the original controller fallback for unchanged left-hand seats.
        bool nativePassenger=passenger && HeldWeaponHand(ped,0)==2;
        if(passenger && !nativePassenger){
            axis=new Vector3(trackingRay[3]-trackingRay[0],trackingRay[4]-trackingRay[1],trackingRay[5]-trackingRay[2]).Normalized;
        }
        Vector3 target=SightTarget(ped,muzzle,axis,range,out sightEntity);
        sightHealth=aimLines<AimLogLimit ? ReadSightHealth() : -1;
        haveImpact=ReadImpact(ped,out lastImpact);
        vehicleCadence.RecordShotRequest(now);
        Function.Call(Hash.SET_PED_SHOOTS_AT_COORD,ped,target.X,target.Y,target.Z,false);
        shotOrigin=muzzle;shotAxis=axis;lastShotTime=now;awaitingImpact=true;
        if(aimLines<AimLogLimit)AimLog(String.Format(CultureInfo.InvariantCulture,
            "{0} request vehicle={1} gun={2} weapon={3:X8} muzzle={4} barrel={5} target={6} clipBefore={7} sightEntity={8}",
            now,vehicle,gunHandle,weapon,muzzle,axis,target,rounds,sightEntity)+" ped="+ped.Handle+" seat="+(passenger ? "passenger frame="+(nativePassenger ? "native-right" : "controller") : "driver"));
        UpdateShotTrace(ped,now);
    }

    internal static int HeldWeaponHand(Ped ped,int missing=2)
    {
        int gun=Function.Call<int>(Hash.GET_CURRENT_PED_WEAPON_ENTITY_INDEX,ped,0);
        if(gun==0 || !Function.Call<bool>(Hash.DOES_ENTITY_EXIST,gun))return missing;
        int grip=Function.Call<int>(Hash.GET_ENTITY_BONE_INDEX_BY_NAME,gun,"Gun_GripR");
        Vector3 pivot=grip>=0 ? Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE,gun,grip)
                                : Function.Call<Vector3>(Hash.GET_ENTITY_COORDS,gun,false);
        Vector3 left=Function.Call<Vector3>(Hash.GET_PED_BONE_COORDS,ped,(int)Bone.SkelLeftHand,0f,0f,0f);
        Vector3 right=Function.Call<Vector3>(Hash.GET_PED_BONE_COORDS,ped,(int)Bone.SkelRightHand,0f,0f,0f);
        return WeaponShotFeedback.GripHand((left-pivot).Length(),(right-pivot).Length());
    }

    void ObserveWeaponFeedback(int input)
    {
        if(!recoilExport)return;
        bool driver=(input&8)!=0;
        bool eligible=(input&68)!=0 && (!driver || (input&48)==16);
        Ped ped=eligible ? Game.Player.Character : null;
        uint weapon;
        int family=0, hand=0;
        if(ped!=null && ped.Exists() && ped.IsAlive && SelectedFirearm(ped,out weapon)){
            family=recoilFamily;
            int clip=Function.Call<bool>(Hash.GET_AMMO_IN_CLIP,ped,weapon,recoilClip) ? recoilClip.GetResult<int>() : -1;
            hand=shotFeedback.Observe(ped.Handle,weapon,driver,driver ? input&2 : input&3,
                clip,Function.Call<bool>(Hash.IS_PED_SHOOTING,ped),Game.GameTime,shotInterval);
            if(hand==3)hand=HeldWeaponHand(ped);
            if(wantGun){
                int now=Environment.TickCount;
                if(driver)pullHand=2;
                else if(ped.Handle!=sampledPed || weapon!=sampledWeapon || unchecked(now-nextGunSample)>=0){
                    pullHand=Function.Call<bool>(Hash.IS_PED_RUNNING_MOBILE_PHONE_TASK,ped) ? 0 : HeldWeaponHand(ped,0);
                    sampledPed=ped.Handle;sampledWeapon=weapon;nextGunSample=unchecked(now+100);
                }
                if(driver)sampledPed=0;
            }
        }else{
            shotFeedback.Reset();pullHand=0;sampledPed=0;
            if(!recoilArmed)return;
        }
        recoilArmed=family!=0;
        if(pullExport){
            try{wantGun=GtavxrPsvr2WeaponFeedback3(family,hand,driver ? 1 : 0,senseShot,wantGun ? pullHand : 0)!=0;
                if(!wantGun){sampledPed=0;pullHand=0;}return;}
            catch(EntryPointNotFoundException){pullExport=false;}
        }
        if(extendedShot){
            try{GtavxrPsvr2WeaponFeedback2(family,hand,driver ? 1 : 0,senseShot);return;}
            catch(EntryPointNotFoundException){extendedShot=false;}
        }
        try { GtavxrPsvr2WeaponFeedback1(family,hand,driver ? 1 : 0); }
        catch(EntryPointNotFoundException){recoilExport=false;}
    }

    // The native panel does not pass through GTA's ordinary aim button.
    // Only own the forced-aim flag when entering without an existing aim task.
    int scopePlayer=-1;
    void ReleaseScopeAim(){
        if(scopePlayer<0)return;
        int owner=scopePlayer;
        scopePlayer=-1;
        Function.Call(Hash.SET_PLAYER_FORCED_AIM,owner,false);
    }
    void UpdateScopeAim(){
        if(!NativeScopeView || Game.IsPaused || !Game.Player.CanControlCharacter){
            ReleaseScopeAim();return;
        }
        var ped=Game.Player.Character;
        if(ped==null || !ped.Exists() || !ped.IsAlive || !Function.Call<bool>(Hash.IS_PED_ON_FOOT,ped) ||
           Function.Call<uint>(Hash.GET_WEAPONTYPE_GROUP,Function.Call<uint>(Hash.GET_SELECTED_PED_WEAPON,ped))!=(uint)WeaponGroup.Sniper){
            ReleaseScopeAim();return;
        }
        int id=Game.Player.Handle;
        if(scopePlayer!=id){
            ReleaseScopeAim();
            if(Function.Call<bool>(Hash.IS_PLAYER_FREE_AIMING,id))return;
            scopePlayer=id;
        }
        Function.Call(Hash.SET_PLAYER_FORCED_AIM,id,true);
    }

    void ApplyFireGuard()
    {
        if (!fireInputExport) return;
        int input;
        try { input = GtavxrPsvr2FireInput1(); }
        catch (EntryPointNotFoundException) { fireInputExport = false; return; }
        catch (DllNotFoundException) { fireInputExport = false; return; }

        NativeScopeView=(input&128)!=0;
        UpdateScopeAim();
        if(NativeScopeView){
            input&=127;
            int now=Environment.TickCount;
            if(unchecked(now-nextScopeFov)>=0 || nextScopeFov==0){
                GtavxrScopedCameraFov1(Function.Call<float>(Hash.GET_FINAL_RENDERED_CAM_FOV));
                nextScopeFov=unchecked(now+50);
            }
        }
        if((input&30)!=30)blockHiddenDriverShot=false;
        stickBrakeAmount=0;
        if((input&28)!=28)ApplyPhoneStick();
        ApplyDrivebyAim(input);
        ApplyDriverBrake(input);
        ObserveWeaponFeedback(input);
        bool block = fireGuard.ObserveFrame(input) || blockHiddenDriverShot;
        if (fireGuard.CheckOnFoot)
        {
            Ped ped = Game.Player.Character;
            if (ped == null || !ped.Exists() || !Function.Call<bool>(Hash.IS_PED_ON_FOOT, ped))
            {
                return;
            }
            uint weapon;
            bool armed=SelectedFirearm(ped,out weapon);
            block = fireGuard.BlockOnFoot(input) && armed;
        }
        // GTA clears this native each frame. Releasing the guard restores native firing.
        TraceExitWeapons(input,block);
        if (block) Function.Call(Hash.DISABLE_PLAYER_FIRING, Game.Player.Handle, true);
    }

    bool ReadWheelGeometry(int car){
        var frame=wheelBone.RelativeMatrix;
        // On models with different bone bases, the steering shaft is the
        // local axis pointing most nearly along the length of the vehicle.
        Vector3 axis=new Vector3(frame.M11,frame.M12,frame.M13);
        Vector3 v=new Vector3(frame.M21,frame.M22,frame.M23);
        if(Math.Abs(v.Y)>Math.Abs(axis.Y))axis=v;
        v=new Vector3(frame.M31,frame.M32,frame.M33);
        if(Math.Abs(v.Y)>Math.Abs(axis.Y))axis=v;
        Vector3 center=Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE,car,wheelIndex);
        Vector3 normal=wheelBone.Owner.Matrix.TransformVector(axis).Normalized;
        wheelGeometry[0]=center.X;wheelGeometry[1]=center.Y;wheelGeometry[2]=center.Z;
        wheelGeometry[3]=normal.X;wheelGeometry[4]=normal.Y;wheelGeometry[5]=normal.Z;
        if(!(normal.LengthSquared()>.99f))return false;
        if(!wheelFrameKnown){
            var inverse=Matrix.Invert(FixedViewRider.AffineFrame(wheelBone.Owner.Matrix));
            wheelPivotLocal=inverse.TransformPoint(center);
            wheelShaftLocal=inverse.TransformVector(normal).Normalized;
            if(wheelShaftLocal.Y>0)wheelShaftLocal=-wheelShaftLocal;
            wheelFrameKnown=wheelPivotLocal.LengthSquared()<16f && wheelShaftLocal.LengthSquared()>.99f;
        }
        return true;
    }

    void ApplyCarControls(Ped ped,int car){
        if(car==0 || !carControlExport || ped==null || driverVehicle==null ||
           driverVehicle.Handle!=car || !driverVehicle.Exists() ||
           VehicleRole(ped,car)!=1){
            carHands.ReleaseCar();
            return;
        }
        bool direct=steeringLockDegrees>0;
        int held;
        ulong drawTick=0;
        if(carPalmExport){
            try{
                int mask=observeCarPalms && wheelBone!=null ? carHands.FreePalms(freePalms,out drawTick) : -1;
                int command=GtavxrCarControl2(car,wheelControls,direct ? 1 : 0,wheelTravelDegrees,mask,drawTick,freePalms);
                observeCarPalms=(command&4)!=0;
                held=command&3;
            }catch(EntryPointNotFoundException){carPalmExport=observeCarPalms=false;held=0;}
        }else held=0;
        try{if(!carPalmExport)held=GtavxrCarControl1(car,wheelControls,direct ? 1 : 0,wheelTravelDegrees);}
        catch(EntryPointNotFoundException){carControlExport=false;carHands.ReleaseCar();return;}
        if(!observeCarPalms && (held<=0 || held>3)){carHands.SuspendCar();return;}
        if(held!=0 && direct && Math.Abs(wheelControls[0])<=1){
            // The car's native wheel path negates pad X, writes normalized scale,
            // then multiplies by handling lock for the actual road-wheel angle.
            float scale=-wheelControls[0];
            driverVehicle.SteeringScale=scale;
            driverVehicle.SteeringAngle=scale*steeringLockDegrees;
        }
        if(!wheelFrameKnown && (wheelBone==null || !ReadWheelGeometry(car))){
            carHands.ReleaseCar();
            return;
        }
        carHands.ApplyCar(ped,driverVehicle,held|(observeCarPalms ? 4 : 0),wheelPivotLocal,wheelShaftLocal,wheelControls);
    }

    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrTestPicture1(int request);
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern void GtavxrCarPictureSample1(int car,int driveBy,float left,float right);
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl,CharSet=CharSet.Ansi,ExactSpelling=true)]
    static extern void GtavxrPictureContext1(string context);
    readonly OutputArgument pictureWeapon=new OutputArgument();
    bool pictureContextExport=true,carPictureExport=true;
    static string PictureWeaponName(uint hash){
        return (Enum.GetName(typeof(WeaponHash),(WeaponHash)hash) ?? "unknown")+"(0x"+hash.ToString("X8")+")";
    }
    internal static string PictureContext(int vehicle,uint model,string label,uint selected,bool hasEquipped,uint equipped){
        string vehicleName=Enum.GetName(typeof(VehicleHash),(VehicleHash)model);
        if(vehicleName==null)vehicleName=String.IsNullOrEmpty(label) ? "unknown" : label;
        return "vehicle="+(vehicle==0 ? "on_foot" : vehicleName+"(0x"+model.ToString("X8")+") vehicle_handle="+vehicle)
            +" equipped_weapon="+(hasEquipped ? PictureWeaponName(equipped) : "unavailable")
            +" selected_weapon="+PictureWeaponName(selected);
    }
    [DllImport("gtavxr_native_openxr.dll", CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrDrivingTrace1(int action);
    [DllImport("gtavxr_native_openxr.dll", CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrDrivingPoll1([MarshalAs(UnmanagedType.LPWStr)] string folder,
        [MarshalAs(UnmanagedType.LPStr)] string observation,int role);
    bool drivingTraceExport=true,recordingDrive;
    int lastDrivePoll,traceVehicle;
    string traceLabel;
    Vehicle traceCar;
    void DrivingSample(int now,int vehicle,int car,int bike,bool stop=false){
        if(!drivingTraceExport || (!stop && unchecked((uint)(now-lastDrivePoll))<(recordingDrive?35u:200u)))return;
        lastDrivePoll=now;
        try{
            if(GtavxrDrivingTrace1(0)<=0){recordingDrive=false;traceCar=null;return;}
            recordingDrive=true;
            bool driver=vehicle!=0 && (vehicle==car || vehicle==bike);
            string row="0,none,foot,none,,,,,,,,,";
            if(!stop && vehicle!=0){
                if(traceVehicle!=vehicle || traceCar==null){
                    traceVehicle=vehicle;
                    traceCar=Entity.FromHandle(vehicle) as Vehicle;
                    uint model=Function.Call<uint>(Hash.GET_ENTITY_MODEL,vehicle);
                    string label=Function.Call<string>(Hash.GET_DISPLAY_NAME_FROM_VEHICLE_MODEL,model) ?? "unknown";
                    traceLabel=model.ToString("X8")+"_"+label.Replace(',','_').Replace('\r','_').Replace('\n','_');
                }
                if(traceCar!=null && traceCar.Exists()){
                    string kind=cycleVehicle ? "bicycle" : quadVehicle ? "quad" : bike!=0 ? "motorcycle" : driveVehicleType.ToString();
                    row=String.Format(CultureInfo.InvariantCulture,
                        "{0},{1},{2},{3},{4:F3},{5:F4},{6:F3},{7:F3},{8:F3},{9},{10:F4},{11:F4},{12:F4}",
                        vehicle,traceLabel,kind,driver?"driver":"other",traceCar.Speed,traceCar.SteeringScale,
                        traceCar.SteeringAngle,car!=0?steeringLockDegrees:0f,traceCar.CurrentRPM,traceCar.CurrentGear,
                        Function.Call<float>(Hash.GET_CONTROL_NORMAL,0,(int)Control.VehicleMoveLeftRight),
                        Function.Call<float>(Hash.GET_CONTROL_NORMAL,0,(int)Control.VehicleAccelerate),
                        Function.Call<float>(Hash.GET_CONTROL_NORMAL,0,(int)Control.VehicleBrake));
                }
            }else traceCar=null;
            int result=GtavxrDrivingPoll1(sessionDirectory,row,stop ? -1 : driver ? 1 : 0);
            if(result<0){
                recordingDrive=false;
                if(!stop)GTA.UI.Screen.ShowSubtitle(result==-1?"Driving log saved in this session.":
                    result==-3?"Driving log saved. No driving samples.":"Driving log could not be saved.",3500);
            }
        }catch(EntryPointNotFoundException){drivingTraceExport=false;}
        catch(Exception){ // Never interrupt gameplay if reading a disappearing vehicle fails.
            traceCar=null;
            if(recordingDrive)GtavxrDrivingPoll1(sessionDirectory,"0,unavailable,unknown,unknown,,,,,,,,,",0);
        }
    }

    void SamplePicture(int vehicle,int car,Ped ped){
        if(!carPictureExport && !pictureContextExport)return;
        try{
            int timer=GtavxrTestPicture1(0);
            if(timer!=1 && timer!=-1)return;
            if(pictureContextExport){
                string context="player=unavailable";
                if(ped!=null && ped.Exists()){
                    uint model=vehicle==0 ? 0 : Function.Call<uint>(Hash.GET_ENTITY_MODEL,vehicle);
                    string label=vehicle==0 ? null : Function.Call<string>(Hash.GET_DISPLAY_NAME_FROM_VEHICLE_MODEL,model);
                    uint selected=Function.Call<uint>(Hash.GET_SELECTED_PED_WEAPON,ped);
                    bool read=Function.Call<bool>(Hash.GET_CURRENT_PED_WEAPON,ped,pictureWeapon,true);
                    context=PictureContext(vehicle,model,label,selected,read,read ? pictureWeapon.GetResult<uint>() : 0u);
                }
                try{GtavxrPictureContext1(context);}
                catch(EntryPointNotFoundException){pictureContextExport=false;}
            }
            if(!carPictureExport || car==0 || ped==null)return;
            float left=float.NaN,right=float.NaN;
            if(wheelBone!=null && ReadWheelGeometry(car)){
                left=PalmRimDistance(ped,0);right=PalmRimDistance(ped,1);
            }
            try{GtavxrCarPictureSample1(car,Function.Call<bool>(Hash.IS_PED_DOING_DRIVEBY,ped) ? 1 : 0,left,right);}
            catch(EntryPointNotFoundException){carPictureExport=false;}
        }catch(EntryPointNotFoundException){carPictureExport=pictureContextExport=false;}
    }
    float PalmRimDistance(Ped ped,int h){
        Vector3 wrist=Function.Call<Vector3>(Hash.GET_PED_BONE_COORDS,ped,
            (int)(h==0 ? Bone.SkelLeftHand : Bone.SkelRightHand),0f,0f,0f);
        Vector3 knuckle=Function.Call<Vector3>(Hash.GET_PED_BONE_COORDS,ped,(int)middleRoots[h],0f,0f,0f);
        var span=(wrist-knuckle).Length();
        if(!(span>.015f && span<.18f))return float.NaN;
        Vector3 delta=(wrist+knuckle)*.5f-new Vector3(wheelGeometry[0],wheelGeometry[1],wheelGeometry[2]);
        Vector3 normal=new Vector3(wheelGeometry[3],wheelGeometry[4],wheelGeometry[5]);
        float depth=Vector3.Dot(delta,normal);
        float radius=(delta-normal*depth).Length();
        return (float)Math.Sqrt(depth*depth+(radius-.18f)*(radius-.18f));
    }

    void ReportWheel(int car,Ped driver=null){
        if(!wheelExport || (car==0 && reportedCar==0))return;
        bool measured=false;
        if(car!=reportedCar){
            carHands.ReleaseCar();
            observeCarPalms=wheelMeasured=wheelFrameKnown=false;
            driverVehicle=car!=0 ? Entity.FromHandle(car) as Vehicle : null;
            wheelIndex=driverVehicle!=null ? Function.Call<int>(Hash.GET_ENTITY_BONE_INDEX_BY_NAME,car,"steeringwheel") : -1;
            wheelBone=wheelIndex>=0 ? driverVehicle.Bones[wheelIndex] : null;
            wheelTravelDegrees=wheelBone!=null && driver!=null ? carHands.WheelTravelDegrees(driver,driverVehicle) : 0f;
            var handling=driverVehicle!=null ? driverVehicle.HandlingData : null;
            float limit=handling!=null && handling.IsValid ? handling.SteeringLock : 0f;
            steeringLockDegrees=limit>.01f && limit<3.15f ? limit*(180f/(float)Math.PI) : 0f;
        }
        if(car!=0 && !wheelMeasured && wheelBone!=null && Function.Call<float>(Hash.GET_ENTITY_SPEED,car)<.35f){
            measured=ReadWheelGeometry(car);
        }
        int running=car!=0 && Function.Call<bool>(Hash.GET_IS_VEHICLE_ENGINE_RUNNING,car) ? 1 : 0;
        try{wheelMeasured=GtavxrCarWheel1(car,running,measured ? 1 : 0,wheelGeometry)!=0;}
        catch(EntryPointNotFoundException){wheelExport=false;}
        reportedCar=car;
    }
    bool riding;
    long rideTicks, maxSampleTicks;
    int rideSamples, rideCallbacks;
    readonly string sessionDirectory = Environment.GetEnvironmentVariable("GTAVXR_SESSION_DIR");
    readonly RiderPoseTrace poseTrace;
    readonly BikeBodyPose bodyPose;
    int lastContactTime;
    readonly float[] errors = new float[6];
    static readonly Bone[] middleRoots = { Bone.SkelLeftFinger20, Bone.SkelRightFinger20 };

    const ulong IS_PED_STANDING_IN_COVER = 0x6A03BF943D767C93; // not in this SHVDN Hash enum
    const ulong IS_THIS_MODEL_A_QUADBIKE = 0xCD8C08FA7D84C27E;
    bool bridge = true;
    bool gripExport = true;
    int lastBike;
    readonly int[] gripBones = new int[2];
    // Vehicle-local left XYZ and right XYZ, in metres (right, forward, up).
    readonly float[] points = new float[6];

    public GtavxrPsvr2Crouch()
    {
        poseTrace = new RiderPoseTrace(sessionDirectory);
        bodyPose = new BikeBodyPose(sessionDirectory,message=>GTA.UI.Screen.ShowSubtitle(message,4500));
        Interval = 0;
        Tick += OnTick;
        Aborted += delegate {
            story.Stop();
            DeleteArcProps();

            if(recordingDrive)DrivingSample(Environment.TickCount,0,0,0,true);
            ReleaseScopeAim();
            CloseHandset();
            recoilClip.Dispose();
            carHands.ReleaseCar();
            bodyPose.Leave();
            poseTrace.Close();
            FinishRide();
            if (bridge){ReportBikePhone(0,null);ReportMotor(0);ReportWheel(0);ReportGrips(0, 0, Environment.TickCount);}
        };
    }

    void StorePoint(int offset, Vector3 point)
    {
        points[offset] = point.X;
        points[offset + 1] = point.Y;
        points[offset + 2] = point.Z;
    }

    // Compare the game's animated palm center to its same-side hbgrip in the
    // same simulation tick. Distances are diagnostic only, in bike-local metres.
    void ReportContact(int bike, int ped, int now, bool onGrip=false)
    {
        if (!onGrip && (!contactExport || unchecked((uint)(now - lastContactTime)) < 2000)) return;
        lastContactTime = now;
        int valid = 0;
        for (int h = 0; h < 2; h++)
        {
            int wrist = armBones[3*h+2];
            int root = Function.Call<int>(Hash.GET_PED_BONE_INDEX, ped, (int)middleRoots[h]);
            if (wrist <= 0 || root <= 0 || wrist == root) continue;
            Vector3 a = Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE, ped, wrist);
            Vector3 b = Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE, ped, root);
            Vector3 palm = (a + b) * 0.5f;
            Vector3 local = Function.Call<Vector3>(Hash.GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS, bike, palm.X, palm.Y, palm.Z);
            errors[3*h] = local.X - points[3*h];
            errors[3*h+1] = local.Y - points[3*h+1];
            errors[3*h+2] = local.Z - points[3*h+2];
            valid |= 1 << h;
        }
        try { GtavxrPsvr2SetBikeContact1(bike, valid, errors); }
        catch (EntryPointNotFoundException) { contactExport = false; }
    }

    void SampleArms(int bike, int ped, int now)
    {
        uint model = Function.Call<uint>(Hash.GET_ENTITY_MODEL, ped);
        bool newRider = riderPed != ped || riderModel != model;
        if (newRider)
        {
            riderPed = ped;
            riderModel = model;
            Array.Clear(armLengths, 0, armLengths.Length);
        }
        if (newRider || (missingArmBones && unchecked((uint)(now-lastBoneLookup)) >= 1000))
        {
            lastBoneLookup=now;
            missingArmBones=false;
            for (int i=0; i<armTags.Length; ++i)
            {
                if (newRider || armBones[i]<=0)
                    armBones[i]=Function.Call<int>(Hash.GET_PED_BONE_INDEX,ped,armTags[i]);
                if (armBones[i]<=0) missingArmBones=true;
            }
        }
        bool measure = newRider || unchecked((uint)(now - lastLengthCheck)) >= 240;
        if (measure) lastLengthCheck = now;
        for (int h = 0; h < 2; h++)
        {
            int i = h * 3, j = h * 4;
            arms[j + 3] = 0; // missing bones disable only this arm
            shoulderZ[h]=float.NaN;
            if (armBones[i]<=0) continue;
            Vector3 shoulder = Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE, ped, armBones[i]);
            shoulderZ[h]=shoulder.Z;
            Vector3 local = Function.Call<Vector3>(Hash.GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS,
                bike, shoulder.X, shoulder.Y, shoulder.Z);
            arms[j] = local.X;
            arms[j+1] = local.Y;
            arms[j+2] = local.Z;
            // The seated eye measurement needs only the upper-arm pivots.
            if (armBones[i+1]<=0 || armBones[i+2]<=0 || armBones[i]==armBones[i+1] ||
                armBones[i+1]==armBones[i+2]) continue;
            if (measure && armLengths[h] == 0)
            {
                Vector3 elbow = Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE, ped, armBones[i+1]);
                Vector3 wrist = Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE, ped, armBones[i+2]);
                float upper = (shoulder - elbow).Length(), lower = (wrist - elbow).Length();
                float length = upper + lower;
                // Extended host arms have a .985 chord/length ratio. Require a
                // clearly bent arm so a stretched measurement never becomes its rest length.
                if (upper > .14f && upper < .44f && lower > .13f && lower < .42f &&
                    (wrist - shoulder).Length() < .95f * length)
                    armLengths[h] = length;
            }
            // Bootstrap with the measured 1.0.5 rider until a bent pose is available.
            arms[j+3] = armLengths[h] > 0 ? armLengths[h] : .533f;
        }
    }

    Vehicle motorVehicle;
    bool telemetryExport=true;
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern void GtavxrDrivingEngine1(int vehicle,int radio,float rpm,float throttle);
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrDrivingEngine2(int vehicle,int radio,float rpm,float throttle,int gear);
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrDrivingEngine4(int vehicle,int radio,float rpm,float throttle,int gear,int inAir,float velocityZ);
    bool airMotor=true,extendedMotor=true,wantGear,wantRpm;
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrRainExposure1(float level,int bike);
    bool rainExport=true,rainPending;
    ShapeTestHandle rainProbe;
    int rainNext,rainPed,rainVehicle;
    float rainDepth;
    void ReportRain(Ped p,int vehicle,int bike,int now){
        if(!rainExport)return;
        try{
            // Poll a pending overhead trace once per script sample. Never wait for geometry.
            if(rainPending){
                ShapeTestResult result;
                int status=(int)rainProbe.GetResult(out result);
                if(status==1)return;
                rainPending=false;
                bool exposed=status==2 && !result.DidHit && p!=null && p.Handle==rainPed && vehicle==rainVehicle;
                GtavxrRainExposure1(exposed ? rainDepth : 0,bike);
            }
            if(unchecked(now-rainNext)<0 && rainNext!=0)return;
            rainNext=unchecked(now+200);
            if(GtavxrRainExposure1(-1,bike)==0)return;
            // Leave closed vehicles, swimming and interiors silent.
            rainDepth=Function.Call<float>(Hash.GET_RAIN_LEVEL);
            if(!(rainDepth>.025f) || p==null || !p.Exists() || !p.IsAlive || (vehicle!=0 && bike==0) ||
               Function.Call<int>(Hash.GET_INTERIOR_FROM_ENTITY,p)!=0 ||
               Function.Call<bool>(Hash.IS_PED_SWIMMING,p)){
                GtavxrRainExposure1(0,bike);return;
            }
            rainVehicle=vehicle;rainPed=p.Handle;
            Vector3 from=p.Position+new Vector3(0,0,.60f);
            rainProbe=ShapeTest.StartTestLOSProbe(from,from+new Vector3(0,0,45f),
                (IntersectFlags)(1|16),p,(ShapeTestOptions)4);
            rainPending=!rainProbe.IsRequestFailed;
            if(!rainPending)GtavxrRainExposure1(0,bike);
        }catch(EntryPointNotFoundException){rainExport=false;}
    }
    void ReportMotor(int vehicle){
        if(!telemetryExport || (vehicle==0 && motorVehicle==null))return;
        if(vehicle==0 || motorVehicle==null || motorVehicle.Handle!=vehicle)
            motorVehicle=vehicle!=0 ? Entity.FromHandle(vehicle) as Vehicle : null;
        // 255 is GTA's Radio Off station. Unknown stations and retunes use telemetry.
        bool radio=motorVehicle==null || Function.Call<int>(Hash.GET_PLAYER_RADIO_STATION_INDEX)!=255 ||
                   Function.Call<bool>(Hash.IS_RADIO_RETUNING);
        float rpm=(radio || wantRpm) && motorVehicle!=null ? motorVehicle.CurrentRPM : 0;
        float throttle=(radio || wantRpm) && motorVehicle!=null ? motorVehicle.Throttle : 0;
        if(airMotor){
            try{
                // Entity airborne state, not "all wheels" (false in a wheelie).
                int air=motorVehicle==null ? -1 : motorVehicle.IsInAir ? 1 : 0;
                float vz=air==1 ? motorVehicle.Velocity.Z : 0;
                int requests=GtavxrDrivingEngine4(vehicle,radio ? 1 : 0,rpm,throttle,
                    wantGear && motorVehicle!=null ? motorVehicle.CurrentGear : 0,air,vz);
                wantGear=(requests&1)!=0;
                wantRpm=(requests&2)!=0;
                return;
            }catch(EntryPointNotFoundException){airMotor=false;}
        }
        if(extendedMotor){
            try{wantGear=GtavxrDrivingEngine2(vehicle,radio ? 1 : 0,rpm,throttle,wantGear && motorVehicle!=null ? motorVehicle.CurrentGear : 0)!=0;return;}
            catch(EntryPointNotFoundException){extendedMotor=false;}
        }
        try{GtavxrDrivingEngine1(vehicle,radio ? 1 : 0,rpm,throttle);}
        catch(EntryPointNotFoundException){telemetryExport=false;}
    }
    bool engineExport=true;
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern void GtavxrBikeEngine1(int running);
    void ReportGrips(int bike, int ped, int now)
    {
        if (!gripExport || (bike == 0 && lastBike == 0)) return;
        if (bike != lastBike)
        {
            poseTrace.ChangeMount();
            riderPed = 0;
        }
        if (bike != lastBike && bike != 0)
        {
            bikeModel = Function.Call<uint>(Hash.GET_ENTITY_MODEL, bike);
            gripBones[0] = Function.Call<int>(Hash.GET_ENTITY_BONE_INDEX_BY_NAME, bike, "hbgrip_l");
            gripBones[1] = Function.Call<int>(Hash.GET_ENTITY_BONE_INDEX_BY_NAME, bike, "hbgrip_r");
            VehicleRouteLog(String.Format(CultureInfo.InvariantCulture,
                "vehicle={0} model={1:X8} grip_bones={2}/{3}",bike,bikeModel,gripBones[0],gripBones[1]));
        }
        lastBike = bike;
        if(engineExport){
            try{GtavxrBikeEngine1(bike!=0 && Function.Call<bool>(Hash.GET_IS_VEHICLE_ENGINE_RUNNING,bike) ? 1 : 0);}
            catch(EntryPointNotFoundException){engineExport=false;}
        }
        long poseStart = poseTrace.Enabled ? Stopwatch.GetTimestamp() : 0;
        int reportedBike = 0;
        if (bike != 0 && gripBones[0] >= 0 && gripBones[1] >= 0 && gripBones[0] != gripBones[1])
        {
            for (int hand = 0; hand < 2; hand++)
            {
                Vector3 world = Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE, bike, gripBones[hand]);
                worldBars = hand==0 ? world : (worldBars+world)*.5f;
                Vector3 local = Function.Call<Vector3>(Hash.GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS, bike, world.X, world.Y, world.Z);
                StorePoint(hand * 3, local);
            }
            reportedBike = bike;
        }
        if (riderExport)
        {
            if (bike != 0) SampleArms(bike, ped, now);
            try {
                int request=GtavxrPsvr2SetBikeGrips3(bike, bike != 0 ? bikeModel : 0, reportedBike != 0 ? points : null,
                    reportedBike != 0 ? arms : null);
                if (reportedBike != 0 && request==1) SampleFace(bike,ped,now);
                if (reportedBike != 0 && request==2) ReportContact(bike,ped,now,true);
            }
            catch (EntryPointNotFoundException) { riderExport = false; }
        }
        if (!riderExport && modelExport)
        {
            try { GtavxrPsvr2SetBikeGrips2(bike, bike != 0 ? bikeModel : 0, reportedBike != 0 ? points : null); }
            catch (EntryPointNotFoundException) { modelExport = false; }
        }
        if (!riderExport && !modelExport)
        {
            try { GtavxrPsvr2SetBikeGrips1(reportedBike, points); }
            catch (EntryPointNotFoundException) { gripExport = false; }
        }
        if (reportedBike != 0)
        {
            if (poseTrace.Enabled) poseTrace.Sample(reportedBike, bikeModel, ped, points, poseStart);
            ReportContact(reportedBike, ped, now);
        }
    }

    // Write once per ride, outside the riding loop. The timing includes only this
    // script's sampled callbacks. XR frame timing is recorded separately by the bridge.
    void FinishRide()
    {
        if (rideSamples == 0) return;
        if (!String.IsNullOrEmpty(sessionDirectory))
        {
            double msPerTick = 1000.0 / Stopwatch.Frequency;
            string line = String.Format(CultureInfo.InvariantCulture,
                "bike callbacks={0} samples={1} avg_sample_ms={2:F3} max_sample_ms={3:F3} ms_per_callback={4:F3}\n",
                rideCallbacks, rideSamples, rideTicks * msPerTick / rideSamples,
                maxSampleTicks * msPerTick, rideTicks * msPerTick / rideCallbacks);
            try { File.AppendAllText(Path.Combine(sessionDirectory, "bike-script-timing.log"), line); }
            catch (IOException) { }
            catch (UnauthorizedAccessException) { }
        }
        rideSamples = rideCallbacks = 0;
        rideTicks = maxSampleTicks = 0;
    }

    readonly StoryInteractions story=new StoryInteractions();
    readonly StickSprint sprint = new StickSprint();
    int jumpReceipts,stealthReceipts;
    void FootReceipt(string action,bool applied,int state){
        if(String.IsNullOrEmpty(sessionDirectory))return;
        string line=String.Format(CultureInfo.InvariantCulture,"{0} {1} applied={2} state={3}",
            Game.GameTime,action,applied,state);
        try{File.AppendAllText(Path.Combine(sessionDirectory,"foot-controls.log"),line+Environment.NewLine);}
        catch(IOException){} catch(UnauthorizedAccessException){}
    }

    // The same two frontend actions cover Story Mode mission results on foot
    // and in vehicles. MISHSTA can stay cached after the card disappears.
    internal const int ResultAccept=32, ResultExpand=64;
    internal static int ResultAction(int input,bool labels,bool watcher,bool restricted,bool blocked){
        if(blocked || !(labels && watcher || (labels || watcher) && restricted))return 0;
        switch(input & (ResultAccept|ResultExpand)){
            case ResultAccept: return (int)Control.FrontendEndscreenAccept;
            case ResultExpand: return (int)Control.FrontendEndscreenExpand;
            default: return 0;
        }
    }
    uint resultScript;
    int resultReceipts;
    bool ApplyResultPress(int controls){
        if((controls & (ResultAccept|ResultExpand))==0)return false;
        // Probe only on an XR button edge. Neither general menu confirm nor
        // the mission-complete audio cue reliably identifies this screen.
        bool labels=Function.Call<bool>(Hash.HAS_THIS_ADDITIONAL_TEXT_LOADED,"MISHSTA",3);
        if(resultScript==0)resultScript=Function.Call<uint>(Hash.GET_HASH_KEY,"mission_stat_watcher");
        bool watcher=Function.Call<int>(Hash.GET_NUMBER_OF_THREADS_RUNNING_THE_SCRIPT_WITH_THIS_HASH,resultScript)>0;
        if(!labels && !watcher)return false;
        bool restricted=!Function.Call<bool>(Hash.IS_CONTROL_ENABLED,0,21) &&
            (!Function.Call<bool>(Hash.IS_CONTROL_ENABLED,0,37) ||
             !Function.Call<bool>(Hash.IS_CONTROL_ENABLED,2,200));
        bool blocked=Game.IsPaused || Function.Call<bool>(Hash.IS_PAUSE_MENU_ACTIVE) ||
            Function.Call<bool>(Hash.IS_WARNING_MESSAGE_ACTIVE) || Function.Call<bool>(Hash.IS_CUTSCENE_ACTIVE);
        int action=ResultAction(controls,labels,watcher,restricted,blocked);
        if(action==0)return false;
        bool applied=Function.Call<bool>(Hash.SET_CONTROL_VALUE_NEXT_FRAME,2,action,1f);
        if(resultReceipts<16){
            resultReceipts++;
            FootReceipt("Mission results action="+action+" labels="+labels+" watcher="+watcher+
                " restricted="+restricted,applied,controls);
        }
        // A later mission can have a waiting watcher and cached labels. The
        // endscreen action is inert then. Keep ordinary movement available
        // unless the results script has actually restricted the gameplay pad.
        return restricted;
    }

    readonly ClimbApproach climb=new ClimbApproach();
    bool nativeApproach;
    int lastClimbState,lastClimbLog,climbLogs,approachActor;
    bool LadderState(Ped player,int state,int now){
        if((state&16)==0){
            nativeApproach=false;approachActor=lastClimbState=0;
            climb.Update(0,now,false,new Vector3(),false);
            return false;
        }
        if(approachActor!=player.Handle)nativeApproach=false;
        approachActor=player.Handle;
        bool attached=Function.Call<bool>(Hash.GET_PED_CONFIG_FLAG,player,(int)PedConfigFlagToggles.IsClimbingLadder,true);
        bool waiting=Function.Call<bool>(Hash.GET_PED_RESET_FLAG,player,(int)PedResetFlagToggles.LadderBlockingMovement);
        bool top=Function.Call<bool>(Hash.GET_PED_RESET_FLAG,player,(int)PedResetFlagToggles.IsNearLadder);
        int flags=(attached?1:0)|(waiting?2:0)|(top?4:0)|(nativeApproach?8:0);
        if(flags!=lastClimbState && climbLogs<64 && (flags!=8 || unchecked((uint)(now-lastClimbLog))>=800)){
            lastClimbLog=now;climbLogs++;
            FootReceipt("Travel attached="+attached+" waiting="+waiting+" top="+top+
                " approach="+nativeApproach+" disabled="+Function.Call<bool>(Hash.GET_PED_CONFIG_FLAG,player,
                    (int)PedConfigFlagToggles.DisableLadderClimbing,true)+" pos="+player.Position,
                attached,state);
        }
        lastClimbState=flags;
        return attached || waiting || top;
    }

    void ApplyFootMovement(Ped player,int state,int controls,int now,bool ladder){
        const int forward=4,primary=8,jump=16;
        bool walking=(controls&ClimbApproach.Forward)!=0;
        bool onFoot=(walking || (controls&(forward|primary|jump))!=0) && (state&16)!=0 && !ladder &&
            Function.Call<bool>(Hash.IS_PED_ON_FOOT,player) && Function.Call<bool>(Hash.IS_PLAYER_CONTROL_ON,Game.Player.Handle) &&
            !Game.IsPaused && !Function.Call<bool>(Hash.IS_PAUSE_MENU_ACTIVE) &&
            !Function.Call<bool>(Hash.IS_WARNING_MESSAGE_ACTIVE) && !Function.Call<bool>(Hash.IS_CUTSCENE_ACTIVE) &&
            !Function.Call<bool>(Hash.IS_PED_RUNNING_MOBILE_PHONE_TASK,player) && !Function.Call<bool>(Hash.IS_HUD_COMPONENT_ACTIVE,19);
        bool canRun=onFoot && (walking || (controls&forward)!=0) && (state&3)==0 && (controls&1)==0 &&
            !Function.Call<bool>(Hash.IS_PED_IN_COVER,player,false) && !Function.Call<bool>(Hash.IS_PLAYER_FREE_AIMING,Game.Player.Handle);
        bool approach=walking && canRun;
        nativeApproach=climb.Update((state&16)!=0 ? player.Handle : 0,now,approach,
            approach ? player.Position : new Vector3(),ladder);
        if(ladder){sprint.Down(false,now);return;}
        if((controls&jump)!=0){
            bool applied=false;
            if(onFoot){
                // The host can mask the stock jump action when assigning face
                // buttons. Enable the requested action only on this game tick.
                if(!Function.Call<bool>(Hash.IS_CONTROL_ENABLED,0,(int)Control.Jump))
                    Function.Call(Hash.ENABLE_CONTROL_ACTION,0,(int)Control.Jump,true);
                applied=Function.Call<bool>(Hash.SET_CONTROL_VALUE_NEXT_FRAME,0,(int)Control.Jump,1f);
            }
            if(jumpReceipts<48){
                jumpReceipts++;
                FootReceipt("Cross/A jump allowed="+onFoot+" approach="+nativeApproach+
                    " forward="+walking+" enabled="+Function.Call<bool>(Hash.IS_CONTROL_ENABLED,0,(int)Control.Jump)+
                    " pos="+player.Position,applied,state);
            }
        }
        bool requested=canRun && !nativeApproach && (controls&forward)!=0;
        if(sprint.Down(requested,now))
            Function.Call(Hash.SET_CONTROL_VALUE_NEXT_FRAME,0,(int)Control.Sprint,1f);
        else if(onFoot && (controls&primary)!=0)
            Function.Call(Hash.DISABLE_CONTROL_ACTION,0,(int)Control.Sprint,true);
    }

    bool FootSampleDue(int now){
        if(unchecked((uint)(now-lastFootAttempt))<750)return false;
        lastFootAttempt=now;return true;
    }

    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrCharacterWheelAxes1(int opened);
    bool wheelAxesExport=true,switchWheelVisible;
    internal static bool SwitchWheelEffect(){
        return Function.Call<bool>(Hash.ANIMPOSTFX_IS_RUNNING,"SwitchHUDMichaelIn") ||
            Function.Call<bool>(Hash.ANIMPOSTFX_IS_RUNNING,"SwitchHUDFranklinIn") ||
            Function.Call<bool>(Hash.ANIMPOSTFX_IS_RUNNING,"SwitchHUDTrevorIn") ||
            Function.Call<bool>(Hash.ANIMPOSTFX_IS_RUNNING,"SwitchHUDIn");
    }
    [DllImport("gtavxr_native_openxr.dll", CallingConvention=CallingConvention.Cdecl)]
    static extern uint GtavxrShotgunLight1(uint weapon);
    const uint ShotgunLamp=0x7BC4CDDCu;
    uint lampWeapon;
    int lampPed,lampChecked,lampLines,lampPressed,lampObserve;
    bool lampExport=true,lampPending,lampObserving;
    void LampLog(string text){
        if(lampLines>=32 || String.IsNullOrEmpty(sessionDirectory))return;
        lampLines++;
        try{File.AppendAllText(Path.Combine(sessionDirectory,"shotgun-light.log"),Environment.TickCount+" "+text+Environment.NewLine);}
        catch(IOException){}catch(UnauthorizedAccessException){}
    }
    internal static bool NativeWeaponWheelOpen(){
        return Function.Call<bool>(Hash.IS_HUD_COMPONENT_ACTIVE,19) &&
            (Function.Call<bool>(Hash.IS_CONTROL_PRESSED,0,37) || Function.Call<bool>(Hash.IS_DISABLED_CONTROL_PRESSED,0,37));
    }
    void ApplyShotgunLight(){
        if(!lampExport)return;
        int now=Environment.TickCount;
        Ped p=Game.Player.Character;
        uint previous=lampWeapon;
        int actor=p==null?0:p.Handle;
        if(actor!=lampPed || unchecked((uint)(now-lampChecked))>=75){
            lampChecked=now;lampWeapon=0;
            if(p!=null && p.Exists() && p.IsAlive && !p.IsInVehicle() && !Game.IsPaused &&
               Game.Player.CanControlCharacter && !NativeWeaponWheelOpen() &&
               !Function.Call<bool>(Hash.IS_PED_RUNNING_MOBILE_PHONE_TASK,p)){
                uint w=Function.Call<uint>(Hash.GET_SELECTED_PED_WEAPON,p);
                if(Function.Call<uint>(Hash.GET_WEAPONTYPE_GROUP,w)==(uint)WeaponGroup.Shotgun &&
                   Function.Call<bool>(Hash.HAS_PED_GOT_WEAPON_COMPONENT,p,w,ShotgunLamp))lampWeapon=w;
            }
        }
        if(lampPed!=actor || previous!=lampWeapon){
            lampPending=lampObserving=false;lampPed=actor;
        }
        uint state;
        try{state=GtavxrShotgunLight1(lampWeapon);}
        catch(EntryPointNotFoundException){lampExport=false;return;}
        if(lampWeapon==0 || Game.IsPaused || ((state&15)==0 && !lampObserving)){
            lampPending=false;return;
        }
        if(p==null || !p.Exists() || p.IsInVehicle() || !Game.Player.CanControlCharacter ||
           Function.Call<uint>(Hash.GET_SELECTED_PED_WEAPON,p)!=lampWeapon || NativeWeaponWheelOpen() ||
           Function.Call<bool>(Hash.IS_PED_RUNNING_MOBILE_PHONE_TASK,p)){
            lampPending=lampObserving=false;return;
        }
        bool grip=(state&2)!=0;
        if(grip)Function.Call(Hash.SET_CONTROL_VALUE_NEXT_FRAME,0,25,1f);
        if((state&9)!=0){
            lampPending=grip && (state&1)!=0;lampPressed=now;
            lampObserving=true;lampObserve=now;
            LampLog("weapon="+lampWeapon.ToString("X8")+" support="+(grip?"grip":(state&4)!=0?"trigger":"none")+
                " captured="+((state&1)!=0)+" aim="+Function.Call<bool>(Hash.IS_PLAYER_FREE_AIMING,Game.Player.Handle)+
                " nativeBefore="+Function.Call<bool>((Hash)0x4B7620C47217126CUL,p));
        }
        if(!grip || unchecked((uint)(now-lampPressed))>350)lampPending=false;
        if(lampPending && Function.Call<bool>(Hash.IS_PLAYER_FREE_AIMING,Game.Player.Handle)){
            Function.Call(Hash.SET_CONTROL_VALUE_NEXT_FRAME,0,54,1f);
            lampPending=false;lampObserve=now;LampLog("accessory_control=pressed");
        }
        if(lampObserving && !lampPending && unchecked((uint)(now-lampObserve))>=150){
            lampObserving=false;LampLog("observed aim="+Function.Call<bool>(Hash.IS_PLAYER_FREE_AIMING,Game.Player.Handle)+
                " nativeAfter="+Function.Call<bool>((Hash)0x4B7620C47217126CUL,p));
        }
    }
    void ApplyCharacterWheel(){
        if(!wheelAxesExport)return;
        int axes;
        try{axes=GtavxrCharacterWheelAxes1(0);}
        catch(EntryPointNotFoundException){wheelAxesExport=false;return;}
        bool open=story.RouteWheel(axes,sessionDirectory);
        if(open || switchWheelVisible)GtavxrCharacterWheelAxes1(open ? 1 : -1);
        switchWheelVisible=open;
    }

    // Legacy exposes El Strickler's metadata to Give All. Its native fire
    // animation can dereference a missing model resource on this runtime.
    const uint ElStrickler = 0x8DBEA147u;
    int lastWheelPed, lastWheelCheck;

    void GuardLegacyWeaponSelection()
    {
        Ped ped = Game.Player.Character;
        if (ped == null || !ped.Exists()) return;
        int now = Game.GameTime;
        bool selected = Function.Call<uint>(Hash.GET_SELECTED_PED_WEAPON, ped) == ElStrickler;
        if (!selected && ped.Handle == lastWheelPed &&
            unchecked((uint)(now - lastWheelCheck)) < 250) return;
        lastWheelPed = ped.Handle;
        lastWheelCheck = now;
        if (!selected && !Function.Call<bool>(Hash.HAS_PED_GOT_WEAPON, ped, ElStrickler, false)) return;
        Function.Call(Hash.SET_CAN_PED_SELECT_INVENTORY_WEAPON, ped, ElStrickler, false);
        if (selected)
        {
            Function.Call(Hash.DISABLE_PLAYER_FIRING, Game.Player.Handle, true);
            Function.Call(Hash.SET_CURRENT_PED_WEAPON, ped, (uint)WeaponHash.Unarmed, true);
        }
    }

    // Sample the game's HUD on its script thread. The native wheel can bypass
    // the XR list/radial overlay. Keep held inputs distinct from visible UI.
    [DllImport("gtavxr_native_openxr.dll", CallingConvention=CallingConvention.Cdecl)]
    static extern void GtavxrHudTiming1(int flags);
    bool reportHudTiming=true;
    [DllImport("gtavxr_native_openxr.dll", CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrWheelSelectionInput1();
    readonly WheelChoice wheelChoice=new WheelChoice();
    bool wheelChoiceExport=true;
    int wheelChoiceRows,checkChoicePed,checkChoiceCar,checkChoiceAt;
    uint checkChoiceWeapon;

    void SelectionReceipt(string text){
        if(wheelChoiceRows>=60 || String.IsNullOrEmpty(sessionDirectory))return;
        ++wheelChoiceRows;
        try{File.AppendAllText(Path.Combine(sessionDirectory,"weapon-wheel.log"),Environment.TickCount+" "+text+Environment.NewLine);}
        catch(IOException){}catch(UnauthorizedAccessException){}
    }

    void UpdateWheelChoice(bool visible,bool held){
        if(checkChoiceWeapon!=0 && unchecked(Environment.TickCount-checkChoiceAt)>=0){
            uint wanted=checkChoiceWeapon;checkChoiceWeapon=0;
            Ped actor=Game.Player.Character;
            if(actor!=null && actor.Exists() && actor.Handle==checkChoicePed &&
               (Function.Call<bool>(Hash.IS_PED_IN_ANY_VEHICLE,actor,false) ? Function.Call<int>(Hash.GET_VEHICLE_PED_IS_IN,actor,false) : 0)==checkChoiceCar){
                uint selectedNow=Function.Call<uint>(Hash.GET_SELECTED_PED_WEAPON,actor);
                uint currentNow=Function.Call<bool>(Hash.GET_CURRENT_PED_WEAPON,actor,drawWeapon,true) ? drawWeapon.GetResult<uint>() : 0;
                int obj=Function.Call<int>(Hash.GET_CURRENT_PED_WEAPON_ENTITY_INDEX,actor,0);
                uint model=obj!=0 ? Function.Call<uint>(Hash.GET_ENTITY_MODEL,obj) : 0;
                SelectionReceipt("result wanted="+wanted.ToString("X8")+" selected="+selectedNow.ToString("X8")+
                    " equipped="+currentNow.ToString("X8")+" model="+model.ToString("X8")+
                    " visible="+(obj!=0 && Function.Call<bool>(Hash.IS_ENTITY_VISIBLE,obj) && Function.Call<int>(Hash.GET_ENTITY_ALPHA,obj)>0));
            }
        }
        if(!wheelChoiceExport || (!visible && !wheelChoice.Active))return;
        int input;
        try{input=GtavxrWheelSelectionInput1();}catch(EntryPointNotFoundException){wheelChoiceExport=false;return;}
        Ped ped=Game.Player.Character;
        if((input&5)!=1 || ped==null || !ped.Exists() || !ped.IsAlive || Game.IsPaused ||
           Function.Call<bool>(Hash.IS_CUTSCENE_ACTIVE) || Function.Call<bool>(Hash.IS_PLAYER_SWITCH_IN_PROGRESS) ||
           Function.Call<bool>(Hash.IS_PED_RUNNING_MOBILE_PHONE_TASK,ped)){
            wheelChoice.Reset();return;
        }
        int car=Function.Call<bool>(Hash.IS_PED_IN_ANY_VEHICLE,ped,false) ? Function.Call<int>(Hash.GET_VEHICLE_PED_IS_IN,ped,false) : 0;
        if((car==0 && !Function.Call<bool>(Hash.IS_PED_ON_FOOT,ped)) || (car!=0 && (VehicleRole(ped,car)!=1 ||
                      Function.Call<bool>(Hash.DOES_VEHICLE_HAVE_WEAPONS,car)))){
            wheelChoice.Reset();return;
        }
        uint selected=Function.Call<uint>(Hash.GET_SELECTED_PED_WEAPON,ped);
        int now=Environment.TickCount;
        if(visible && (input&2)!=0){
            uint highlight=Function.Call<uint>(Hash.HUD_GET_WEAPON_WHEEL_CURRENTLY_HIGHLIGHTED);
            int slot=wheelChoice.Slot;
            uint top=slot>=0 ? Function.Call<uint>(Hash.HUD_GET_WEAPON_WHEEL_TOP_SLOT,slot) : 0;
            if(highlight!=0 && (slot<0 || (highlight!=wheelChoice.Highlight && highlight!=top))){
                slot=-1;
                for(int i=0;i<8;i++){
                    if(Function.Call<uint>(Hash.HUD_GET_WEAPON_WHEEL_TOP_SLOT,i)==highlight){slot=i;break;}
                }
                top=slot>=0 ? highlight : 0;
            }
            if(!wheelChoice.Active || wheelChoice.Highlight!=highlight || wheelChoice.Top!=top)
                SelectionReceipt("wheel actor="+ped.Handle+" vehicle="+car+" slot="+slot+" highlight="+highlight.ToString("X8")+
                    " top="+top.ToString("X8")+" selected="+selected.ToString("X8")+" drawn="+((input&8)!=0));
            wheelChoice.Observe(now,ped.Handle,car,selected,slot,highlight,top,(input&8)!=0);
            return;
        }
        if(!wheelChoice.Active)return;
        if((input&2)!=0){wheelChoice.Reset();return;}
        if(held)return;
        uint target=wheelChoice.Release(now,ped.Handle,car,selected);
        if(target==0 || !Game.Player.CanControlCharacter)return;
        if(target==ElStrickler || target==(uint)WeaponHash.Unarmed || !Function.Call<bool>(Hash.IS_WEAPON_VALID,target) ||
           !Function.Call<bool>(Hash.HAS_PED_GOT_WEAPON,ped,target,false))return;
        if(car!=0 && (!IsDriverSidearm(target,(WeaponGroup)Function.Call<uint>(Hash.GET_WEAPONTYPE_GROUP,target)) ||
           Function.Call<bool>(Hash.GET_MISSION_FLAG)))return;
        bool got=Function.Call<bool>(Hash.GET_CURRENT_PED_WEAPON,ped,drawWeapon,true);
        uint current=got ? drawWeapon.GetResult<uint>() : 0;
        SelectionReceipt("actor="+ped.Handle+" vehicle="+car+" wanted="+target.ToString("X8")+
            " selected="+selected.ToString("X8")+" equipped="+current.ToString("X8"));
        checkChoiceWeapon=target;checkChoicePed=ped.Handle;checkChoiceCar=car;checkChoiceAt=unchecked(now+350);
        int entity=Function.Call<int>(Hash.GET_CURRENT_PED_WEAPON_ENTITY_INDEX,ped,0);
        uint expected=Function.Call<uint>(Hash.GET_WEAPONTYPE_MODEL,target);
        bool matching=entity!=0 && CarDrawCheck.ModelMatches(Function.Call<uint>(Hash.GET_ENTITY_MODEL,entity),expected);
        if(selected!=target || current!=target || !matching){
            Function.Call(Hash.SET_CURRENT_PED_WEAPON,ped,target,true);
            if(car!=0)carDraw.Reset();
        }
    }

    void SampleHudTiming(){
        if(!reportHudTiming)return;
        try{
            bool visible=Function.Call<bool>(Hash.IS_HUD_COMPONENT_ACTIVE,19);
            bool held=Function.Call<bool>(Hash.IS_CONTROL_PRESSED,0,37) ||
                      Function.Call<bool>(Hash.IS_DISABLED_CONTROL_PRESSED,0,37);
            GtavxrHudTiming1((visible?1:0) | (held?2:0));
            UpdateWheelChoice(visible,held);
        }catch(EntryPointNotFoundException){reportHudTiming=false;}
         catch(DllNotFoundException){reportHudTiming=false;}
    }

    [DllImport("gtavxr_native_openxr.dll", CallingConvention=CallingConvention.Cdecl)]
    static extern void GtavxrPlanningBoard1(int sites);
    static readonly string[] boardControllers={
        "heist_ctrl_jewel","heist_ctrl_agency","heist_ctrl_docks","heist_ctrl_rural","heist_ctrl_finale"
    };
    readonly uint[] boardKeys=new uint[boardControllers.Length];
    bool boardExport=true;
    int boardPoll;
    void CheckPlanningBoards(int now){
        if(!boardExport || unchecked((uint)(now-boardPoll))<200)return;
        boardPoll=now;
        int mask=0;
        for(int i=0;i<boardKeys.Length;++i){
            if(boardKeys[i]==0)boardKeys[i]=Function.Call<uint>(Hash.GET_HASH_KEY,boardControllers[i]);
            if(Function.Call<int>(Hash.GET_NUMBER_OF_THREADS_RUNNING_THE_SCRIPT_WITH_THIS_HASH,boardKeys[i])>0)
                mask|=1<<Math.Max(0,i-1); // Jewel and Agency share the factory board.
        }
        try{GtavxrPlanningBoard1(mask);}
        catch(EntryPointNotFoundException){boardExport=false;}
        catch(DllNotFoundException){boardExport=false;}
    }

    void OnTick(object sender, EventArgs e)
    {
        GuardLegacyWeaponSelection();
        if (!bridge || !fireInputExport)ReleaseScopeAim();
        if (!bridge){story.Stop();return;}
        SampleHudTiming();
        CheckPlanningBoards(Environment.TickCount);
        story.Tick(Environment.TickCount,sessionDirectory);
        story.OriginTick(Environment.TickCount,sessionDirectory);
        ApplyFireGuard();
        ConsumeTrainerThrows();
        DrawTrainerArc();
        ApplyShotgunLight();
        ApplyCharacterWheel();
        PhysicalMeleeAudio.Tick();
        int now = Environment.TickCount;

        if ((riding || reportedCar!=0) && unchecked((uint)(now - lastSampleTime)) < BikeSampleMs)
        {
            if(riding){bodyPose.Apply();AllowBikePhoneAnimation();rideCallbacks++;}
            else ApplyCarControls(Game.Player.Character,reportedCar);
            return;
        }
        lastSampleTime = now;
        long started = Stopwatch.GetTimestamp();
        int state = 0;
        passengerVehicle=0;
        int driverBike = 0,driverCar=0,vehicle=0;
        Ped p = Game.Player.Character;
        if (p != null && p.Exists())
        {

            if (Function.Call<bool>(Hash.IS_PED_IN_ANY_VEHICLE, p, false))
            {
                vehicle = Function.Call<int>(Hash.GET_VEHICLE_PED_IS_IN,p,false);
                bool changed=vehicle!=classifiedVehicle;
                bool nativeBike=Function.Call<bool>(Hash.IS_PED_ON_ANY_BIKE,p);
                if(changed){
                    classifiedVehicle=vehicle;
                    Vehicle current=p.CurrentVehicle;
                    driveVehicleType=current!=null ? current.Type : VehicleType.None;
                    uint model=vehicle!=0 ? Function.Call<uint>(Hash.GET_ENTITY_MODEL,vehicle) : 0;
                    bool nativeQuad=model!=0 && Function.Call<bool>((Hash)IS_THIS_MODEL_A_QUADBIKE,model);
                    quadVehicle=UsesQuadBars(model,nativeQuad);
                    carVehicle=model!=0 && !quadVehicle && Function.Call<bool>(Hash.IS_THIS_MODEL_A_CAR,model);
                    cycleVehicle=vehicle!=0 && Function.Call<int>(Hash.GET_VEHICLE_CLASS,vehicle)==13;
                    int layout=vehicle!=0 ? Function.Call<int>(Hash.GET_VEHICLE_LAYOUT_HASH,vehicle) : 0;
                    string route=UsesHandlebars(cycleVehicle,quadVehicle,nativeBike) ? "bars" : carVehicle ? "wheel" : "native";
                    VehicleRouteLog(String.Format(CultureInfo.InvariantCulture,
                        "vehicle={0} model={1:X8} layout={2:X8} type={3} native_bike={4} native_quad={5} route={6}",
                        vehicle,model,layout,driveVehicleType,nativeBike,nativeQuad,route));
                }
                if (UsesHandlebars(cycleVehicle,quadVehicle,nativeBike))
                {
                    state = 4;
                    if (vehicle != 0 && Function.Call<int>(Hash.GET_PED_IN_VEHICLE_SEAT, vehicle, -1, false) == p.Handle)
                    {
                        state |= 8;
                        driverBike = vehicle;
                    }
                }else if(carVehicle && vehicle!=0){
                    int role=VehicleRole(p,vehicle);
                    if(role==1)driverCar=vehicle;
                    else if(role==2){
                        passengerVehicle=vehicle;
                        // Companion bit 8 distinguishes a passenger transfer from leaving the car.
                        if(p.IsAlive && !Game.IsPaused && !Function.Call<bool>(Hash.IS_PED_RUNNING_MOBILE_PHONE_TASK,p))
                            state |= 256;
                    }
                }
            }
            else if (p.IsAlive && !Function.Call<bool>(Hash.IS_PED_IN_ANY_VEHICLE, p, true))
            {
                driverSeat.Reset();classifiedVehicle=0;cycleVehicle=quadVehicle=carVehicle=false;
                if(!StoryInteractions.NativeFeet && FootSampleDue(now) && bodyPose.NeedsFoot(p) && Function.Call<bool>(Hash.IS_PED_ON_FOOT,p) &&
                   Function.Call<bool>(Hash.IS_PED_STILL,p) && Function.Call<uint>(Hash.GET_SELECTED_PED_WEAPON,p)==0xA2719263u &&
                   !Function.Call<bool>(Hash.IS_CONTROL_PRESSED,0,24) && !Function.Call<bool>(Hash.IS_CONTROL_PRESSED,0,25))
                    bodyPose.SampleFoot(p);
                if (Function.Call<bool>(Hash.GET_PED_STEALTH_MOVEMENT, p))
                    state = 1;
                else if (Function.Call<bool>(Hash.IS_PED_IN_COVER, p, false) &&
                         !Function.Call<bool>((Hash)IS_PED_STANDING_IN_COVER, p) &&
                         !Function.Call<bool>(Hash.IS_PED_AIMING_FROM_COVER, p))
                    state = 2;
                state |= 16; // Accept the on-foot stick gesture.
            }
        }
        const int reportDuckControl=32, reportFootSprint=64, reportFootJump=128, reportResults=512, toggleStealth=1, disableDuck=2;
        bool missionFeet=StoryInteractions.NativeFeet || story.Filming;
        if(missionFeet)state &= ~3; // No extra crouch-camera offset on top of scripted poses.
        bool ladder=!missionFeet && LadderState(p,state,now);
        int travel=ClimbApproach.Report | (missionFeet || ladder || nativeApproach ? ClimbApproach.NativeHeading : 0);
        int stealthControls=0;
        try { stealthControls=GtavxrPsvr2SetCrouch1(state | travel | reportDuckControl | reportFootSprint | reportFootJump | reportResults); }
        catch (Exception) { bridge = false; }
        // The stock single-L3 gesture emits INPUT_DUCK. Disable that GTA action for
        // this frame, leaving the stick click available for cover, ability and chords.
        if((stealthControls & disableDuck)!=0) Function.Call(Hash.DISABLE_CONTROL_ACTION,0,36,true);
        if(!missionFeet && !ladder && (stealthControls & toggleStealth)!=0){
            bool allowed=(state&16)!=0 && (state&3)!=2 &&
                Function.Call<bool>(Hash.IS_PED_ON_FOOT,p) && Function.Call<bool>(Hash.IS_PLAYER_CONTROL_ON,Game.Player.Handle) &&
                !Game.IsPaused && !Function.Call<bool>(Hash.IS_PAUSE_MENU_ACTIVE) &&
                !Function.Call<bool>(Hash.IS_WARNING_MESSAGE_ACTIVE) && !Function.Call<bool>(Hash.IS_CUTSCENE_ACTIVE) &&
                !Function.Call<bool>(Hash.IS_PED_RUNNING_MOBILE_PHONE_TASK,p) && !Function.Call<bool>(Hash.IS_HUD_COMPONENT_ACTIVE,19);
            if(allowed)Function.Call(Hash.SET_PED_STEALTH_MOVEMENT,p,(state&3)!=1,"DEFAULT_ACTION");
            if(stealthReceipts<8){stealthReceipts++;FootReceipt("Right stick crouch",allowed,state);}
        }
        // Consume the matching jump/sprint sample on the result press only.
        // Keep vehicle reports and all other per-frame work running.
        if(!ApplyResultPress(stealthControls) && !missionFeet)ApplyFootMovement(p,state,stealthControls,now,ladder);
        else {nativeApproach=false;climb.Update(0,now,false,new Vector3(),false);sprint.Down(false,now);}
        if (bridge)ReportRain(p,vehicle,driverBike,now);
        if (bridge)DrivingSample(now,vehicle,driverCar,driverBike);
        if (bridge){ReportMotor(driverCar!=0 ? driverCar : driverBike);ReportWheel(driverCar,p);SamplePicture(vehicle,driverCar,p);}
        if (bridge) ReportBikePhone(driverBike,p);
        if (bridge) ReportGrips(driverBike, driverBike != 0 ? p.Handle : 0, now);
        if (bridge && gripExport && riderExport && driverBike!=0){
            bool markers=gripBones[0]>=0 && gripBones[1]>=0 && gripBones[0]!=gripBones[1];
            bodyPose.Sample(p,driverBike,bikeModel,riderModel,cycleVehicle,markers ? points : null,arms,armBones,now);
            bodyPose.Apply();
        }else bodyPose.Leave();
        UpdateHandset(p,driverBike);
        AllowBikePhoneAnimation();
        ApplyCarControls(p,bridge ? driverCar : 0);
        riding = driverBike != 0 && bridge;
        if (riding)
        {
            long elapsed = Stopwatch.GetTimestamp() - started;
            rideCallbacks++;
            rideSamples++;
            rideTicks += elapsed;
            maxSampleTicks = Math.Max(maxSampleTicks, elapsed);
        }
        else if (rideSamples != 0) FinishRide();
    }
    internal static bool UsesHandlebars(bool bicycle,bool quad,bool nativeBike){return bicycle || quad || nativeBike;}
    // Stryder uses the sport motorcycle layout on a quadbike vehicle object.
    internal static bool UsesQuadBars(uint model,bool nativeQuad){return nativeQuad || model==0x11F58A5Au;}
    void VehicleRouteLog(string line){
        if(String.IsNullOrEmpty(sessionDirectory))return;
        try{File.AppendAllText(Path.Combine(sessionDirectory,"vehicle-route.log"),
            Environment.TickCount+" "+line+Environment.NewLine);}
        catch(IOException){}catch(UnauthorizedAccessException){}
    }
}

// Keep native input ownership separate from the task we insert. GTA may already
// have its own task, or take several ticks to start or finish a requested one.
internal static class PhysicalMeleeAudio
{
    [DllImport("gtavxr_native_openxr.dll", CallingConvention=CallingConvention.Cdecl)]
    static extern uint GtavxrReadMeleeAudio1();
    [DllImport("gtavxr_native_openxr.dll", CallingConvention=CallingConvention.Cdecl)]
    static extern void GtavxrMeleeSwingHaptic1(uint hand,uint fistOnly);
    [DllImport("gtavxr_native_openxr.dll", CallingConvention=CallingConvention.Cdecl)]
    static extern void GtavxrHeldMelee1(uint hand,uint family);
    [DllImport("gtavxr_native_openxr.dll", CallingConvention=CallingConvention.Cdecl)]
    static extern void GtavxrPedDamageImpact1(uint hand);

    internal struct MeleeVoice {
        public readonly uint Family, Swing, Surface, Ped;
        public MeleeVoice(uint family,uint swing,uint surface,uint ped){
            Family=family;Swing=swing;Surface=surface;Ped=ped;
        }
    }
    static readonly MeleeVoice Stick=new MeleeVoice(1,0x3BB07DADu,0x4BBF96C7u,0x89A423B1u);
    const uint Bat=0x958A4A8Fu, BluntWhoosh=0x9A55A479u;
    internal const uint StunRod=0xDAC00025u;

    // DAT151 weapon/player and combat records, verified with the Legacy mixer.
    // Knife variants share the game's blade impact. DLC weapons with a combat
    // record use that weapon's own strike sounds.
    internal static MeleeVoice Voice(uint weapon,bool meleeGroup){
        switch(weapon){
            case Bat: return new MeleeVoice(2,0x3E0B594Fu,0xCF4E2561u,0x73DE0E18u); // WEAPON_BAT
            case 0x6589186Au: return new MeleeVoice(2,0x086522F1u,0x7A67601Fu,0x5399D682u); // WEAPON_CANDYCANE
            case 0x99B507EAu: return new MeleeVoice(3,0x843A9239u,0x8A6E4FACu,0x65767729u); // WEAPON_KNIFE
            case 0x92A27487u: return new MeleeVoice(3,0x8FC9A957u,0x8A6E4FACu,0x65767729u); // WEAPON_DAGGER
            case 0xF9E6AA4Bu: return new MeleeVoice(3,0x8FC9A957u,0x8A6E4FACu,0x65767729u); // WEAPON_BOTTLE
            case 0xDD5DF8D9u: return new MeleeVoice(3,0xB66E4D2Fu,0x215C6561u,0x4E196BABu); // WEAPON_MACHETE
            case 0xDFE37640u: return new MeleeVoice(3,0x8FC9A957u,0x8A6E4FACu,0x65767729u); // WEAPON_SWITCHBLADE
            case 0x678B81B1u: return new MeleeVoice(1,BluntWhoosh,0x4BBF96C7u,0x89A423B1u); // WEAPON_NIGHTSTICK
            case 0x8BB05FD7u: return new MeleeVoice(1,0x9A55A479u,0xC5171374u,0xDFB2AFFFu); // WEAPON_FLASHLIGHT
            case StunRod: return new MeleeVoice(1,0x9A55A479u,0xB87454A0u,0xE2633CBBu);
            case 0x84BD7BFDu: return new MeleeVoice(2,0xF08F62E2u,0x9BFDCFC8u,0x8819CFABu); // WEAPON_CROWBAR
            case 0x4E875F73u: return new MeleeVoice(2,0x9A55A479u,0x48A5BBD8u,0x566DC8D8u); // WEAPON_HAMMER
            case 0x19044EE0u: return new MeleeVoice(2,0x9A55A479u,0x9A6F854Du,0x6ED9811Fu); // WEAPON_WRENCH
            case 0xF9DCBF2Du: return new MeleeVoice(2,0xF08F62E2u,0x822C10DEu,0x2A241F0Au); // WEAPON_HATCHET
            case 0xCD274149u: return new MeleeVoice(2,0xF08F62E2u,0x8C8CE704u,0x2A241F0Au); // WEAPON_BATTLEAXE
            case 0x3813FC08u: return new MeleeVoice(2,0xF08F62E2u,0x822C10DEu,0x2A241F0Au); // WEAPON_STONE_HATCHET
            case 0x440E4788u: return new MeleeVoice(2,0xF08F62E2u,0x525F5407u,0x525F5407u); // WEAPON_GOLFCLUB
            case 0x94117305u: return new MeleeVoice(1,0xF08F62E2u,0x5CAAB739u,0x1D79BC94u); // WEAPON_POOLCUE
            case 0xD8DF3C3Cu: return new MeleeVoice(1,0x26ED1980u,0x65D7B9C1u,0x7340A748u); // WEAPON_KNUCKLE
            default:
                return meleeGroup && weapon!=0xA2719263u ? Stick : default(MeleeVoice);
        }
    }
    static bool heldRoute=true, heldPublished;
    static int toolPlayer,toolHand=-1,toolHandDue,toolStroke,toolStrokeGameTime,toolHit,toolDamagePoll,toolSurfaceAt,toolWithdrawAt;
    static uint toolWeapon;
    static MeleeVoice toolVoice;
    static readonly int[] toolVictims=new int[16],toolGameTimes=new int[16];
    static int toolDamageCursor;
    static readonly StunRodContact rodContact=new StunRodContact();

    static void PublishTool(int hand,uint family){
        if(!heldRoute || (family==0 && !heldPublished))return;
        try{GtavxrHeldMelee1(unchecked((uint)hand),family);heldPublished=family!=0;}
        catch(EntryPointNotFoundException){heldRoute=false;}
    }
    static void ClearTool(){
        PublishTool(-1,0);
        if(toolWeapon==StunRod)rodContact.Reset();
        toolHand=-1;toolHandDue=toolStroke=toolStrokeGameTime=toolHit=toolSurfaceAt=toolWithdrawAt=0;toolPlayer=0;toolWeapon=0;
    }
    static bool ToolRecently(int stamp,int now,int age){
        return stamp!=0 && unchecked((uint)(now-stamp))<(uint)age;
    }
    static bool BluntToolAudio(uint weapon){return weapon==Bat || weapon==0x678B81B1u || weapon==StunRod;}
    internal static uint SwingLayer(uint weapon){return weapon==Bat ? BluntWhoosh : 0u;}
    static void ToolSound(Ped player,int hand,int victim,bool pedestrian,int now){
        if(ToolRecently(toolHit,now,185))return;
        toolHit=now;
        uint cue=pedestrian ? toolVoice.Ped : toolVoice.Surface;
        Play(-1,cue,player.Handle);
        if(pedestrian && victim!=0){
            if(toolVoice.Ped==0x65767729u)toolWithdrawAt=now;
            else if(toolVoice.Family!=3)Play(-1,PedResponse,victim);
        }
        ImpactLog(hand,victim,pedestrian,String.Format(CultureInfo.InvariantCulture,"weapon_{0:X8} cue={1:X8}",toolWeapon,cue));
    }
    static void ToolDamage(Ped player,int hand,int now,bool nativeAction){
        if(!ToolRecently(toolStroke,now,450) || ToolRecently(toolDamagePoll,now,70))return;
        toolDamagePoll=now;
        int time=Game.GameTime;
        foreach(Ped victim in World.GetNearbyPeds(player,3.1f)){
            if(victim==null || victim.Handle==player.Handle || !victim.Exists())continue;
            foreach(var hit in victim.DamageRecords){
                if((uint)hit.WeaponHash!=toolWeapon || unchecked((uint)(time-hit.GameTime))>400 ||
                   unchecked(toolStrokeGameTime-hit.GameTime)>120)continue;
                var attacker=hit.Attacker;
                if(attacker==null || attacker.Handle!=player.Handle)continue;
                bool seen=false;
                for(int i=0;i<toolVictims.Length;i++)
                    seen|=toolVictims[i]==victim.Handle && toolGameTimes[i]==hit.GameTime;
                if(seen)continue;
                toolVictims[toolDamageCursor]=victim.Handle;toolGameTimes[toolDamageCursor]=hit.GameTime;
                toolDamageCursor=(toolDamageCursor+1)%toolVictims.Length;
                // Animated melee already plays its own impact. Confirm the
                // controller pulse from the game damage record in either case.
                toolSurfaceAt=0;
                if(!nativeAction)ToolSound(player,hand,victim.Handle,true,now);
                GtavxrPedDamageImpact1((uint)hand);
                return;
            }
        }
    }
    static void ArmedTick(Ped player,uint weapon,uint events,int now){
        if(toolPlayer!=player.Handle || toolWeapon!=weapon){
            ClearTool();toolPlayer=player.Handle;toolWeapon=weapon;
            toolVoice=Voice(weapon,Function.Call<uint>(Hash.GET_WEAPONTYPE_GROUP,weapon)==0xD49321D4u);
            events=0;
        }
        if(!heldRoute || toolVoice.Family==0)return;
        if(toolHandDue==0 || unchecked(now-toolHandDue)>=0){
            int previous=toolHand;
            toolHand=GtavxrPsvr2Crouch.HeldWeaponHand(player,0)-1;
            toolHandDue=now+105;
            if(previous!=toolHand){
                events=0;toolStroke=toolSurfaceAt=toolWithdrawAt=0;
                if(weapon==StunRod)rodContact.Reset();
            }
        }
        if(toolHand<0 || ButtonMelee(player)){
            if(weapon==StunRod)rodContact.Reset();
            PublishTool(-1,0);toolStroke=toolSurfaceAt=toolWithdrawAt=0;return;
        }
        PublishTool(toolHand,toolVoice.Family);
        uint active=(events>>(4*toolHand))&3;
        // Some blunt-weapon reactions set the native melee animation flag
        // during a tracked stroke. ButtonMelee above owns the stock audio path.
        bool nativeAction=!BluntToolAudio(weapon) && Function.Call<bool>(Hash.IS_PED_PERFORMING_MELEE_ACTION,player);
        if((active&1)!=0){
            toolStroke=now;toolStrokeGameTime=Game.GameTime;
            if(!nativeAction){
                Play(-1,toolVoice.Swing,player.Handle);
                // The bat's own whoosh is quiet in the live mix. Layer the native
                // blunt-weapon air cue which is already audible on the nightstick.
                uint swingLayer=SwingLayer(weapon);
                if(swingLayer!=0)Play(-1,swingLayer,player.Handle);
                Exhale(player);
                if(BluntToolAudio(weapon))ImpactLog(toolHand,0,false,String.Format(CultureInfo.InvariantCulture,
                    "swing_{0:X8} cue={1:X8} layer={2:X8}",weapon,toolVoice.Swing,swingLayer));
            }
        }
        if(weapon==StunRod){
            RodDamage(player,now);
            return;
        }
        // A damage record identifies a struck ped even after the weapon stops.
        // Process it before a lower-specificity collision, then use the
        // native spatial contact for surfaces and props.
        if(nativeAction)toolSurfaceAt=toolWithdrawAt=0;
        if(toolWithdrawAt!=0 && !ToolRecently(toolWithdrawAt,now,135)){
            toolWithdrawAt=0;
            Play(-1,0x658BF913u,player.Handle); // GTA's knife_withdraw response.
        }
        else if((active&2)!=0 && toolSurfaceAt==0 && ToolRecently(toolStroke,now,450) &&
                !ToolRecently(toolHit,now,185))toolSurfaceAt=now;
        ToolDamage(player,toolHand,now,nativeAction);
        // Let a delayed GTA damage receipt identify the struck ped before
        // classifying a contact as a wall or prop.
        if(toolSurfaceAt!=0 && !ToolRecently(toolSurfaceAt,now,105)){
            toolSurfaceAt=0;
            ToolSound(player,toolHand,0,false,now);
        }
    }
    static void RodDamage(Ped player,int now){
        if(player.IsRagdoll){rodContact.Reset();return;}
        ShapeTestResult hit;
        if(!rodContact.Update(player,toolHand,now,toolStroke,out hit))return;
        Entity entity;
        Ped victim=hit.TryGetHitEntity(out entity) ? entity as Ped : null;
        int target=victim==null?0:victim.Handle;
        if(victim!=null && victim.Exists() && victim.IsAlive){
            // Preserve a hit already delivered by the game's physical melee.
            bool nativeHit=false;
            foreach(var receipt in victim.DamageRecords){
                if((uint)receipt.WeaponHash!=StunRod || unchecked((uint)(Game.GameTime-receipt.GameTime))>450 ||
                   unchecked(toolStrokeGameTime-receipt.GameTime)>80)continue;
                var attacker=receipt.Attacker;
                if(attacker!=null && attacker.Handle==player.Handle){nativeHit=true;break;}
            }
            int health=victim.Health;
            if(!nativeHit){
                Function.Call(Hash.APPLY_DAMAGE_TO_PED,victim,rodContact.Damage,false,0);
                if(victim.IsAlive && victim.Health<health)
                    Function.Call(Hash.SET_PED_TO_RAGDOLL,victim,500,850,2,false,false,false);
            }
            ImpactLog(toolHand,target,true,String.Format(CultureInfo.InvariantCulture,
                "stun_rod_contact native={0} health={1}->{2}",nativeHit,health,victim.Health));
        }
        toolSurfaceAt=0;
        ToolSound(player,toolHand,target,victim!=null,now);
        GtavxrPedDamageImpact1((uint)toolHand);
    }
    static int breathPlayer,lastBreath;
    static void Exhale(Ped player){
        int now=Environment.TickCount;
        if((player.Handle==breathPlayer && unchecked((uint)(now-lastBreath))<550) ||
           Function.Call<bool>(Hash.IS_ANY_SPEECH_PLAYING,player))return;
        breathPlayer=player.Handle;lastBreath=now;
        uint model=Function.Call<uint>(Hash.GET_ENTITY_MODEL,player);
        string voice=model==0x0d7114c9u ? "WAVELOAD_PAIN_MICHAEL" :
                     model==0x9b22dbafu ? "WAVELOAD_PAIN_FRANKLIN" :
                     model==0x9b810fa2u ? "WAVELOAD_PAIN_TREVOR" : null;
        if(voice!=null)
            Function.Call((Hash)0x3523634255FC3318UL,player,"JOGGING_BREATH",voice,"SPEECH_PARAMS_STANDARD",false);
        else
            Function.Call((Hash)0x8E04FEDD28D42462UL,player,"EXHALE","SPEECH_PARAMS_STANDARD",false);
    }
    static bool available=true;
    static int lastButtonActor,lastButton,impactLines;
    static readonly string diagnosticDir=Environment.GetEnvironmentVariable("GTAVXR_SESSION_DIR");
    static readonly int[] soundedActor=new int[2],soundedTarget=new int[2],soundedAt=new int[2];
    static readonly bool[] soundedDamage=new bool[2];
    internal static bool ButtonMelee(Ped p){
        return Function.Call<bool>(Hash.IS_CONTROL_PRESSED,0,140) || Function.Call<bool>(Hash.IS_DISABLED_CONTROL_PRESSED,0,140) ||
            (p.Handle==lastButtonActor && unchecked((uint)(Environment.TickCount-lastButton))<750);
    }
    internal static void PedSound(Ped p,int hand,int target,bool fromDamage){
        int now=Environment.TickCount;
        for(int side=0;side<2;side++){
            if((hand>=0 && hand!=side) || soundedActor[side]!=p.Handle || soundedTarget[side]!=target ||
               unchecked((uint)(now-soundedAt[side]))>=185)continue;
            if(fromDamage && soundedDamage[side])continue;
            if(fromDamage){soundedDamage[side]=true;ImpactLog(hand,target,true,"damage_after_contact");}
            return;
        }
        if(hand>=0){
            soundedActor[hand]=p.Handle;soundedTarget[hand]=target;soundedAt[hand]=now;soundedDamage[hand]=fromDamage;
        }
        Play(-1,PedHit,p.Handle);Play(-1,PedResponse,target);
        ImpactLog(hand,target,true,fromDamage?"damage":"contact");
    }
    static void ImpactLog(int hand,int source,bool ped,string evidence){
        if(impactLines>=240 || String.IsNullOrEmpty(diagnosticDir))return;
        impactLines++;
        try{File.AppendAllText(Path.Combine(diagnosticDir,"melee-sound.log"),
            Environment.TickCount+" hand="+hand+" entity="+source+" ped="+ped+" evidence="+evidence+Environment.NewLine);}
        catch(IOException){}catch(UnauthorizedAccessException){}
    }
    static readonly int[] contactEntity=new int[2], contactTime=new int[2], contactPlayer=new int[2];
    internal static void Contact(int hand,int player,int entity,int now){
        contactEntity[hand]=entity;
        contactPlayer[hand]=player;
        contactTime[hand]=now;
    }
    internal static int ContactHand(int player,int victim,int now){
        uint left=contactPlayer[0]==player && contactEntity[0]==victim?unchecked((uint)(now-contactTime[0])):uint.MaxValue;
        uint right=contactPlayer[1]==player && contactEntity[1]==victim?unchecked((uint)(now-contactTime[1])):uint.MaxValue;
        if(Math.Min(left,right)>=200 || Math.Max(left,right)-Math.Min(left,right)<25)return -1;
        return left<right?0:1;
    }
    static int ImpactEntity(Ped player,int hand){
        if(contactEntity[hand]!=0 && contactPlayer[hand]==player.Handle && unchecked((uint)(Environment.TickCount-contactTime[hand]))<=200)
            return contactEntity[hand];
        // A native hit can precede the palm solver or put the pedestrian into ragdoll.
        // Query once on that impact. A wall or prop in front of a pedestrian owns the hit.
        Vector3 wrist=Function.Call<Vector3>(Hash.GET_PED_BONE_COORDS,player,hand==0?0x49d9:0xdead,0f,0f,0f);
        Vector3 knuckle=Function.Call<Vector3>(Hash.GET_PED_BONE_COORDS,player,hand==0?(int)GTA.Bone.SkelLeftFinger20:(int)GTA.Bone.SkelRightFinger20,0f,0f,0f);
        Vector3 dir=knuckle-wrist;
        if(dir.LengthSquared()<.000025f)return 0;
        dir.Normalize();
        var probe=ShapeTest.StartExpensiveSyncTestLOSProbe(wrist-dir*.04f,knuckle+dir*.12f,
            (IntersectFlags)(1|2|4|8|16),player,(ShapeTestOptions)7);
        ShapeTestResult result;Entity hit;
        return (int)probe.GetResult(out result)==2 && result.DidHit && result.TryGetHitEntity(out hit) && hit!=null
            ? hit.Handle : 0;
    }
    // Legacy sound records. The clothing swing is a member of the MeleeSwingSound set.
    const uint ClothSwing=0x6FB36871u, ClothSwingSet=0x2544C04Cu;
    const uint PedHit=0x6348B8FCu, PedResponse=0x937E031Cu, GeneralHit=0x757BCF4Bu;
    internal static void Play(int id,uint cue,int source){
        Function.Call((Hash)0x5B9853296731E88DUL,id,cue,source,cue==ClothSwing?ClothSwingSet:0u,false,0);
    }
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern uint GtavxrManualChamberState1(out ulong token);
    static ulong chamberToken;
    static uint chamberWeapon,chamberState;
    static bool chamberAvailable=true;
    // DAT151 audio item -> player weapon -> ReloadSounds -> DAT54 chamber entry.
    static uint ChamberSet(uint weapon){
        switch(weapon){
            case 0x1B06D571u: return 0xA2BE26FBu; // pistol
            case 0x5EF9FEC4u: return 0xA2BE26FBu; // combatpistol
            case 0x22D8FE39u: return 0xA2BE26FBu; // appistol
            case 0x99AEEB3Bu: return 0x8F1A65B1u; // pistol50
            case 0xC1B3C3D1u: return 0x497D2B9Eu; // revolver
            case 0x13532244u: case 0x14E5AFD5u: return 0xE99DEC64u; // Micro SMG and audio_item_tec_pistol
            case 0x2BE6766Bu: return 0x09134F95u; // smg
            case 0xEFE7E2DFu: return 0x5B519B63u; // assaultsmg
            case 0xBD248B55u: return 0x17B169E5u; // minismg
            case 0xBFEFFF6Du: return 0x5B519B63u; // assaultrifle
            case 0x83BF0278u: return 0x5B519B63u; // carbinerifle
            case 0xAF113F99u: return 0x5B519B63u; // advancedrifle
            case 0xC78D71B4u: return 0x55BFD9EDu; // heavyrifle
            case 0x9D07F764u: return 0xF1250A48u; // mg
            case 0x7FD62962u: return 0xF1250A48u; // combatmg
            case 0x1D073A89u: return 0x43BF158Bu; // pumpshotgun
            case 0x7846A318u: return 0x2FDAF3AAu; // sawnoffshotgun
            case 0xE284C527u: return 0x846B3E6Fu; // assaultshotgun
            case 0x9D61E50Fu: return 0x846B3E6Fu; // bullpupshotgun
            case 0x12E82D3Du: return 0xBFFFDCA5u; // autoshotgun
            case 0x05FC3C11u: return 0xA800F7C9u; // sniperrifle
            case 0x0C472FE2u: return 0x477C5BD5u; // heavysniper
            case 0xA284510Bu: return 0x050F293Du; // grenadelauncher
            case 0x0781FE4Au: return 0xE333EA6Cu; // compactlauncher
            case 0x6D544C99u: return 0x050F293Du; // railgun
            default:return 0;
        }
    }
    internal static bool ChamberClosed(uint before,uint after){
        return (before&1)!=0 && (before&6)!=0 && (before&8)==0 &&
               (after&31)==25;
    }
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern void GtavxrReloadClick1();
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode)]
    static extern uint GetPrivateProfileInt(string section,string key,int fallback,string file);
    static readonly string reloadSettings=Environment.GetEnvironmentVariable("GTAVXR_VR_SETTINGS");
    static int nextHelpCheck,guideGun,guideMag=-1,guideChamber=-1;
    static bool helpGlow;
    static int reloadLogLines;
    static uint feedbackWeapon;
    static bool rifleFeedback,machineGunFeedback,sniperFeedback;
    static bool scopeWasOpen;
    static int lastSightTime,sightGun,sightRows;
    static Vector3 lastSight;
    static bool sightExport=true;
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern void GtavxrScopeBarrel2(uint weapon,float x,float y,float z);
    static int shotPlayer,shotGun,scopeClip=-1,scopeShotRows,pendingSince,priorCamTime;
    static bool shotPending,lastWasFiring,haveOldHit;
    static Vector3 priorCam,priorAxis,atShotCam,atShotAxis,priorOrigin,atShotOrigin,priorMuzzle,atShotMuzzle,oldHit;
    static Vector3 ViewAxis(Vector3 rot){
        double pitch=rot.X*Math.PI/180.0,yaw=rot.Z*Math.PI/180.0;
        return new Vector3((float)(-Math.Sin(yaw)*Math.Cos(pitch)),(float)(Math.Cos(yaw)*Math.Cos(pitch)),(float)Math.Sin(pitch));
    }
    static double MissDegrees(Vector3 origin,Vector3 axis,Vector3 hit){
        return Math.Acos(Math.Max(-1.0,Math.Min(1.0,(double)Vector3.Dot((hit-origin).Normalized,axis))))*180.0/Math.PI;
    }
    static void ObserveScopeShot(Ped player,uint weapon,bool open,int now){
        if(!open && !shotPending){scopeClip=-1;lastWasFiring=false;priorCamTime=0;return;}
        if(scopeShotRows>=100 || String.IsNullOrEmpty(diagnosticDir))return;
        int gun=Function.Call<int>(Hash.GET_CURRENT_PED_WEAPON_ENTITY_INDEX,player,false);
        bool changed=shotGun!=gun || shotPlayer!=player.Handle;
        if(changed){
            shotGun=gun;shotPlayer=player.Handle;shotPending=haveOldHit=lastWasFiring=false;scopeClip=-1;priorCamTime=0;
        }
        if(gun==0)return;
        if(open){
            int clip=player.Weapons.Current.AmmoInClip;
            bool firing=Function.Call<bool>(Hash.IS_PED_SHOOTING,player);
            if(!shotPending && priorCamTime!=0 && unchecked((uint)(now-priorCamTime))<=100 &&
               ((scopeClip>=0 && clip<scopeClip) || (firing && !lastWasFiring))){
                atShotCam=priorCam;atShotAxis=priorAxis;atShotOrigin=priorOrigin;atShotMuzzle=priorMuzzle;
                pendingSince=now;shotPending=true;
            }
            lastWasFiring=firing;scopeClip=clip;
            priorCam=ViewAxis(Function.Call<Vector3>(Hash.GET_FINAL_RENDERED_CAM_ROT,2));
            priorOrigin=Function.Call<Vector3>(Hash.GET_FINAL_RENDERED_CAM_COORD);
            Vector3 root=Function.Call<Vector3>(Hash.GET_ENTITY_COORDS,gun,false);
            priorAxis=(Function.Call<Vector3>(Hash.GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS,gun,1f,0f,0f)-root).Normalized;
            if(changed || priorCamTime==0){
                scopeMuzzleBone=Function.Call<int>(Hash.GET_ENTITY_BONE_INDEX_BY_NAME,gun,"Gun_Muzzle");
                if(!shotPending)haveOldHit=GtavxrPsvr2Crouch.ReadImpact(player,out oldHit);
            }
            priorMuzzle=scopeMuzzleBone>=0 ? Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE,gun,scopeMuzzleBone) : root;
            priorCamTime=now;
        }
        if(!shotPending)return;
        Vector3 hit;
        bool confirmed=GtavxrPsvr2Crouch.ReadImpact(player,out hit) && (!haveOldHit || (hit-oldHit).LengthSquared()>.0001f);
        if(!confirmed && unchecked((uint)(now-pendingSince))<=350)return;
        shotPending=false;++scopeShotRows;
        string line=confirmed ? String.Format(CultureInfo.InvariantCulture,
            "hit={0} range_m={1:F2} camera_error_deg={2:F3} barrel_error_deg={3:F3}",
            hit,(hit-atShotMuzzle).Length(),MissDegrees(atShotOrigin,atShotCam,hit),MissDegrees(atShotMuzzle,atShotAxis,hit)) : "no fresh impact";
        if(confirmed){oldHit=hit;haveOldHit=true;}
        try{File.AppendAllText(Path.Combine(diagnosticDir,"scope-shots.log"),pendingSince+" weapon="+weapon.ToString("X8")+" "+line+Environment.NewLine);}
        catch(IOException){}catch(UnauthorizedAccessException){}
    }
    static int scopeMuzzleBone=-1;
    static void ObserveScopeEntry(Ped player,uint weapon){
        bool open=GtavxrPsvr2Crouch.NativeScopeView;
        int now=Game.GameTime;
        ObserveScopeShot(player,weapon,open,now);
        if((open && scopeWasOpen) || (!open && unchecked((uint)(now-lastSightTime))<24))return;
        scopeWasOpen=open;
        int gun=Function.Call<int>(Hash.GET_CURRENT_PED_WEAPON_ENTITY_INDEX,player,false);
        if(open){
            if(gun==sightGun && gun!=0 && unchecked((uint)(now-lastSightTime))<150 && sightRows<80 && !String.IsNullOrEmpty(diagnosticDir)){
                Vector3 r=Function.Call<Vector3>(Hash.GET_FINAL_RENDERED_CAM_ROT,2);
                var camera=ViewAxis(r);
                double diff=Math.Acos(Math.Max(-1.0,Math.Min(1.0,(double)Vector3.Dot(camera,lastSight))))*180.0/Math.PI;
                ++sightRows;
                try{File.AppendAllText(Path.Combine(diagnosticDir,"scope-entry.log"),String.Format(CultureInfo.InvariantCulture,
                    "{0} weapon={1:X8} gun={2} sample_age_ms={3} prior_barrel={4} reported_camera={5} separation_deg={6:F2} roll_deg={7:F2}\n",
                    now,weapon,gun,now-lastSightTime,lastSight,camera,diff,r.Y));}
                catch(IOException){}catch(UnauthorizedAccessException){}
            }
            return;
        }
        lastSightTime=now;sightGun=gun;
        if(gun!=0){
            Vector3 origin=Function.Call<Vector3>(Hash.GET_ENTITY_COORDS,gun,false);
            Vector3 tip=Function.Call<Vector3>(Hash.GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS,gun,1f,0f,0f);
            lastSight=(tip-origin).Normalized;
            if(!(lastSight.LengthSquared()>.99f))sightGun=0;
            if(sightExport){
                try{GtavxrScopeBarrel2(weapon,lastSight.X,lastSight.Y,lastSight.Z);}
                catch(EntryPointNotFoundException){sightExport=false;}
            }
        }
    }
    internal static uint RifleCue(uint before,uint after){
        uint oldMag=before>>5,mag=after>>5;
        if((before&1)==0 || (after&1)==0 || oldMag==5 || mag==5)return 0;
        if(oldMag==0 && mag==1)return 0x42488321u; // magazine out
        if((oldMag==2 || oldMag==3) && (mag==4 || mag==0))return 0xB8F361C5u; // seated
        if(ChamberClosed(before,after))return 0x304960F8u;
        return 0;
    }
    static int Part(int gun,string first,string second){
        int bone=Function.Call<int>(Hash.GET_ENTITY_BONE_INDEX_BY_NAME,gun,first);
        return bone>=0?bone:Function.Call<int>(Hash.GET_ENTITY_BONE_INDEX_BY_NAME,gun,second);
    }
    static bool ReloadGlowEnabled(){
        int now=Environment.TickCount;
        if(nextHelpCheck==0 || unchecked(now-nextHelpCheck)>=0){
            helpGlow=!String.IsNullOrEmpty(reloadSettings) && GetPrivateProfileInt("VR","help_glow150",1,reloadSettings)!=0;
            nextHelpCheck=unchecked(now+500);
        }
        return helpGlow;
    }

    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern uint GtavxrMgReloadPose1(uint weapon,out ulong token,out float cover,out float bolt);
    static bool mgExport=true;
    static int mgGuideGun,mgGuideBone=-1,mgLogLines,mgLogKey=-1;
    static uint mgLogWeapon;
    static ulong mgLogToken;
    internal static bool MgBoltGuide(uint magazine,uint pose,float cover,int clip){
        if((pose&1)==0 || (magazine&1)==0 || (magazine>>5)!=0)return false;
        if((pose&2)!=0 || ((pose&16)!=0 && !(cover<=.05f)))return false;
        return (pose&4)!=0 || ((pose&8)==0 && clip>0);
    }
    // The MG and Combat MG meshes skin the lid to Breach. Its bind rotation is identity
    // and its local +Y axis is the hinge. Keep the engine's translation and padding.
    static int coverGun,coverIndex=-1,coverMount=-1,coverMountEnd=-1;
    static ulong coverToken;
    static bool wroteCover;
    internal static bool ValidFeedHinge(bool regular,Matrix local){
        bool hinge=regular ? Math.Abs(local.M41-.199424f)<.015f : local.M41>.13f && local.M41<.19f;
        return hinge && local.M43>.05f && local.M43<.11f;
    }
    static void ApplyFeedCover(Ped player,uint weapon,ulong token,float cover){
        bool regular=weapon==0x9D07F764u;
        if(!regular && weapon!=0x7FD62962u && weapon!=0xDBBD7280u)return;
        if(cover<=0 && !wroteCover)return;
        int gun=Function.Call<int>(Hash.GET_CURRENT_PED_WEAPON_ENTITY_INDEX,player,false);
        if(gun==0)return;
        if(gun!=coverGun || token!=coverToken){
            coverGun=gun;coverToken=token;
            coverIndex=Function.Call<int>(Hash.GET_ENTITY_BONE_INDEX_BY_NAME,gun,"Breach");
            coverMount=Function.Call<int>(Hash.GET_ENTITY_BONE_INDEX_BY_NAME,gun,"WAPScop");
            coverMountEnd=Function.Call<int>(Hash.GET_ENTITY_BONE_INDEX_BY_NAME,gun,"WAPScop_2");
        }
        if(coverIndex<0)return;
        Entity receiver=Entity.FromHandle(gun);
        if(receiver==null || coverIndex>=receiver.Bones.Count)return;
        var lid=receiver.Bones[coverIndex];
        Matrix local=lid.PoseMatrix;
        if(!ValidFeedHinge(regular,local))return;
        Matrix rot=Matrix.RotationY(cover*(regular ? 1.916f : 1.798f));
        local.M11=rot.M11;local.M12=rot.M12;local.M13=rot.M13;
        local.M21=rot.M21;local.M22=rot.M22;local.M23=rot.M23;
        local.M31=rot.M31;local.M32=rot.M32;local.M33=rot.M33;
        lid.PoseMatrix=local;
        // PoseMatrix is local animation input. RelativeMatrix is the current
        // model-space palette, which GTA may already have evaluated this frame.
        var parent=lid.Parent;
        if(parent.Index>=0){
            Matrix model=FixedViewRider.AffineFrame(local)*FixedViewRider.AffineFrame(parent.RelativeMatrix);
            lid.RelativeMatrix=FixedViewRider.WithPadding(model,lid.RelativeMatrix);
            if(coverMount>=0){
                var mount=receiver.Bones[coverMount];
                if(mount.Parent.Index==coverIndex){
                    model=FixedViewRider.AffineFrame(mount.PoseMatrix)*model;
                    mount.RelativeMatrix=FixedViewRider.WithPadding(model,mount.RelativeMatrix);
                    if(coverMountEnd>=0){
                        var end=receiver.Bones[coverMountEnd];
                        if(end.Parent.Index==coverMount)
                            end.RelativeMatrix=FixedViewRider.WithPadding(FixedViewRider.AffineFrame(end.PoseMatrix)*model,end.RelativeMatrix);
                    }
                }
            }
        }
        wroteCover=cover>0;
    }
    static void MachineGunGuide(Ped player,uint weapon,uint state,ulong chamberInstance){
        if(!mgExport)return;
        ulong instance;float cover,bolt;uint pose;
        try{pose=GtavxrMgReloadPose1(weapon,out instance,out cover,out bolt);}
        catch(EntryPointNotFoundException){mgExport=false;return;}
        if(pose==0 || instance!=chamberInstance){
            if(mgLogKey!=-2 && mgLogLines<600 && !String.IsNullOrEmpty(diagnosticDir)){
                ++mgLogLines;
                try{File.AppendAllText(Path.Combine(diagnosticDir,"mg-reload.log"),
                    String.Format("{0} weapon={1:X8} waiting for matching reload pose, machine={2} pose={3}\n",Game.GameTime,weapon,state,pose));}
                catch(IOException){}catch(UnauthorizedAccessException){}
            }
            mgLogKey=-2;mgGuideGun=0;return;
        }
        ApplyFeedCover(player,weapon,instance,cover);
        int key=(int)(state|(pose<<8))|((int)(cover*4f)<<16)|((int)(bolt*4f)<<20);
        if((key!=mgLogKey || weapon!=mgLogWeapon || instance!=mgLogToken) &&
           mgLogLines<600 && !String.IsNullOrEmpty(diagnosticDir)){
            mgLogWeapon=weapon;mgLogKey=key;mgLogToken=instance;++mgLogLines;
            try{File.AppendAllText(Path.Combine(diagnosticDir,"mg-reload.log"),String.Format(CultureInfo.InvariantCulture,
                "{0} weapon={1:X8} mag={2} slide={3} chambered={4} cover={5:F2} bolt={6:F2} pose={7}\n",
                Game.GameTime,weapon,state>>5,(state>>1)&3,(pose&8)!=0,cover,bolt,pose));}
            catch(IOException){}catch(UnauthorizedAccessException){}
        }
        if((pose&12)==8 || !ReloadGlowEnabled())return;
        int clip=player.Weapons.Current.AmmoInClip;
        if(!MgBoltGuide(state,pose,cover,clip))return;
        int gun=Function.Call<int>(Hash.GET_CURRENT_PED_WEAPON_ENTITY_INDEX,player,false);
        if(gun==0)return;
        bool mk2=weapon==0xDBBD7280u;
        Vector3 pos;
        if(mk2 || weapon==0x7FD62962u){
            // Use the center of the charging pad on both Combat MG models.
            // Draw their measured model-space center through the native stroke.
            pos=Function.Call<Vector3>(Hash.GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS,gun,
                .149f-.100f*bolt,-.037f,.047f);
        }else{
            if(gun!=mgGuideGun){
                mgGuideGun=gun;
                mgGuideBone=Function.Call<int>(Hash.GET_ENTITY_BONE_INDEX_BY_NAME,gun,"Gun_Cock1");
            }
            if(mgGuideBone<0)return;
            pos=Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE,gun,mgGuideBone);
        }
        Function.Call(Hash.DRAW_MARKER,28,pos.X,pos.Y,pos.Z,0f,0f,0f,0f,0f,0f,
            .026f,.026f,.026f,255,210,20,210,false,false,2,false,0,0,false);
    }

    static void RifleGuide(Ped player,uint state){
        uint mag=state>>5;
        bool inserting=mag==2 || mag==3;
        if(!inserting && ((state&31)!=17 && (state&31)!=21))return;
        if(!ReloadGlowEnabled())return;
        bool atMagazine=inserting || player.Weapons.Current.AmmoInClip<=0;
        int gun=Function.Call<int>(Hash.GET_CURRENT_PED_WEAPON_ENTITY_INDEX,player,false);
        if(gun==0)return;
        if(gun!=guideGun){
            guideGun=gun;guideMag=Part(gun,"WAPClip","gun_magazine");
            guideChamber=Part(gun,"gun_bolt","gun_vfx_eject");
        }
        int part=atMagazine?guideMag:guideChamber;
        if(part<0)return;
        var pos=Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE,gun,part);
        Function.Call(Hash.DRAW_MARKER,28,pos.X,pos.Y,pos.Z,0f,0f,0f,0f,0f,0f,
            .022f,.022f,.022f,255,210,20,195,false,false,2,false,0,0,false);
    }
    // GTA's original railgun has one native round per clip. Let GTA handle the
    // reload first, then reconcile an empty clip only for an accepted VR reload.
    internal static bool RailLoadAccepted(uint before,uint after){
        if((before&after&1)==0)return false;
        uint oldMag=before>>5,mag=after>>5;
        return (oldMag==3 && mag==4) || (mag==5 && oldMag!=5);
    }
    internal static bool RailLeverFeed(uint before,uint after,int clip,int total){
        // Both samples must describe the installed magazine and an empty VR
        // chamber. The game reports lever pickup as slide HOME -> HELD.
        return before==17 && after==19 && clip==0 && total>0;
    }
    static int railActor,railEntity,railStart,railLastSample,railRows;
    static int railLastAmmo=-2,railLastClip=-2;
    static uint railLastState;
    static bool railPending;
    static readonly OutputArgument railClip=new OutputArgument();
    static void RailReloadTick(Ped player,uint weapon,uint state,ulong token){
        int now=Game.GameTime;
        bool same=weapon==chamberWeapon && token!=0 && token==chamberToken && railActor==player.Handle;
        if(!same || (state>>5==1 || state>>5==2))railPending=false;
        bool accepted=same && RailLoadAccepted(chamberState,state);
        // A physically inserted magazine can return straight to idle when the VR
        // machine declines a reload. Only ask GTA to process that request.
        bool requestNative=same && (chamberState>>5)==3 && (state>>5)==0 && (state&1)!=0;
        if(state==0 && Function.Call<bool>(Hash.IS_CONTROL_JUST_PRESSED,0,(int)Control.Reload))
            requestNative=true;
        bool changed=state!=railLastState || !same;
        if(!requestNative && !accepted && !railPending && !changed && unchecked((uint)(now-railLastSample))<100)return;
        // While the physical machine is inactive, limit readback to 10 Hz as well.
        if(!requestNative && state==0 && railLastState==0 && unchecked((uint)(now-railLastSample))<100)return;
        railLastSample=now;
        int entity=Function.Call<int>(Hash.GET_CURRENT_PED_WEAPON_ENTITY_INDEX,player,0);
        bool sameInstance=same && entity!=0 && entity==railEntity;
        if(!sameInstance){railPending=false;accepted=false;if(entity!=railEntity)requestNative=false;}
        railActor=player.Handle;railEntity=entity;
        int clip=Function.Call<bool>(Hash.GET_AMMO_IN_CLIP,player,weapon,railClip)?railClip.GetResult<int>():-1;
        int total=Function.Call<int>(Hash.GET_AMMO_IN_PED_WEAPON,player,weapon);
        if(accepted && entity!=0 && clip==0 && total>0){railPending=true;railStart=now;}
        bool nativeStarted=requestNative && entity!=0 && clip==0 && total>0 &&
            !Function.Call<bool>(Hash.IS_PED_RELOADING,player) && Function.Call<bool>(Hash.MAKE_PED_RELOAD,player);
        bool leverFeed=sameInstance && RailLeverFeed(chamberState,state,clip,total);
        bool synced=false;
        if(leverFeed && !Function.Call<bool>(Hash.IS_PED_RELOADING,player) &&
           Function.Call<int>(Hash.GET_MAX_AMMO_IN_CLIP,player,weapon,true)==1){
            // Stage the one round while the hand is still on the lever. The
            // game's physical machine decides whether the stroke chambers it.
            synced=Function.Call<bool>(Hash.SET_AMMO_IN_CLIP,player,weapon,1);
        }
        if(railPending){
            uint age=unchecked((uint)(now-railStart));
            if(age>1300 || clip!=0 || total<=0 || entity==0 || !same || ((state>>5)!=4 && (state>>5)!=5))railPending=false;
            else if(age>=160 && !Function.Call<bool>(Hash.IS_PED_RELOADING,player) &&
                    Function.Call<int>(Hash.GET_MAX_AMMO_IN_CLIP,player,weapon,true)==1){
                railPending=false;
                synced=Function.Call<bool>(Hash.SET_AMMO_IN_CLIP,player,weapon,1);
            }
        }
        if(railRows<220 && !String.IsNullOrEmpty(diagnosticDir) &&
           (state!=railLastState || total!=railLastAmmo || clip!=railLastClip || accepted || synced || requestNative)){
            railRows++;
            try{File.AppendAllText(Path.Combine(diagnosticDir,"railgun-reload.log"),String.Format(CultureInfo.InvariantCulture,
                "{0} entity={1} mag={2} slide={3} loaded={4} active={5} total={6} clip={7} accepted={8} clip_sync={9} native_request={10} native_started={11} lever_feed={12}\n",
                now,entity,state>>5,(state>>1)&3,(state>>3)&1,state&1,total,clip,accepted,synced,requestNative,nativeStarted,leverFeed));}
            catch(IOException){}catch(UnauthorizedAccessException){}
        }
        railLastState=state;railLastAmmo=total;railLastClip=clip;
    }
    static void ChamberTick(Ped player,uint weapon){
        ulong token;uint state;
        if(!chamberAvailable)return;
        try{state=GtavxrManualChamberState1(out token);}
        catch(EntryPointNotFoundException){chamberAvailable=false;return;}
        if(weapon!=feedbackWeapon){
            feedbackWeapon=weapon;guideGun=0;
            uint group=Function.Call<uint>(Hash.GET_WEAPONTYPE_GROUP,weapon);
            sniperFeedback=group==(uint)WeaponGroup.Sniper;scopeWasOpen=false;sightGun=0;
            rifleFeedback=group==0x39D5C192u;
            machineGunFeedback=group==0x451B04BCu;
            mgGuideGun=0;mgLogKey=-1;
        }
        if((rifleFeedback || sniperFeedback) && (weapon!=chamberWeapon || state!=chamberState) &&
           reloadLogLines<450 && !String.IsNullOrEmpty(diagnosticDir)){
            reloadLogLines++;
            try{File.AppendAllText(Path.Combine(diagnosticDir,"rifle-reload.log"),String.Format(CultureInfo.InvariantCulture,
                "{0} weapon={1:X8} machine={2} mag={3} slide={4} loaded={5}\n",Environment.TickCount,weapon,
                state&1,state>>5,(state>>1)&3,(state>>3)&1));}
            catch(IOException){}catch(UnauthorizedAccessException){}
        }
        if(weapon==0x6D544C99u)RailReloadTick(player,weapon,state,token);
        else if(railActor!=0){railPending=false;railActor=railEntity=0;railLastState=0;railLastAmmo=railLastClip=-2;}
        if(rifleFeedback && state!=0)RifleGuide(player,state);
        if(sniperFeedback)ObserveScopeEntry(player,weapon);
        if(machineGunFeedback)MachineGunGuide(player,weapon,state,token);
        if(state!=0 && token==chamberToken && weapon==chamberWeapon){
            uint cue=(rifleFeedback || weapon==0x14E5AFD5u)?RifleCue(chamberState,state):
                (ChamberClosed(chamberState,state)?0x304960F8u:0u);
            if(cue!=0){
                uint set=ChamberSet(weapon);
                if(rifleFeedback){
                    if(set==0)set=0x5B519B63u; // Retail assault rifle reload set for unmapped variants.
                    GtavxrReloadClick1();
                }
                if(set!=0){
                    int gun=Function.Call<int>(Hash.GET_CURRENT_PED_WEAPON_ENTITY_INDEX,player,false);
                    Function.Call((Hash)0x5B9853296731E88DUL,-1,cue,gun!=0?gun:player.Handle,set,false,0);
                }
            }
        }
        chamberState=state;chamberWeapon=weapon;chamberToken=token;
    }
    internal static void Tick(){
        if(!available)return;
        uint events;
        try{events=GtavxrReadMeleeAudio1();}
        catch(EntryPointNotFoundException){available=false;return;}
        if(Game.IsPaused){railPending=false;railActor=0;chamberState=0;ClearTool();return;}
        Ped p=Game.Player.Character;
        if(p==null || !p.Exists()){railPending=false;railActor=0;chamberState=0;ClearTool();return;}
        if(Function.Call<bool>(Hash.IS_CONTROL_PRESSED,0,140) || Function.Call<bool>(Hash.IS_DISABLED_CONTROL_PRESSED,0,140)){
            lastButton=Environment.TickCount;lastButtonActor=p.Handle;
        }
        if(p.IsDead || p.IsInVehicle() || !Game.Player.CanControlCharacter ||
           Function.Call<bool>(Hash.IS_PED_RUNNING_MOBILE_PHONE_TASK,p) || GtavxrPsvr2Crouch.NativeWeaponWheelOpen()){
            railPending=false;railActor=0;chamberState=0;ClearTool();return;
        }
        uint weapon=Function.Call<uint>(Hash.GET_SELECTED_PED_WEAPON,p);
        ChamberTick(p,weapon);
        if(weapon!=0xA2719263u){ArmedTick(p,weapon,events,Environment.TickCount);return;}
        ClearTool();
        if(events==0)return;
        bool nativeAction=Function.Call<bool>(Hash.IS_PED_PERFORMING_MELEE_ACTION,p);
        if(nativeAction && p.Handle==lastButtonActor && unchecked((uint)(Environment.TickCount-lastButton))<750)return;
        uint motion=events>>8;
        events&=255;
        for(int hand=0;hand<2;++hand,events>>=4){
            if(!nativeAction && (motion&(1u<<hand))!=0)GtavxrMeleeSwingHaptic1((uint)hand,1);
            uint active=(events&3)&(events>>2);
            if(!nativeAction && (active&1)!=0){
                Play(-1,ClothSwing,p.Handle);
                Exhale(p);
            }
            if((active&2)==0)continue;
            int target=ImpactEntity(p,hand);
            bool exists=target!=0 && Function.Call<bool>(Hash.DOES_ENTITY_EXIST,target);
            bool ped=exists && Function.Call<bool>(Hash.IS_ENTITY_A_PED,target);
            // The original jab specifies a separate response layer in addition to the fist impact.
            // Keep the fist transient close to the listener and the response on the struck actor.
            if(ped)PedSound(p,hand,target,false);
            else if(soundedActor[hand]!=p.Handle || unchecked((uint)(Environment.TickCount-soundedAt[hand]))>=185){
                Play(-1,GeneralHit,p.Handle);
                ImpactLog(hand,target,false,"contact");
            }
        }
    }
}

internal sealed class StunRodContact
{
    static readonly float[] stations={.55f,.75f,.95f};
    readonly Vector3[] previous=new Vector3[3];
    readonly ShapeTestHandle[] probes=new ShapeTestHandle[3];
    int weapon, lastSample, earliestStroke, consumedStroke, pendingMask, probeTime, probeStroke;
    Vector3 near,far;
    bool fitted;
    internal int Damage {get;private set;}

    internal void Reset(){
        weapon=lastSample=earliestStroke=consumedStroke=pendingMask=0;
        fitted=false;
    }
    // The weapon model may use any primary axis. Its held hand identifies
    // which end is the handle, and the strikes sample only the distal half.
    internal static bool FindEnds(Vector3 low,Vector3 high,Vector3 grip,out Vector3 near,out Vector3 far){
        Vector3 span=high-low;
        near=far=(low+high)*.5f;
        if(span.X>=span.Y && span.X>=span.Z){near.X=low.X;far.X=high.X;}
        else if(span.Y>=span.Z){near.Y=low.Y;far.Y=high.Y;}
        else{near.Z=low.Z;far.Z=high.Z;}
        float length=(far-near).LengthSquared();
        if(!(length>.22f*.22f && length<.95f*.95f))return false;
        if((near-grip).LengthSquared()>(far-grip).LengthSquared()){
            Vector3 swap=near;near=far;far=swap;
        }
        return (near-grip).LengthSquared()<.25f*.25f;
    }
    internal static bool SweepAllowed(Vector3 oldPoint,Vector3 point,uint age){
        float distance=(point-oldPoint).LengthSquared();
        return age<=85 && distance>=.012f*.012f && distance<=.40f*.40f;
    }
    internal static bool ActiveStroke(int stroke,int consumed,int now){
        return stroke!=0 && stroke!=consumed && unchecked((uint)(now-stroke))<=350;
    }
    bool Fit(Ped player,int hand,int handle){
        uint model=Function.Call<uint>(Hash.GET_ENTITY_MODEL,handle);
        if(model!=Function.Call<uint>(Hash.GET_WEAPONTYPE_MODEL,PhysicalMeleeAudio.StunRod) &&
           model!=Function.Call<uint>(Hash.GET_HASH_KEY,"w_me_rod_m41_hi"))return false;
        Vector3 low,high;
        using(var min=new OutputArgument())
        using(var max=new OutputArgument()){
            Function.Call(Hash.GET_MODEL_DIMENSIONS,model,min,max);
            low=min.GetResult<Vector3>();high=max.GetResult<Vector3>();
        }
        int marker=Function.Call<int>(Hash.GET_ENTITY_BONE_INDEX_BY_NAME,handle,"Gun_GripR");
        Vector3 grip=marker>=0 ? Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE,handle,marker)
                               : Function.Call<Vector3>(Hash.GET_PED_BONE_COORDS,player,hand==0?0x49D9:0xDEAD,0f,0f,0f);
        Vector3 local=Function.Call<Vector3>(Hash.GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS,handle,grip.X,grip.Y,grip.Z);
        if(!FindEnds(low,high,local,out near,out far))return false;
        float stock=Function.Call<float>(Hash.GET_WEAPON_DAMAGE,PhysicalMeleeAudio.StunRod,0);
        // GTA's original model has zero base health damage and an electric
        // effect. The scripted contact adds a light hit when no damage is set.
        Damage=stock>0 && stock<=100 ? Math.Max(1,(int)Math.Round(stock)) : 5;
        return true;
    }
    internal bool Update(Ped player,int hand,int now,int stroke,out ShapeTestResult hit){
        hit=default(ShapeTestResult);
        int handle=Function.Call<int>(Hash.GET_CURRENT_PED_WEAPON_ENTITY_INDEX,player,false);
        if(handle!=weapon){
            int previousHit=consumedStroke;
            Reset();
            consumedStroke=previousHit;
            weapon=handle;earliestStroke=now;
        }
        if(handle==0)return false;
        if(!fitted){
            // The selected hash can change before the replacement mesh is attached.
            if(unchecked((uint)(now-earliestStroke))<55)return false;
            fitted=Fit(player,hand,handle);
            if(!fitted){earliestStroke=now;return false;}
        }
        bool active=ActiveStroke(stroke,consumedStroke,now);
        if(pendingMask!=0){
            bool current=active && probeStroke==stroke && unchecked((uint)(now-probeTime))<=125;
            for(int i=0;i<probes.Length;i++)if((pendingMask&(1<<i))!=0){
                ShapeTestResult candidate;
                int status=(int)probes[i].GetResult(out candidate);
                if(status!=1 || !current)pendingMask&=~(1<<i);
                if(!current || status!=2 || !candidate.DidHit)continue;
                Entity collider;
                if(candidate.TryGetHitEntity(out collider) && collider!=null &&
                   (collider.Handle==handle || collider.Handle==player.Handle))continue;
                hit=candidate;
                pendingMask=0;
                consumedStroke=stroke;
                lastSample=0;
                return true;
            }
        }
        Vector3 a=Function.Call<Vector3>(Hash.GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS,weapon,near.X,near.Y,near.Z);
        Vector3 b=Function.Call<Vector3>(Hash.GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS,weapon,far.X,far.Y,far.Z);
        bool cast=active && lastSample!=0 && pendingMask==0;
        for(int i=0;i<stations.Length;i++){
            Vector3 point=a+(b-a)*stations[i];
            if(cast && SweepAllowed(previous[i],point,unchecked((uint)(now-lastSample)))){
                probes[i]=ShapeTest.StartTestCapsule(previous[i],point,.055f,
                    (IntersectFlags)(1|2|4|8|16),player,(ShapeTestOptions)4);
                if(!probes[i].IsRequestFailed)pendingMask|=1<<i;
            }
            previous[i]=point;
        }
        if(cast && pendingMask!=0){probeTime=now;probeStroke=stroke;}
        lastSample=now;
        return false;
    }
}

internal sealed class BikeHandsetTask
{
    internal enum Action { None,Start,Stop }
    internal bool Requested {get; private set;}
    bool stopping;
    internal void Reset(){Requested=stopping=false;}
    internal Action Update(bool wanted,bool running){
        if(wanted){
            if(stopping && !running)Reset();
            if(!Requested && !running){Requested=true;return Action.Start;}
        }else if(Requested){
            if(!running)Reset();
            else if(!stopping){stopping=true;return Action.Stop;}
        }
        return Action.None;
    }
}

// A shot may reach the clip counter and the shooting flag on adjacent script ticks.
internal sealed class WeaponShotFeedback
{
    int actor, previousClip, hand, lastTrigger, lastShot;
    uint weapon;
    bool driver, wasShooting, delivered;
    internal void Reset(){actor=0;}
    // Both triggers can be held for a single right-hand weapon. Use the visible grip
    // on that shot, with the stock right hand as fallback for overlapping wrists.
    internal static int GripHand(float left,float right){return left<.35f && left+.03f<right ? 1 : 2;}
    internal int Observe(int ped,uint selected,bool driving,int triggers,int clip,bool shooting,int now,int interval)
    {
        bool changed=actor!=ped || weapon!=selected || driver!=driving;
        if(changed){
            actor=ped;weapon=selected;driver=driving;previousClip=-1;
            hand=0;wasShooting=delivered=false;
        }
        if(triggers!=0){hand=triggers;lastTrigger=now;}
        bool spent=clip>=0 && previousClip>=0 && clip<previousClip;
        uint age=unchecked((uint)(now-lastShot));
        bool shot=spent || (shooting && !wasShooting) ||
            (shooting && clip<0 && age>=interval);
        wasShooting=shooting;previousClip=clip;
        if(!shot || hand==0 || unchecked((uint)(now-lastTrigger))>80 ||
           (delivered && age<Math.Min(50,Math.Max(1,interval/2))))return 0;
        delivered=true;lastShot=now;
        return hand;
    }
}

// GTA owns the case selection, filming camera and all mission transitions.
// Sample XR while a mission owns a control, including player-control-off phases.
internal sealed class StoryInteractions
{
    const int Off=0,Video=4,CaseButton=5,CaseScene=6,ZoomOnly=7;
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrMissionCamera1(int view,[Out] float[] axes);
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrStoryView1([Out] float[] position);
    readonly float[] axes=new float[3],eyes=new float[6],lensValues=new float[7];
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrMissionLens1([In] float[] pose);
    bool lensExport=true;
    bool PublishLens(float[] values){
        if(!lensExport)return false;
        try{return GtavxrMissionLens1(values)!=0;}
        catch(EntryPointNotFoundException){lensExport=false;return false;}
    }
    uint michaelHash;
    bool prologue;
    int switchTrace;
    readonly TutorialWheel tutorial=new TutorialWheel();
    // The initial Down gesture normally opens the selector without choosing
    // anyone. This tutorial has only one destination. Let a deliberate hold
    // also point to Trevor, while GTA continues to own the release and switch.
    internal sealed class TutorialWheel {
        int start,last;
        public bool Active {get;private set;}
        public bool Select(int now,bool available,int sample){
            if(!available || (sample&65536)==0){Active=false;return false;}
            if(!Active || unchecked((uint)(now-last))>150)start=now;
            Active=true;last=now;
            return unchecked((uint)(now-start))>=400;
        }
    }
    internal static bool SwitchPrompt(bool running,bool hint,bool audio,bool michael,Vector3 pos){
        return running && (hint || (audio && michael && Math.Abs(pos.X-5296.69f)<5 &&
            Math.Abs(pos.Y+5188.16f)<5 && Math.Abs(pos.Z-83.52f)<3));
    }
    internal bool TutorialInput(int sample,bool paused,string dir){
        if(!prologue && !tutorial.Active)return false;
        int now=Environment.TickCount;
        bool prior=tutorial.Active;
        bool available=prologue && !paused && (sample&65536)!=0 &&
            !Function.Call<bool>(Hash.IS_PAUSE_MENU_ACTIVE) && !Function.Call<bool>(Hash.IS_WARNING_MESSAGE_ACTIVE) &&
            !Function.Call<bool>(Hash.IS_PLAYER_SWITCH_IN_PROGRESS) && !Function.Call<bool>(Hash.IS_SCREEN_FADED_OUT);
        if(available){
            Ped p=Game.Player.Character;
            available=p!=null && p.Exists() && p.IsAlive && SwitchPrompt(prologue,
                Help("PROHLP_SWITCH2") || Help("PROHLP_SWITCH4"),
                Function.Call<bool>(Hash.IS_AUDIO_SCENE_ACTIVE,"PROLOGUE_SWITCH_TO_TREVOR"),
                unchecked((uint)p.Model.Hash)==michaelHash,p.Position);
        }
        bool right=tutorial.Select(now,available,sample);
        if(!tutorial.Active){
            if(prior)Trace(dir,"prologue switch released sample="+sample+" paused="+paused);
            return false;
        }
        bool down=Pressed(0,19);
        bool supplied=!down && Function.Call<bool>(Hash.SET_CONTROL_VALUE_NEXT_FRAME,0,19,1f);
        // Selector reads the exclusive axes in group 0 even while ordinary
        // camera control is disabled. No direct player/model or script edits.
        bool sent=false;
        if(right){
            Function.Call(Hash.SET_CONTROL_VALUE_NEXT_FRAME,0,12,0f);
            sent=Function.Call<bool>(Hash.SET_CONTROL_VALUE_NEXT_FRAME,0,13,1f);
        }
        if(!prior || unchecked((uint)(now-switchTrace))>=250){
            switchTrace=now;
            Trace(dir,"prologue switch sample="+sample+" nativeDown="+down+" supplied="+supplied+
                " right="+right+" sent="+sent+" padX="+Function.Call<float>(Hash.GET_DISABLED_CONTROL_NORMAL,0,13)+
                " padY="+Function.Call<float>(Hash.GET_DISABLED_CONTROL_NORMAL,0,12));
        }
        return true;
    }
    internal sealed class Selector {
        int actor,start,last,confirmed;
        bool tracking,canceled;
        internal bool Active {get;private set;}
        internal void Reset(){tracking=canceled=Active=false;}
        internal void Cancel(){canceled=tracking;Active=false;}
        internal bool Update(int now,int ped,bool held,bool allowed,bool down,bool hint,bool hud,bool fallback){
            if(!held){Reset();return false;}
            if(!tracking){
                tracking=true;actor=ped;start=now;
            }else if(actor!=ped || unchecked((uint)(now-last))>150)canceled=true;
            last=now;
            if(!allowed || canceled || ped==0){Cancel();return false;}
            if(!Active){
                if(!down && !hint)start=now;
                Active=hint || (down && (hud || (fallback && unchecked((uint)(now-start))>=200)));
                if(Active)confirmed=now;
            }else if(down || hint || hud)confirmed=now;
            else if(unchecked((uint)(now-confirmed))>100)Cancel();
            return Active;
        }
    }
    readonly Selector selector=new Selector();
    internal bool RouteWheel(int sample,string dir){
        bool held=(sample&65536)!=0;
        bool prior=selector.Active;
        int now=Environment.TickCount;
        if(!held){
            selector.Reset();
            if(tutorial.Active)TutorialInput(0,false,dir);
            if(prior)Trace(dir,"selector released actor="+priorPed+" mission="+Script);
            return false;
        }
        Ped p=Game.Player.Character;
        bool allowed=p!=null && p.Exists() && p.IsAlive && !Filming && !sceneActive &&
            !Interrupted() && !Function.Call<bool>(Hash.IS_PED_RUNNING_MOBILE_PHONE_TASK,p) &&
            !GtavxrPsvr2Crouch.NativeWeaponWheelOpen();
        if(TutorialInput(sample,!allowed,dir)){selector.Reset();return true;}
        bool down=allowed && (Pressed(0,19) || Pressed(2,19));
        bool eligible=allowed && mission!=null && mission.Prompts!=null;
        bool hint=false;
        if(eligible && !prior)foreach(string label in mission.Prompts)if(Help(label)){hint=true;break;}
        bool hud=allowed && (!prior || !down) && GtavxrPsvr2Crouch.SwitchWheelEffect();
        bool fallback=eligible && !prior && down && Function.Call<bool>(Hash.IS_CONTROL_ENABLED,0,19);
        bool open=selector.Update(now,allowed ? p.Handle : 0,true,allowed,down,hint,hud,fallback);
        if(open!=prior)Trace(dir,"selector open="+open+" mission="+Script+" actor="+(allowed ? p.Handle : 0)+
            " nativeDown="+down+" prompt="+hint+" effect="+hud+" heldFallback="+(open && !hint && !hud));
        if(!open)return false;
        if(!down && hint)Function.Call(Hash.SET_CONTROL_VALUE_NEXT_FRAME,0,19,1f);
        if((sample&65535)!=0){
            Function.Call(Hash.SET_CONTROL_VALUE_NEXT_FRAME,0,13,(((sample>>8)&255)-128)/127f);
            Function.Call(Hash.SET_CONTROL_VALUE_NEXT_FRAME,0,12,((sample&255)-128)/127f);
        }
        return true;
    }
    // A running script only narrows the search. Never take ownership until
    // this player's animation or the game's actual selector confirms it.
    internal enum TaskKind { None, Stationary, Interactive }
    sealed class Clips {
        internal readonly string Dictionary;
        internal readonly TaskKind Kind;
        internal readonly string[] Names;
        internal Clips(string dict,TaskKind kind,params string[] names){
            Dictionary=dict;Kind=kind;Names=names;
        }
    }
    sealed class Mission {
        internal readonly string Script;
        internal readonly string[] Prompts;
        internal readonly Clips[] Groups;
        internal uint HashKey;
        internal Mission(string name,string[] prompts,params Clips[] groups){
            Script=name;Prompts=prompts;Groups=groups;
        }
        internal bool RunningNow(){
            if(HashKey==0)HashKey=Function.Call<uint>(Hash.GET_HASH_KEY,Script);
            return Running(HashKey);
        }
    }
    readonly Mission phoneCamera=new Mission("appcamera",null);
    readonly Mission[] missions={
        new Mission("jewelry_setup1",null),
        new Mission("carsteal2",null),
        new Mission("prologue1",null),
        new Mission("paparazzo2",null),
        new Mission("jewelry_heist",new[]{"H_SWITCHM","H_SWITCHF"}),
        new Mission("franklin0",null,
            new Clips("missfra0_chop_find",TaskKind.Stationary,"open_train_car_fra")),
        new Mission("armenian3",null,
            new Clips("missarmenian3mcs_1a",TaskKind.Interactive,"climb_in_window_v2"),
            new Clips("missarmenian3_tryopendoor",TaskKind.Stationary,"LockedDoor_TryOpen_Stealth","lockeddoor_tryopen")),
        new Mission("agency_heist3a",null,
            new Clips("missfbi_s4mop",TaskKind.Stationary,"pickup_bucket","pickup_bucket_0","Put_Down_Bucket","pickup_mop","return_mop","swipe_card"),
            new Clips("missfbi_s4mop",TaskKind.Interactive,"clean_mop_front_player","clean_mop_right_player","clean_mop_back_player","clean_mop_left_player")),
        new Mission("fbi5a",null,
            new Clips("missfbi5ig_22",TaskKind.Stationary,"take_chemical_player0"),
            new Clips("missfbi5ig_20b",TaskKind.Stationary,"press_open_door_player0")),
        new Mission("family6",null,
            new Clips("missfam6ig_8_ponytail",TaskKind.Interactive,"ig_7_loop_michael","ig_7_outro_michael"),
            new Clips("missfam6ig_1_pierce",TaskKind.Interactive,"ig_1_loop_michael","ig_1_ear_michael","ig_1_nose_michael","ig_1_brow_michael")),
        new Mission("docks_setup",null,
            new Clips("missheistdockssetup1trevor_crane",TaskKind.Interactive,"get_in","idle","get_out")),
        new Mission("michael2",null,
            new Clips("missmic2_washing_face",TaskKind.Interactive,"michael_washing_face"),
            new Clips("missmic2ig_11",TaskKind.Interactive,"mic_2_ig_11_intro_p_one","mic_2_ig_11_winning_p_one","mic_2_ig_11_losing_p_one")),
        new Mission("finale_heist2a",new[]{"F3A_SWITCHFRAN"},
            new Clips("missbigscore2aswitch",TaskKind.Interactive,"switch_mic_car_fra_laptop_fra")),
        new Mission("family3",new[]{"FAM3_HSWITCH"}),
        new Mission("docks_heistb",new[]{"DS2_SWITCHS","DS2_SWITCHS2"}),
        new Mission("finale_heist2b",new[]{"F3B_SWITREV"}),
        new Mission("franklin2",new[]{"FRAN2_SWITCH2"}),
        new Mission("fbi2",new string[0])
    };
    Mission mission;
    string Script {get{return mission==null ? "ordinary" : mission.Script;}}
    void ProbeMission(int now,string dir){
        if(probed && unchecked((uint)(now-lastProbe))<200)return;
        lastProbe=now;probed=true;
        // The phone app can run inside several different story scripts.
        Mission next=phoneCamera.RunningNow() ? phoneCamera : null;
        if(next==null){
            if(mission!=null && mission!=phoneCamera && mission.RunningNow())return;
            foreach(Mission item in missions)if(item.RunningNow()){next=item;break;}
        }
        if(next==mission)return;
        Stop();
        mission=next;
        store=Script=="jewelry_heist";film=Script=="paparazzo2";prologue=Script=="prologue1";
        if(prologue && michaelHash==0)michaelHash=Function.Call<uint>(Hash.GET_HASH_KEY,"player_zero");
        Trace(dir,"mission="+Script+" controls reset");
    }
    // Release immediately on clip end, even if the next mission probe is not due.
    Clips group;
    string animation;
    int checkedAt,followEnd,lastSceneTrace;
    bool anchored,sceneExport=true;
    TaskKind DetectClip(Ped p,int now){
        if(group!=null){
            if(Function.Call<bool>(Hash.IS_ENTITY_PLAYING_ANIM,p,group.Dictionary,animation,3))return group.Kind;
            group=null;animation=null;
        }else if(unchecked((uint)(now-checkedAt))<50)return TaskKind.None;
        checkedAt=now;
        foreach(Clips clips in mission.Groups){
            if(!Function.Call<bool>(Hash.HAS_ANIM_DICT_LOADED,clips.Dictionary))continue;
            foreach(string name in clips.Names){
                if(!Function.Call<bool>(Hash.IS_ENTITY_PLAYING_ANIM,p,clips.Dictionary,name,3))continue;
                group=clips;animation=name;sceneStart=now;return clips.Kind;
            }
        }
        return TaskKind.None;
    }
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrStoryScene1(int state,float x,float y,[Out] float[] sample);
    void PublishScene(int state,Vector3 pos){
        if(!sceneExport || (state==0 && !anchored))return;
        try{
            int result=GtavxrStoryScene1(state,pos.X,pos.Y,cabinetSample);
            anchored=result!=0;cabinetAdjusted=result==2;
        }catch(EntryPointNotFoundException){sceneExport=anchored=cabinetAdjusted=false;}
    }
    internal struct ScenePlan {
        internal bool Native,Follow,LockWalk;
        internal ScenePlan(TaskKind task,bool safe,bool gameplay,bool control,uint age){
            Native=safe && (task==TaskKind.Interactive || (task==TaskKind.Stationary && age<4000));
            Follow=Native && gameplay && task==TaskKind.Stationary;
            LockWalk=Follow && control;
        }
    }
    // Crossing a task boundary cancels any pending recenter. Only an
    // actual walk lock filters a stick. Interactive scenes keep native axes.
    bool SetScene(bool active,bool holdWalk,bool showroom){
        bool changed=sceneActive!=active || walkLocked!=holdWalk;
        if(changed)ClearOrigin();
        sceneActive=active;walkLocked=holdWalk;NativeFeet=showroom || active;
        recovery.Scene(active);
        return changed;
    }
    void TaskTick(Ped p,int now,string dir){
        string before=animation;
        TaskKind task=DetectClip(p,now);
        if(task==TaskKind.None && !sceneActive && !anchored)return;
        bool safe=!Interrupted() && !Function.Call<bool>(Hash.IS_PED_IN_ANY_VEHICLE,p,true) &&
            !Function.Call<bool>(Hash.IS_ENTITY_ATTACHED,p) && !p.IsRagdoll && !p.IsGettingUp &&
            !GtavxrPsvr2Crouch.NativeWeaponWheelOpen() && !Function.Call<bool>(Hash.IS_PED_RUNNING_MOBILE_PHONE_TASK,p);
        bool gameplay=safe && Function.Call<bool>(Hash.IS_GAMEPLAY_CAM_RENDERING);
        bool control=gameplay && Function.Call<bool>(Hash.IS_PLAYER_CONTROL_ON,Game.Player.Handle);
        var plan=new ScenePlan(task,safe,gameplay,control,unchecked((uint)(now-sceneStart)));
        if(sceneActive && task==TaskKind.None)followEnd=now;
        bool changed=SetScene(plan.Native,plan.LockWalk,false) || before!=animation;
        // Scripted cameras and interactive tasks own both sticks. A residual
        // view correction may settle after handback, but cannot inhibit walking.
        bool settle=task==TaskKind.None && anchored && control && unchecked((uint)(now-followEnd))<1200;
        PublishScene(plan.Follow ? 2 : settle ? 1 : 0,p.Position);
        if(settle && !cabinetAdjusted)PublishScene(0,Vector3.Zero);
        if(walkLocked || mode==CaseScene)Sample(walkLocked ? CaseScene : Off);
        mode=walkLocked ? CaseScene : Off;
        if(changed || (anchored && unchecked((uint)(now-lastSceneTrace))>=500)){
            lastSceneTrace=now;
            Trace(dir,"mission="+Script+" actor="+p.Handle+" clip="+(animation ?? "end")+
            " task="+task+" nativeFeet="+NativeFeet+" walkLock="+walkLocked+" gameplay="+gameplay+
            " control="+control+" follow="+anchored+CabinetTrace());
        }
    }
    int mode,lastProbe,lastTrace,traceCount,renderAttempts,lastRequest,priorPed;
    bool store,film,bridge=true,eyeReader=true,previousB,buttonReady,probed;
    bool pending,previousNative,reportedMotion;
    int pendingAt;
    internal static bool NativeFeet {get;private set;}
    bool storeReady,walkLocked,sceneActive,watchClip;
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrStoryCabinet1(int mode,float x,float y,[Out] float[] sample);
    readonly float[] cabinetSample=new float[4];
    bool cabinetExport=true,cabinetAdjusted;
    void PublishCabinet(int state,Vector3 actor){
        if(!cabinetExport)return;
        try{cabinetAdjusted=GtavxrStoryCabinet1(state,actor.X,actor.Y,cabinetSample)==2;}
        catch(EntryPointNotFoundException){cabinetExport=cabinetAdjusted=false;}
    }
    string CabinetTrace(){
        if(!anchored && !(store && NativeFeet))return "";
        return " adjusted="+cabinetAdjusted+" raw_m="+cabinetSample[0]+" shown_m="+cabinetSample[1]+
            " correction_m="+cabinetSample[2]+" peakFrameGap_ms="+cabinetSample[3];
    }
    int sceneStart,clipStart,clipProbe;
    bool clipActive;
    // GTA brackets the synchronized case task with this audio scene. Check
    // the player's own clip after B as a fallback if audio is unavailable.
    static readonly string[] caseClips={
        "FP_smash_case_necklace","FP_smash_case_e","FP_smash_case_tray_a","FP_smash_case_tray_b",
        "smash_case_necklace","smash_case_e","smash_case_tray_a","smash_case_tray_b"
    };
    bool Cabinet(Ped p,int now){
        if(unchecked((uint)(now-clipStart))>=3600)watchClip=false;
        if(Function.Call<bool>(Hash.IS_AUDIO_SCENE_ACTIVE,"JSH_2B_CABINET_SMASH"))return true;
        if(!watchClip)return false;
        if(unchecked((uint)(now-clipProbe))<50)return clipActive;
        clipProbe=now;clipActive=false;
        foreach(string clip in caseClips){
            if(!Function.Call<bool>(Hash.IS_ENTITY_PLAYING_ANIM,p,"missheist_jewel",clip,3))continue;
            clipActive=true;break;
        }
        return clipActive;
    }
    internal static bool ShowroomPlayable(bool control,bool camera,bool paused,bool warning,bool fade,bool wheel,bool phone){
        return control && camera && !paused && !warning && !fade && !wheel && !phone;
    }
    internal static int StoreView(bool playable,bool scene,uint elapsed){
        var plan=new ScenePlan(scene ? TaskKind.Stationary : TaskKind.None,playable,playable,playable,elapsed);
        return !playable ? Off : plan.LockWalk ? CaseScene : CaseButton;
    }
    internal bool Filming {get{return mode==Video || mode==ZoomOnly;}}
    // Use GTA's recenter operation only after a confirmed separation. The
    // actor, camera and skeleton all stay under their normal owners.
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrStoryOrigin1(int mode,[Out] float[] sample);
    readonly float[] originSample=new float[5];
    readonly Recovery recovery=new Recovery();
    int originProbe,originActor,originTrace,originRows,originStage;
    Vector3 originPrevious;
    bool originAvailable=true,originLive;
    internal sealed class Recovery {
        int since,last,settle,good;
        bool bad,reset,healthy,entered,inScene;
        public void NewActor(){Leave();reset=inScene=false;}
        public void Scene(bool active){
            if(active!=inScene){Leave();reset=false;inScene=active;}
        }
        public bool Pending {get;private set;}
        public void Leave(){Pending=bad=healthy=entered=false;}
        public void Delivered(int now){reset=true;Pending=bad=healthy=false;}
        public bool Observe(int now,bool store,float xr,float radius,float elevation,float hip,float feet,
                            float raw=0,float correction=0){
            // A recenter while GTA owns the scene fights the synchronized task.
            if(inScene)return false;
            if(!entered || unchecked((uint)(now-last))>250){
                entered=true;settle=now;Pending=bad=healthy=false;
            }
            last=now;
            bool transition=unchecked((uint)(now-settle))<5000;
            // Physical leaning already explains up to xr metres of displacement.
            // Ignore normal gait, a bent leg, and ordinary tracking height changes.
            bool lateral=radius>xr+.45f && hip>.64f &&
                ((store || transition) ? radius>.78f : radius>1.25f) &&
                (feet>-.76f || radius>1.8f);
            if(store && radius>.55f && radius>xr+.32f && hip>.55f && feet>-.80f)lateral=true;
            // The corrected view may hide a residual in the host origin.
            // Wait for handback, then use both the measured offset and the raw view.
            if(store && correction>.32f && raw>xr+.22f && raw>.38f)lateral=true;
            bool vertical=elevation>3.0f || elevation< -1.8f;
            // A stale tracking origin on return from standby can itself be
            // metres away. Require additional skeleton evidence for that case.
            bool stale=transition && xr>=1.2f && xr<50f &&
                (vertical || (radius>2.25f && hip>1.6f && feet>-.65f));
            bool separated=stale || (xr>=0 && xr<1.2f && (lateral || vertical));
            if(!separated){
                bad=Pending=false;
                if(radius<xr+.45f && Math.Abs(elevation-.65f)<1.0f){
                    if(!healthy)good=now;
                    healthy=true;
                    if(unchecked((uint)(now-good))>=450)reset=false;
                }else healthy=false;
                return false;
            }
            healthy=false;
            // No recurring timer. One attempt per incident until the pose recovers.
            if(reset || unchecked((uint)(now-settle))<180)return false;
            if(!bad){bad=true;since=now;}
            Pending=unchecked((uint)(now-since))>=(vertical ? 350u : 250u);
            return Pending;
        }
    }
    internal void ClearOrigin(){
        if(originLive && originAvailable)GtavxrStoryOrigin1(0,originSample);
        originLive=false;originStage=0;recovery.Leave();
    }
    internal void OriginTick(int now,string dir){
        if(!originAvailable || unchecked((uint)(now-originProbe))<(walkLocked ? 120u : 60u))return;
        originProbe=now;
        Ped p=Game.Player.Character;
        if(p==null || !p.Exists() || !p.IsAlive || !p.IsHuman || (!NativeFeet && !p.IsOnFoot) || Filming ||
           GtavxrPsvr2Crouch.NativeScopeView || (store && NativeFeet ? !storeReady : Interrupted()) || p.IsRagdoll || p.IsGettingUp ||
           !Function.Call<bool>(Hash.IS_GAMEPLAY_CAM_RENDERING) ||
           !Function.Call<bool>(Hash.IS_PLAYER_CONTROL_ON,Game.Player.Handle) ||
           Function.Call<bool>(Hash.IS_PED_FALLING,p) || Function.Call<bool>(Hash.IS_PED_CLIMBING,p) ||
           Function.Call<bool>(Hash.IS_PED_JUMPING,p) || Function.Call<bool>(Hash.IS_PED_SWIMMING,p) ||
           Function.Call<bool>(Hash.IS_ENTITY_ATTACHED,p) || Function.Call<bool>(Hash.IS_PED_IN_ANY_VEHICLE,p,true) ||
           Function.Call<bool>(Hash.IS_PED_RUNNING_MOBILE_PHONE_TASK,p) || GtavxrPsvr2Crouch.NativeWeaponWheelOpen()){
            if(NativeFeet && originLive)Trace(dir,"origin suspended ready="+storeReady+" scene="+walkLocked);
            ClearOrigin();return;
        }
        Vector3 actor=p.Position;
        // Some scripts relocate the same character without a fade or a control change.
        if(p.Handle!=originActor || (originLive && (actor-originPrevious).LengthSquared()>4f)){
            ClearOrigin();recovery.NewActor();recovery.Scene(sceneActive);originActor=p.Handle;
        }
        originPrevious=actor;
        int result;
        try{result=GtavxrStoryOrigin1(1,originSample);}
        catch(EntryPointNotFoundException){originAvailable=false;return;}
        originLive=true;
        if(result==0){
            if(NativeFeet && unchecked((uint)(now-originTrace))>=1000){
                originTrace=now;Trace(dir,"origin awaiting tracking scene="+walkLocked);
            }
            recovery.Leave();return;
        }
        bool first=originStage==0;
        originStage=1;
        Vector3 eye=new Vector3(originSample[0],originSample[1],originSample[2]);
        Vector3 delta=eye-actor;
        float radius=(float)Math.Sqrt(delta.X*delta.X+delta.Y*delta.Y);
        float hip=0,feet=-1;
        if(radius>.7f || NativeFeet || anchored || Math.Abs(delta.Z) > 1.8f){
            Vector3 pelvis=LocalBone(p,11816);
            hip=(float)Math.Sqrt(pelvis.X*pelvis.X+pelvis.Y*pelvis.Y);
            feet=(LocalBone(p,14201).Z+LocalBone(p,52301).Z)*.5f;
        }
        bool before=recovery.Pending;
        if(result==2)recovery.Delivered(now);
        bool request=recovery.Observe(now,NativeFeet || anchored,originSample[3],radius,delta.Z,hip,feet,
            cabinetAdjusted ? cabinetSample[0] : 0,cabinetAdjusted ? cabinetSample[2] : 0);
        if(request || before){
            int ack=GtavxrStoryOrigin1(request ? 2 : 3,originSample);
            if(ack==2){result=2;recovery.Delivered(now);request=false;}
        }
        if(originRows<360 && (first || before!=request || result==2 ||
            ((NativeFeet || radius>.7f || Math.Abs(delta.Z)>1.8f) && unchecked((uint)(now-originTrace))>=500))){
            originTrace=now;originRows++;
            Trace(dir,"origin actor="+originActor+" handback="+first+" pos="+actor+" eyes="+eye+" real_m="+originSample[3]+
                " horizontal_m="+radius+" eye_height="+delta.Z+" hip_m="+hip+" feet_z="+feet+
                " age="+originSample[4]+" request="+request+" gesture="+(result==2)+" scene="+walkLocked+CabinetTrace());
        }
    }
    internal static bool InsideStore(Vector3 p){
        // Includes both sides of all 20 cases, excludes roof and tunnels.
        return p.X>=-631 && p.X<=-615 && p.Y>=-242 && p.Y<=-224 && p.Z>=36 && p.Z<=40;
    }
    internal static bool Terrace(Vector3 p){
        return Math.Abs(p.X+33.47f)<4 && Math.Abs(p.Y-318.60f)<4 && Math.Abs(p.Z-112.7f)<2;
    }
    internal static bool FilmView(bool blocked,bool control,bool hidden,bool help,bool terrace,
                                  bool vehicle,bool scripted,bool effect,bool atLens){
        return !blocked && !control && (help || atLens || (hidden && effect && (terrace || (vehicle && scripted))));
    }
    internal static int Axis(int i,bool swapped){return i==2 ? 39 : (swapped ? 218 : 220)+i;}
    internal static bool RetryView(bool video,bool gameplay,bool interpolating,int attempts,uint elapsed){
        return video && gameplay && !interpolating && attempts<2 && (attempts==0 || elapsed>=500);
    }
    internal static int CaseAction(bool keyboard,bool context,bool nativeEdge,bool other){
        return keyboard ? (context || other ? 0 : 51) : (nativeEdge ? 0 : 225);
    }
    internal bool Tap(bool ready,bool down,bool bridgeTap,bool actionSeen,int now){
        if(!ready){previousB=buttonReady=previousNative=pending=false;return false;}
        bool pressed=buttonReady && ((down && !previousB) || bridgeTap);
        bool seen=actionSeen || previousNative;
        previousNative=actionSeen;
        previousB=down;
        if(!down)buttonReady=true;
        if(seen)pending=false;
        else if(pressed && !pending){pending=true;pendingAt=now;}
        if(!pending || unchecked((uint)(now-pendingAt))<24)return false;
        pending=false;
        return unchecked((uint)(now-pendingAt))<=120;
    }
    static bool Help(string label){
        Function.Call(Hash.BEGIN_TEXT_COMMAND_IS_THIS_HELP_MESSAGE_BEING_DISPLAYED,label);
        return Function.Call<bool>(Hash.END_TEXT_COMMAND_IS_THIS_HELP_MESSAGE_BEING_DISPLAYED,0);
    }
    static bool Running(uint hash){
        return Function.Call<int>(Hash.GET_NUMBER_OF_THREADS_RUNNING_THE_SCRIPT_WITH_THIS_HASH,hash)>0;
    }
    static bool Interrupted(){
        return Game.IsPaused || Function.Call<bool>(Hash.IS_PAUSE_MENU_ACTIVE) ||
            Function.Call<bool>(Hash.IS_WARNING_MESSAGE_ACTIVE) || Function.Call<bool>(Hash.IS_CUTSCENE_PLAYING) ||
            Function.Call<bool>(Hash.IS_PLAYER_SWITCH_IN_PROGRESS) || !Function.Call<bool>(Hash.IS_SCREEN_FADED_IN);
    }
    static bool Blocked(){
        return Game.IsPaused || Function.Call<bool>(Hash.IS_PAUSE_MENU_ACTIVE) ||
            Function.Call<bool>(Hash.IS_WARNING_MESSAGE_ACTIVE) || Function.Call<bool>(Hash.IS_CUTSCENE_ACTIVE) ||
            Function.Call<bool>(Hash.IS_PLAYER_SWITCH_IN_PROGRESS) || !Function.Call<bool>(Hash.IS_SCREEN_FADED_IN);
    }
    int Sample(int view){
        if(!bridge)return 0;
        try{return GtavxrMissionCamera1(view,axes);}
        catch(EntryPointNotFoundException){bridge=false;return 0;}
    }
    void ClearButton(){Tap(false,false,false,false,0);}
    internal void Stop(){
        ClearOrigin();
        if(Filming)PublishLens(null);
        if(mode!=Off)Sample(Off);
        recovery.Scene(false);
        if(mode==CaseButton)PublishCabinet(0,Vector3.Zero);
        PublishScene(0,Vector3.Zero);
        group=null;animation=null;selector.Cancel();tutorial.Select(0,false,0);
        FlushTrace();clipActive=false;
        storeReady=walkLocked=sceneActive=watchClip=false;
        mode=Off;NativeFeet=reportedMotion=photoZoom=false;renderAttempts=0;ClearButton();
    }
    readonly StringBuilder traceBuffer=new StringBuilder();
    string tracePath;
    void FlushTrace(){
        if(traceBuffer.Length==0)return;
        try{File.AppendAllText(tracePath,traceBuffer.ToString());}
        catch(IOException){}catch(UnauthorizedAccessException){}
        traceBuffer.Clear();
    }
    void Trace(string dir,string message){
        if(!String.IsNullOrEmpty(dir) && traceCount<480){
            traceCount++;
            tracePath=Path.Combine(dir,"story-interactions.log");
            traceBuffer.Append(Game.GameTime).Append(' ').AppendLine(message);
        }
        // One write at handback instead of opening the log during every smash sample.
        if(!walkLocked)FlushTrace();
    }
    string EyeSample(){
        if(!eyeReader)return "";
        int age;
        try{age=GtavxrStoryView1(eyes);}
        catch(EntryPointNotFoundException){eyeReader=false;return "";}
        return age<=0 ? "" : " eye_age_ms="+(age-1)+" eye="+new Vector3(eyes[3],eyes[4],eyes[5]);
    }
    static Vector3 LocalBone(Ped p,int id){
        Vector3 pos=Function.Call<Vector3>(Hash.GET_PED_BONE_COORDS,p,id,0f,0f,0f);
        return Function.Call<Vector3>(Hash.GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS,p,pos.X,pos.Y,pos.Z);
    }
    static bool Pressed(int group,int action){
        return Function.Call<bool>(Hash.IS_DISABLED_CONTROL_PRESSED,group,action) ||
               Function.Call<bool>(Hash.IS_CONTROL_PRESSED,group,action);
    }
    void CaseTick(Ped p,int now,int input,bool ready,bool trace,string dir){
        bool nativeEdge=Function.Call<bool>(Hash.IS_DISABLED_CONTROL_JUST_PRESSED,0,225);
        bool context=Function.Call<bool>(Hash.IS_CONTROL_JUST_PRESSED,0,51);
        bool key=Function.Call<bool>(Hash.IS_USING_KEYBOARD_AND_MOUSE,0);
        bool down=Pressed(2,202) || Pressed(0,140) || Pressed(0,225);
        bool edge=ready && down && !previousB;
        bool tap=Tap(ready && (input&1)!=0,down,(input&2)!=0,key ? context : nativeEdge,now);
        int action=tap ? CaseAction(key,context,nativeEdge,Pressed(0,25)) : 0;
        bool sent=action!=0 && Function.Call<bool>(Hash.SET_CONTROL_VALUE_NEXT_FRAME,0,action,1f);
        if(!walkLocked && (nativeEdge || context || sent)){watchClip=true;clipStart=now;}
        if(trace || edge || tap || nativeEdge || (input&2)!=0){
            Trace(dir,"store ready="+ready+" control="+Function.Call<bool>(Hash.IS_PLAYER_CONTROL_ON,Game.Player.Handle)+
                " gameplay="+Function.Call<bool>(Hash.IS_GAMEPLAY_CAM_RENDERING)+" blocked="+Blocked()+
                " paused="+(Game.IsPaused || Function.Call<bool>(Hash.IS_PAUSE_MENU_ACTIVE))+
                " warning="+Function.Call<bool>(Hash.IS_WARNING_MESSAGE_ACTIVE)+" cut="+Function.Call<bool>(Hash.IS_CUTSCENE_ACTIVE)+
                " fadingOut="+(Function.Call<bool>(Hash.IS_SCREEN_FADED_OUT) || Function.Call<bool>(Hash.IS_SCREEN_FADING_OUT))+
                " wheel="+GtavxrPsvr2Crouch.NativeWeaponWheelOpen()+" phone="+Function.Call<bool>(Hash.IS_PED_RUNNING_MOBILE_PHONE_TASK,p)+
                " attached="+Function.Call<bool>(Hash.IS_ENTITY_ATTACHED,p)+" foot="+p.IsOnFoot+
                " switch="+Function.Call<bool>(Hash.IS_PLAYER_SWITCH_IN_PROGRESS)+" fadedIn="+Function.Call<bool>(Hash.IS_SCREEN_FADED_IN)+
                " playable="+storeReady+" scene="+walkLocked+CabinetTrace()+" walkFiltered="+(walkLocked && (input&1)!=0)+
                " moveX="+axes[0]+" moveY="+axes[1]+" xr="+input+" b="+down+" native225="+nativeEdge+
                " context="+context+" keyboard="+key+" fallback="+action+" sent="+sent+
                " pos="+p.Position+" pelvis="+LocalBone(p,11816)+" left="+LocalBone(p,14201)+
                " right="+LocalBone(p,52301)+EyeSample());
        }
    }
    // The casing script uses group 2, like Paparazzo's video camera. The
    // helicopter reads exclusive group 0 axes. Snapmatic keeps native look.
    internal enum LensKind { None, Video, Glasses, Snapmatic, Helicopter }
    internal static int PadGroup(LensKind kind){
        return kind==LensKind.Snapmatic || kind==LensKind.Helicopter ? 0 : 2;
    }
    internal static int PadAxis(LensKind kind,int index,bool swapped){
        if(kind==LensKind.None || index<0 || index>2)return -1;
        if(index==2)return 39;
        if(kind==LensKind.Snapmatic)return -1;
        if(kind==LensKind.Helicopter)return 327+index;
        return Axis(index,kind==LensKind.Video && swapped);
    }
    internal static bool GlassesActive(bool blocked,bool vehicle,bool opening,bool help,
                                       bool control,bool hidden,bool effect,bool restricted,bool nearby){
        if(blocked || vehicle || opening)return false;
        return (help && (!control || restricted)) ||
            (!control && hidden && effect && restricted && nearby);
    }
    internal static bool PhonePreview(bool blocked,bool vehicle,bool call,bool editor,bool phone,bool preview,bool enabled){
        return !blocked && !vehicle && !call && !editor && phone && preview && enabled;
    }
    internal static bool HeliPreview(bool blocked,bool scripted,bool helicopter,bool passenger,bool scanning){
        return !blocked && scripted && helicopter && passenger && scanning;
    }
    int SendAxes(LensKind kind,int input){
        if((input&1)==0)return 0;
        bool swapped=kind==LensKind.Video && Function.Call<bool>(Hash.IS_SNIPER_INVERTED);
        int sent=0,pad=PadGroup(kind);
        for(int i=0;i<3;i++){
            int action=PadAxis(kind,i,swapped);
            if(action<0 || axes[i]==0)continue;
            // The helicopter deliberately reads disabled controls. Snapmatic
            // disables zoom during editing, which must remain a native action.
            if(pad==2 && !Function.Call<bool>(Hash.IS_CONTROL_ENABLED,pad,action))
                Function.Call(Hash.ENABLE_CONTROL_ACTION,pad,action,true);
            if(Function.Call<bool>(Hash.SET_CONTROL_VALUE_NEXT_FRAME,pad,action,axes[i]))sent|=1<<i;
        }
        return sent;
    }
    bool LensPose(Vector3 pos,Vector3 rotation,float fov){
        lensValues[0]=pos.X;lensValues[1]=pos.Y;lensValues[2]=pos.Z;
        lensValues[3]=rotation.X;lensValues[4]=rotation.Y;lensValues[5]=rotation.Z;
        lensValues[6]=fov;
        return PublishLens(lensValues);
    }
    int photoCheck,photoLog;
    bool photoZoom;
    void PhotoTick(Ped p,int now,string dir,LensKind kind){
        bool was=Filming;
        if(!was && unchecked((uint)(now-photoCheck))<50)return;
        photoCheck=now;
        bool phone=kind==LensKind.Snapmatic;
        bool blocked=Interrupted() || GtavxrPsvr2Crouch.NativeScopeView;
        bool vehicle=Function.Call<bool>(Hash.IS_PED_IN_ANY_VEHICLE,p,true);
        int cam=phone || blocked ? -1 : Function.Call<int>(Hash.GET_RENDERING_CAM);
        bool valid=cam>0 && Function.Call<bool>(Hash.DOES_CAM_EXIST,cam);
        bool blend=valid && Function.Call<bool>(Hash.IS_CAM_INTERPOLATING,cam);
        bool scripted=valid && Function.Call<bool>(Hash.IS_CAM_RENDERING,cam);
        blocked|=blend;
        Vector3 pos=scripted ? Function.Call<Vector3>(Hash.GET_CAM_COORD,cam) : Vector3.Zero;
        bool active=false;
        if(!blocked && kind==LensKind.Glasses && !vehicle){
            bool open=Help("HELP2");
            bool help=!open && (Help("HELP1") || Help("HELP1_KM"));
            bool control=Function.Call<bool>(Hash.IS_PLAYER_CONTROL_ON,Game.Player.Handle);
            bool restricted=!Function.Call<bool>(Hash.IS_CONTROL_ENABLED,0,22) &&
                !Function.Call<bool>(Hash.IS_CONTROL_ENABLED,0,37) && !Function.Call<bool>(Hash.IS_CONTROL_ENABLED,0,44);
            active=GlassesActive(blocked,vehicle,open,help,control,
                !Function.Call<bool>(Hash.IS_ENTITY_VISIBLE,p),Function.Call<int>(Hash.GET_TIMECYCLE_MODIFIER_INDEX)>=0,
                restricted,scripted && (pos-p.Position).LengthSquared()<2.25f);
            // A VR view takeover sometimes clears the scripted camera handle.
            // Only retry while the glasses help confirms that GTA opened it.
            if(help && RetryView(active && !scripted,Function.Call<bool>(Hash.IS_GAMEPLAY_CAM_RENDERING),
                                blend,renderAttempts,unchecked((uint)(now-lastRequest)))){
                Function.Call(Hash.RENDER_SCRIPT_CAMS,true,false,0,true,false,0);
                renderAttempts++;lastRequest=now;
            }
        }else if(!blocked && phone && !vehicle){
            bool preview=Function.Call<bool>(Hash.IS_FIRST_PERSON_AIM_CAM_ACTIVE) ||
                Function.Call<bool>(Hash.IS_RADAR_HIDDEN);
            active=PhonePreview(blocked,vehicle,Function.Call<bool>(Hash.IS_MOBILE_PHONE_CALL_ONGOING),
                Function.Call<bool>(Hash.PHONEPHOTOEDITOR_IS_ACTIVE),
                Function.Call<bool>(Hash.IS_PED_RUNNING_MOBILE_PHONE_TASK,p),preview,
                Function.Call<bool>(Hash.IS_CONTROL_ENABLED,0,39));
        }else if(!blocked && kind==LensKind.Helicopter && scripted && vehicle){
            int heli=Function.Call<int>(Hash.GET_VEHICLE_PED_IS_IN,p,false);
            active=HeliPreview(blocked,scripted,Function.Call<bool>(Hash.IS_PED_IN_ANY_HELI,p),
                heli!=0 && Function.Call<int>(Hash.GET_PED_IN_VEHICLE_SEAT,heli,-1,false)!=p.Handle,
                Function.Call<bool>(Hash.IS_AUDIO_SCENE_ACTIVE,"CAR_2_HELI_FILTERING"));
        }
        if(!active){
            if(was){
                PublishLens(null);Sample(Off);mode=Off;photoZoom=false;renderAttempts=0;
                Trace(dir,"camera="+kind+" released actor="+p.Handle);
            }
            return;
        }
        if(!was)ClearOrigin();
        // Sample(Video) leaves A and RT alone. The host already opens the
        // glasses and operates the shutter. Never inject a second press.
        mode=phone ? ZoomOnly : Video;
        int input=Sample(mode);
        int sent=SendAxes(kind,input);
        bool published=false;
        float fov=0;
        if(scripted || phone){
            if(phone)pos=Function.Call<Vector3>(Hash.GET_FINAL_RENDERED_CAM_COORD);
            Vector3 rot=phone ? Function.Call<Vector3>(Hash.GET_FINAL_RENDERED_CAM_ROT,2) :
                Function.Call<Vector3>(Hash.GET_CAM_ROT,cam,2);
            fov=phone ? Function.Call<float>(Hash.GET_FINAL_RENDERED_CAM_FOV) : Function.Call<float>(Hash.GET_CAM_FOV,cam);
            published=LensPose(pos,rot,fov);
        }else PublishLens(null);
        bool zoom=(input&1)!=0 && axes[2]!=0;
        if(!was || zoom!=photoZoom || unchecked((uint)(now-photoLog))>=(zoom ? 300u : 1500u)){
            photoLog=now;photoZoom=zoom;
            int pad=PadGroup(kind);
            Trace(dir,"camera="+kind+" actor="+p.Handle+" cam="+cam+" lensSent="+published+
                " xr="+input+" zoom="+axes[2]+" group="+pad+" sent="+sent+
                " padZoom="+Function.Call<float>(kind==LensKind.Helicopter ? Hash.GET_DISABLED_CONTROL_NORMAL :
                    Hash.GET_CONTROL_NORMAL,pad,39)+" fov="+fov+" finalFov="+Function.Call<float>(Hash.GET_FINAL_RENDERED_CAM_FOV));
        }
    }
    void FilmTick(Ped p,int now,bool blocked,bool control,bool trace,string dir){
        int cam=Function.Call<int>(Hash.GET_RENDERING_CAM);
        bool valid=cam>0 && Function.Call<bool>(Hash.DOES_CAM_EXIST,cam);
        bool moving=valid && Function.Call<bool>(Hash.IS_CAM_INTERPOLATING,cam);
        bool scripted=valid && Function.Call<bool>(Hash.IS_CAM_RENDERING,cam);
        bool gameplay=Function.Call<bool>(Hash.IS_GAMEPLAY_CAM_RENDERING);
        Vector3 lens=valid ? Function.Call<Vector3>(Hash.GET_CAM_COORD,cam) : new Vector3();
        bool atLens=valid && (lens-new Vector3(-33.4707f,318.6031f,113.3355f)).LengthSquared()<.09f;
        bool hidden=!Function.Call<bool>(Hash.IS_ENTITY_VISIBLE,p);
        bool effect=Function.Call<int>(Hash.GET_TIMECYCLE_MODIFIER_INDEX)>=0;
        bool help=!blocked && !control && (Help("PAP2_HELP1") || Help("PAP2_HELP2") || Help("PAP2_HELP3"));
        bool active=FilmView(blocked || moving,control,hidden,help,Terrace(p.Position),
            Function.Call<bool>(Hash.IS_PED_IN_ANY_VEHICLE,p,false),scripted,effect,atLens);
        // The script hides the actor and owns an active camera before it shows
        // help. A VR gameplay-camera takeover can leave GET_RENDERING_CAM at -1.
        // Re-present the mission's own camera only, never create a competing cam.
        bool retry=RetryView(active,gameplay,moving,renderAttempts,unchecked((uint)(now-lastRequest)));
        if(retry){
            Function.Call(Hash.RENDER_SCRIPT_CAMS,true,false,0,true,false,0);
            renderAttempts++;lastRequest=now;
        }
        if(control)renderAttempts=0;
        bool changed=active!=Filming;
        int input=0,sent=0;
        bool published=false;
        Vector3 rotation=new Vector3();
        if(active){
            mode=Video;input=Sample(Video);
            // Use the same camera and rotation order as the mission. In the
            // ordinary headset path leveling removes pitch and XR supplies FOV.
            if(scripted){
                rotation=Function.Call<Vector3>(Hash.GET_CAM_ROT,cam,2);
                published=LensPose(lens,rotation,Function.Call<float>(Hash.GET_CAM_FOV,cam));
            }else PublishLens(null);
            sent=SendAxes(LensKind.Video,input);
        }else if(Filming){PublishLens(null);Sample(Off);mode=Off;}
        if(trace || changed || retry || (sent!=0 && !reportedMotion)){
            reportedMotion=active && (sent!=0 || reportedMotion);
            int start=Axis(0,Function.Call<bool>(Hash.IS_SNIPER_INVERTED));
            Vector3 pad=new Vector3(Function.Call<float>(Hash.GET_CONTROL_UNBOUND_NORMAL,2,start),
                Function.Call<float>(Hash.GET_CONTROL_UNBOUND_NORMAL,2,start+1),
                Function.Call<float>(Hash.GET_CONTROL_UNBOUND_NORMAL,2,39));
            Trace(dir,"video active="+active+" control="+control+" hidden="+hidden+" help="+help+
                " effect="+effect+" cam="+cam+" scripted="+scripted+" gameplay="+gameplay+" blend="+moving+
                " request="+retry+" lensSent="+published+" rotation="+rotation+" xr="+input+" axes="+new Vector3(axes[0],axes[1],axes[2])+
                " sent="+sent+" pad="+pad+" pos="+p.Position+" lens="+lens+" final="+Function.Call<Vector3>(Hash.GET_FINAL_RENDERED_CAM_COORD)+
                " fov="+Function.Call<float>(Hash.GET_FINAL_RENDERED_CAM_FOV)+EyeSample());
        }
    }
    internal void Tick(int now,string dir){
        ProbeMission(now,dir);
        if(mission==null)return;
        Ped p=Game.Player.Character;
        if(p==null || !p.Exists() || !p.IsAlive){Stop();priorPed=0;return;}
        if(priorPed!=p.Handle){
            Stop();priorPed=p.Handle;recovery.NewActor();
            Trace(dir,"mission="+Script+" actor="+priorPed+" model="+p.Model.Hash.ToString("X8")+" pos="+p.Position);
        }
        if(mission==phoneCamera || Script=="jewelry_setup1" || Script=="carsteal2"){
            PhotoTick(p,now,dir,mission==phoneCamera ? LensKind.Snapmatic :
                Script=="jewelry_setup1" ? LensKind.Glasses : LensKind.Helicopter);
            return;
        }
        if(!store && !film){
            if(mission.Groups.Length!=0)TaskTick(p,now,dir);
            return;
        }
        bool trace=unchecked((uint)(now-lastTrace))>=1000;
        if(trace)lastTrace=now;
        if(store){
            Vector3 position=p.Position;
            bool inside=InsideStore(position) && !Function.Call<bool>(Hash.IS_PED_IN_ANY_VEHICLE,p,false);
            if(!inside){if(mode==CaseButton){Stop();Trace(dir,"store exit");}return;}
            // In the showroom the broad cinematic guard stayed set even for
            // ordinary walking. Require live gameplay and check actual UI/fades.
            storeReady=ShowroomPlayable(Function.Call<bool>(Hash.IS_PLAYER_CONTROL_ON,Game.Player.Handle),
                Function.Call<bool>(Hash.IS_GAMEPLAY_CAM_RENDERING),Game.IsPaused || Function.Call<bool>(Hash.IS_PAUSE_MENU_ACTIVE),
                Function.Call<bool>(Hash.IS_WARNING_MESSAGE_ACTIVE),
                Function.Call<bool>(Hash.IS_SCREEN_FADED_OUT) || Function.Call<bool>(Hash.IS_SCREEN_FADING_OUT),
                GtavxrPsvr2Crouch.NativeWeaponWheelOpen(),Function.Call<bool>(Hash.IS_PED_RUNNING_MOBILE_PHONE_TASK,p));
            bool enter=mode!=CaseButton;
            mode=CaseButton;
            bool active=Cabinet(p,now);
            if(active && !sceneActive)sceneStart=now;
            if(!active && sceneActive)watchClip=false;
            int view=StoreView(storeReady,active,unchecked((uint)(now-sceneStart)));
            bool changed=SetScene(active,view==CaseScene,true);
            PublishCabinet(view==CaseScene ? 2 : view==CaseButton ? 1 : 0,position);
            CaseTick(p,now,Sample(view),view==CaseButton,trace || enter || changed,dir);
        }else FilmTick(p,now,Blocked(),Game.Player.CanControlCharacter,trace,dir);
    }
}

// GTA's standard pad gait needs repeated sprint presses. Pulse the gameplay
// action on the game tick so each release is observable, including at low FPS.
// While the player is stuck walking into geometry, briefly let GTA use its
// native approach heading and speed. Never create tasks or move the ped.
internal sealed class ClimbApproach
{
    internal const int Report=1024, NativeHeading=2048, Forward=128;
    int actor, start, last, until;
    Vector3 origin;
    bool waiting, assist;
    internal bool Update(int ped,int now,bool forward,Vector3 position,bool ladder){
        if(ped==0 || ped!=actor || unchecked((uint)(now-last))>200 || !forward || ladder){
            actor=ped;last=now;waiting=assist=false;
            return ped!=0 && ladder;
        }
        last=now;
        var delta=position-origin;
        if(assist && unchecked(until-now)>0 && delta.LengthSquared()<.25f*.25f)return true;
        if(!waiting || delta.LengthSquared()>.06f*.06f){
            assist=false;waiting=true;start=now;origin=position;return false;
        }
        if(unchecked((uint)(now-start))<300)return false;
        if(!assist){assist=true;until=unchecked(now+650);}
        return true;
    }
}

internal sealed class StickSprint
{
    bool active,pressed;
    int changed;
    internal bool Down(bool requested,int now){
        if(!requested){active=pressed=false;return false;}
        if(!active || unchecked((uint)(now-changed)) >= (pressed ? 100u : 65u)){
            pressed=!active || !pressed;
            active=true;changed=now;
        }
        return pressed;
    }
}

// Probe once after native draw has had time to finish, and once more only if
// an equip was requested. A new draw, vehicle, ped or selection starts fresh.
// Follow the native HUD's weapon within the active sector. The player may
// cycle that sector several times without moving the stick into another one.
internal sealed class WheelChoice {
    internal int Slot {get;private set;}
    internal uint Highlight {get;private set;}
    internal uint Top {get{return desired;}}
    internal bool Active {get;private set;}
    int actor,vehicle,last,release;
    uint entry,first,previous,desired;
    bool changed,released,driverDrawn;
    internal WheelChoice(){Reset();}
    internal void Reset(){Active=changed=released=false;Slot=-1;Highlight=first=previous=desired=0;}
    internal void Observe(int now,int ped,int car,uint selected,int slot,uint highlight,uint top,bool drawn=false){
        if(!Active || released || actor!=ped || vehicle!=car || unchecked((uint)(now-last))>350){
            Reset();Active=true;actor=ped;vehicle=car;entry=selected;driverDrawn=drawn;
        }
        last=now;
        if(slot!=Slot || slot<0 || highlight==0 || top==0){
            Slot=highlight!=0 && top!=0 ? slot : -1;
            first=desired=top;previous=0;changed=false;
        }else if(top!=desired){
            previous=desired;desired=top;changed=true;
        }
        Highlight=highlight;
    }
    internal uint Release(int now,int ped,int car,uint selected){
        if(!Active)return 0;
        bool commit=vehicle==0 ? changed : driverDrawn && Slot>=0 && desired!=0 && (changed || desired!=entry);
        if(!commit || actor!=ped || vehicle!=car || unchecked((uint)(now-last))>350){
            Reset();return 0;
        }
        if(!released){released=true;release=now;return 0;}
        if(unchecked((uint)(now-release))<100)return 0;
        uint result=selected==entry || selected==first || selected==previous || selected==desired ? desired : 0;
        Reset();return result;
    }
}

internal sealed class DriverSeatContinuity {
    int actor,vehicle,confirmed;
    internal void Reset(){actor=vehicle=0;}
    // 0 unknown, 1 driver, 2 passenger. Only a recent positive native driver
    // observation can be bridged by the player's independent attached seat.
    internal int Observe(int now,int ped,int car,int owner,int attached){
        if(owner==ped && ped!=0 && car!=0){actor=ped;vehicle=car;confirmed=now;return 1;}
        if(owner==0 && attached==(int)VehicleSeat.Driver && ped==actor && car==vehicle &&
           car!=0 && unchecked((uint)(now-confirmed))<=450)return 1;
        Reset();
        return owner!=0 || attached>=0 ? 2 : 0;
    }
}

internal sealed class CarDrawCheck
{
    int phase,started;
    public void Reset(){phase=0;}
    public void Recheck(int now){phase=2;started=now;}
    public bool HoldAim(int now){return phase==2 && unchecked((uint)(now-started))<200;}
    public static bool Matches(uint selected,uint current,bool clip,bool visible){
        return selected==current && clip && visible;
    }
    public static bool ModelMatches(uint actual,uint expected){
        if(expected==0 || actual==0)return false;
        if(actual==expected)return true;
        // GTA may expose the "_hi" drawable. Extend the game's Jenkins name
        // hash with that suffix without needing a list of all supported models.
        unchecked{
            uint h=expected*0x3fff8001u;
            h^=h>>11 ^ h>>22;
            h*=0x38e38e39u;
            foreach(char c in "_hi"){h+=c;h+=h<<10;h^=h>>6;}
            h+=h<<3;h^=h>>11;h+=h<<15;
            return actual==h;
        }
    }
    public int Poll(int now){
        if(phase==0){phase=1;started=now;return 0;}
        if(phase==3 || unchecked((uint)(now-started))<600)return 0;
        int result=phase;phase=3;return result;
    }
}

internal sealed class DriverShotTrigger
{
    internal static bool DriveControl(float y,VehicleType type,out Control control,out float amount)
    {
        switch(type){
            case VehicleType.Bicycle:
                control=y>=0 ? Control.VehiclePushbikePedal : Control.VehiclePushbikeRearBrake;break;
            case VehicleType.Plane: case VehicleType.Helicopter: case VehicleType.Blimp: case VehicleType.Autogyro:
                control=y>=0 ? Control.VehicleFlyThrottleUp : Control.VehicleFlyThrottleDown;break;
            case VehicleType.Submarine:
                control=y>=0 ? Control.VehicleSubThrottleUp : Control.VehicleSubThrottleDown;break;
            default:
                control=y>=0 ? Control.VehicleAccelerate : Control.VehicleBrake;break;
        }
        amount=(Math.Abs(y)-.12f)/.88f;
        return Math.Abs(y)<=1f && amount>0f;
    }

    internal static bool BarrelAxis(Vector3 root,Vector3 x,Vector3 muzzle,out Vector3 axis)
    {
        axis=x-root;
        float length=axis.LengthSquared();
        if(!(length>.8f && length<1.2f && (muzzle-root).LengthSquared()<9f))return false;
        axis=axis.Normalized;
        return true;
    }
    int owner,last;
    uint weapon;
    bool armed,fired;
    internal void Reset(){owner=0; armed=false; fired=false;}
    internal bool Update(int vehicle,uint selected,int input,bool ready,int now,int interval)
    {
        if(owner!=vehicle || weapon!=selected || !ready || (input&32)!=0){
            Reset(); owner=vehicle; weapon=selected;
            if(!ready || (input&32)!=0)return false;
        }
        if((input&2)==0){armed=true; return false;}
        if(!armed || (fired && unchecked((uint)(now-last))<(uint)interval))return false;
        last=now; fired=true; return true;
    }
}

internal sealed class VehicleShotCadence
{
    int lastRequest, emptySince;
    bool requested, empty, reloadRequested;
    internal void Reset(){requested=false;MagazineLoaded();}
    internal bool Due(int now,int interval){
        return !requested || unchecked((uint)(now-lastRequest))>=(uint)interval;
    }
    internal void RecordShotRequest(int now){lastRequest=now;requested=true;}
    internal void MagazineLoaded(){empty=false;reloadRequested=false;}

    // Give the game's normal reload time to start. Send at most one reload edge
    // per empty magazine, even when GTA does not report its drive-by reload task.
    internal bool NeedsReloadInput(int now,bool held,bool reloading){
        if(!empty){empty=true;emptySince=now;}
        if(reloading || !held || reloadRequested || unchecked((uint)(now-emptySince))<1200)return false;
        reloadRequested=true;
        return true;
    }
}

internal sealed class DrivingFireGuard
{
    const int Triggers = 3, RightTrigger = 2, Valid = 4, Driver = 8, Aim = 16, Chord = 32;
    int carriedTriggers;
    internal bool CheckOnFoot { get; private set; }

    internal bool ObserveFrame(int input)
    {
        bool valid = (input & Valid) != 0;
        bool driving = valid && (input & Driver) != 0;
        if(driving) carriedTriggers = input & Triggers;
        CheckOnFoot = valid && !driving && carriedTriggers != 0;
        return driving && ((input & Chord) != 0 || ((input & Aim) != 0 && (input & RightTrigger) == 0));
    }

    internal bool BlockOnFoot(int input)
    {
        int pressed = input & Triggers;
        carriedTriggers &= pressed;
        return carriedTriggers != 0 && (pressed & ~carriedTriggers) == 0;
    }

    internal static bool IsFirearm(WeaponGroup group)
    {
        switch (group)
        {
            case WeaponGroup.Pistol: case WeaponGroup.Stungun: case WeaponGroup.SMG:
            case WeaponGroup.AssaultRifle: case WeaponGroup.MG: case WeaponGroup.Shotgun:
            case WeaponGroup.Sniper: case WeaponGroup.Heavy: return true;
            default: return false;
        }
    }
}

// One requested ride. The two QPC columns bracket both the bar and skeleton reads
// so an XR latch that falls inside the sample can be excluded from the comparison.
internal sealed class RiderPoseTrace
{
    static readonly string[] names = {
        "pelvis", "chest", "head", "l_clavicle", "l_shoulder", "l_elbow", "l_wrist",
        "r_clavicle", "r_shoulder", "r_elbow", "r_wrist"
    };
    // SKEL_Pelvis, Spine3, Head, then Clavicle, UpperArm, Forearm, Hand on each side.
    static readonly int[] boneIds = {
        0x2E28, 0x60F2, 0x796E, 0xFCD9, 0xB1C5, 0xEEEB, 0x49D9,
        0x29D2, 0x9D4D, 0x6E5C, 0xDEAD
    };
    readonly int[] indices = new int[boneIds.Length];
    readonly string session, request, stereoRequest;
    readonly StringBuilder positions = new StringBuilder(512);
    readonly CultureInfo culture = CultureInfo.InvariantCulture;
    StreamWriter writer;
    int cachedPed, rows;
    uint cachedPedModel;
    bool requested, stereoRequested, perMount, finishedMount;
    [DllImport("gtavxr_native_openxr.dll", CallingConvention = CallingConvention.Cdecl)]
    static extern int GtavxrPsvr2RiderImagePending1(int vehicle);

    internal bool Enabled { get { return requested || stereoRequested || (perMount && !finishedMount) || writer != null; } }

    internal void ChangeMount()
    {
        Close();
        finishedMount = false;
        if (perMount) rows = 0;
    }

    internal RiderPoseTrace(string sessionDirectory)
    {
        session = sessionDirectory;
        string local = Environment.GetEnvironmentVariable("LOCALAPPDATA");
        if (String.IsNullOrEmpty(local) || String.IsNullOrEmpty(session)) return;
        request = Path.Combine(local, "GTAVXR-PSVR2", "capture-bike-rider-pose.once");
        requested = File.Exists(request);
        stereoRequest = Path.Combine(local, "GTAVXR-PSVR2", "capture-bike-rider-stereo.once");
        stereoRequested = File.Exists(stereoRequest);
        const string name = "capture-bike-rider-mounts.once";
        string pending = Path.Combine(local, "GTAVXR-PSVR2", name);
        string active = Path.Combine(session, name);
        try
        {
            if (File.Exists(pending) && !File.Exists(active)) File.Move(pending, active);
            perMount = File.Exists(active);
        }
        catch (IOException) { perMount = File.Exists(active); }
        catch (UnauthorizedAccessException) { perMount = false; }
    }

    void Open()
    {
        writer = new StreamWriter(new FileStream(Path.Combine(session, "bike-rider-pose.csv"),
            FileMode.Append, FileAccess.Write, FileShare.Read));
        if (writer.BaseStream.Length == 0)
        {
            writer.Write("qpc_start,qpc_end,vehicle,model,ped,ped_model");
            foreach (string name in new[] { "l_grip", "r_grip" })
                writer.Write(",{0}_x,{0}_y,{0}_z", name);
            foreach (string name in names) writer.Write(",{0}_x,{0}_y,{0}_z", name);
            foreach (string name in new[] { "world_origin", "world_right", "world_forward", "world_up" })
                writer.Write(",{0}_x,{0}_y,{0}_z", name);
            writer.WriteLine();
        }
    }

    void Add(float value)
    {
        positions.Append(',');
        if (!Single.IsNaN(value) && !Single.IsInfinity(value))
            positions.Append(value.ToString("F4", culture));
    }

    internal void Sample(int bike, uint model, int ped, float[] grips, long start)
    {
        try
        {
            int pending = perMount ? GtavxrPsvr2RiderImagePending1(bike) : 1;
            if (pending == 2) return;
            if (pending == 0)
            {
                finishedMount = true;
                Close();
                return;
            }
            if (writer == null) Open();
            uint pedModel = Function.Call<uint>(Hash.GET_ENTITY_MODEL, ped);
            if (ped != cachedPed || pedModel != cachedPedModel)
            {
                for (int i = 0; i < indices.Length; i++)
                    indices[i] = Function.Call<int>(Hash.GET_PED_BONE_INDEX, ped, boneIds[i]);
                cachedPed = ped;
                cachedPedModel = pedModel;
            }

            positions.Length = 0;
            foreach (float v in grips) Add(v);
            foreach (int index in indices)
            {
                if (index < 0) { positions.Append(",,,"); continue; }
                Vector3 world = Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE, ped, index);
                Vector3 v = Function.Call<Vector3>(Hash.GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS, bike, world.X, world.Y, world.Z);
                Add(v.X); Add(v.Y); Add(v.Z);
            }
            for (int i = 0; i < 4; i++)
            {
                Vector3 axis = Function.Call<Vector3>(Hash.GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS,
                    bike, i == 1 ? 1f : 0f, i == 2 ? 1f : 0f, i == 3 ? 1f : 0f);
                Add(axis.X); Add(axis.Y); Add(axis.Z);
            }
            long end = Stopwatch.GetTimestamp();
            writer.WriteLine(String.Format(culture, "{0},{1},{2},{3:X8},{4},{5:X8}{6}",
                start, end, bike, model, ped, pedModel, positions));
            rows++;
            if (rows == 1 || rows % 8 == 0) writer.Flush();
            if (requested)
            {
                requested = false;
                File.Delete(request);
            }
            if (rows >= 4500 || (stereoRequested && rows % 8 == 0 && !File.Exists(stereoRequest)))
            {
                stereoRequested = false;
                finishedMount = true;
                Close();
            }
        }
        catch (IOException) { requested = stereoRequested = perMount = false; Close(); }
        catch (UnauthorizedAccessException) { requested = stereoRequested = perMount = false; Close(); }
        catch (EntryPointNotFoundException) { perMount = false; Close(); }
    }

    internal void Close()
    {
        if (writer == null) return;
        try { writer.Dispose(); }
        catch (IOException) { }
        finally { writer = null; }
    }
}

// Keep the primary vehicle task active while GTA evaluates its seated animation and arm IK.
internal sealed class BikeBodyPose
{
    [DllImport("gtavxr_native_openxr.dll", CallingConvention = CallingConvention.Cdecl)]
    static extern int GtavxrPsvr2BikeBodyEye1(int bike, int measuring, [Out] float[] eye, out int revision, out int held);
    [DllImport("gtavxr_native_openxr.dll", CallingConvention = CallingConvention.Cdecl)]
    static extern int GtavxrBikeRidingClip1(uint bike, uint ped, int clip);

    // GTA blends the secondary upper-body task and solves the held arms in its animation update.
    // Clip ID 0 means the ordinary mounted animation passed the same parked measurement.
    static readonly string[] Clips={null,"sit_low","sit_fast","sit_balance_fwd"};
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrBikeSkinAnchor1(uint model,uint rider,int clip,[In,Out] int[] xyz);
    readonly int[] anchorMm=new int[3];
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrBikeCycleFit1(uint model,uint rider,int save,[In,Out] int[] angles);
    readonly int[] cycleAngles=new int[2];
    bool bicycle,restoreCycle;
    int failedGripMask=-1;
    Vector3 failedEye,failedFace;
    int savedAnchor=-1,anchorSince;
    bool storedAnchor,driveBy,resumeClip,temporaryAimFit,hasFitEye;
    int lastAimFitCheck;
    Vector3 fittedEye;
    readonly FixedViewRider skin=new FixedViewRider();
    enum Phase { Baseline, Loading, Trial, Riding, Finished }
    Phase phase;
    Ped ped;
    Vehicle bike;
    uint model,rider;
    int revision=-1,started,stableAt,clip,held,saved=-1,nextClip,checkedAt;
    bool available=true,requested,playing,verified;
    string dictionary;
    readonly float[] eye=new float[3];
    readonly Vector3[] targets=new Vector3[2];
    readonly Vector3[] wristBias=new Vector3[2];
    int lastTargetTick;
    readonly int[] knuckles=new int[2];
    int targetMask,contactSince,bothSince,head,neck,leftEye,rightEye;
    Vector3 sampleEye;
    float previousClearance;
    readonly string session;

    readonly Action<string> showMessage;
    bool manualRefit;
    internal BikeBodyPose(string sessionDirectory,Action<string> showMessage=null){session=sessionDirectory;this.showMessage=showMessage;}
    void RefitMessage(string message){if(manualRefit && showMessage!=null)showMessage(message);}
    static uint Elapsed(int now,int start){return unchecked((uint)(now-start));}
    internal static string DictionaryFor(int layout){
        // GET_VEHICLE_LAYOUT_HASH returns the lower-case Jenkins hash of the layout ID.
        switch(unchecked((uint)layout)){
            case 0xC8EC6158u /* LAYOUT_BIKE_SPORT */:
            case 0x472B716Cu /* LAYOUT_BIKE_SPORT_BATI */:
            case 0x95774031u /* LAYOUT_BIKE_SPORT_OPPRESSOR */:
            case 0x59B8207Du /* LAYOUT_BIKE_SPORT_OPPRESSOR2 */:
                return "veh@bike@sport@front@base";
            case 0xB0F486B5u /* LAYOUT_BIKE_FREEWAY */:
            case 0xE943430Au /* LAYOUT_BIKE_FREEWAY_CHIMERA */:
            case 0xC3B56BA0u /* LAYOUT_BIKE_CHOPPER */:
                return "veh@bike@chopper@front@base";
            case 0xC8153516u /* LAYOUT_BIKE_MANCHEZ2 */:
            case 0x8E304960u /* LAYOUT_BIKE_DIRT */:
                return "veh@bike@dirt@front@base";
            case 0x533E51C6u /* LAYOUT_BIKE_SCOOTER */:
                return "veh@bike@scooter@front@base";
            case 0x41FB7968u /* LAYOUT_BIKE_POLICE */:
                return "veh@bike@police@front@base";
            case 0xA9178944u /* LAYOUT_BIKE_QUAD */:
            case 0x286D4BA9u /* LAYOUT_BIKE_QUAD_AQUA */:
                return "veh@bike@quad@front@base";
            default:return null;
        }
    }
    void Log(string message){
        if(String.IsNullOrEmpty(session))return;
        try{File.AppendAllText(Path.Combine(session,"bike-body-fit.log"),model.ToString("X8")+" "+message+Environment.NewLine);}
        catch(IOException){}catch(UnauthorizedAccessException){}
    }
    void StopClip(){
        skin.Release();
        if(playing && ped!=null && ped.Exists() && (uint)ped.Model.Hash==rider)
            Function.Call(Hash.STOP_ANIM_TASK,ped.Handle,dictionary,Clips[clip],2f);
        playing=false;targetMask=0;contactSince=0;bothSince=0;verified=false;
        wristBias[0]=wristBias[1]=Vector3.Zero;lastTargetTick=0;
    }
    void End(){
        StopClip();
        if(requested)Function.Call(Hash.REMOVE_ANIM_DICT,dictionary);
        requested=false;phase=Phase.Finished;
        driveBy=resumeClip=temporaryAimFit=hasFitEye=false;
    }
    internal bool NeedsFoot(Ped player){return skin.NeedsFoot(player);}
    internal void SampleFoot(Ped player){skin.SampleFoot(player);}
    internal void Leave(){skin.LeaveHands();End();ped=null;bike=null;revision=-1;}
    void Reset(int now){
        bool refit=revision>=0;
        manualRefit=refit;
        End();phase=Phase.Baseline;started=now;stableAt=0;clip=0;nextClip=1;
        skin.CoordinateTrace=Log;
        saved=GtavxrBikeRidingClip1(model,rider,-1);
        savedAnchor=GtavxrBikeSkinAnchor1(model,rider,-1,anchorMm);
        if(refit){
            savedAnchor=-1;
            Log("Refit requested; measuring the current parked viewpoint.");
        }
        storedAnchor=false;anchorSince=0;
        if(savedAnchor>0)saved=savedAnchor;
        failedGripMask=-1;
        restoreCycle=bicycle && !refit && saved==0 && GtavxrBikeCycleFit1(model,rider,0,cycleAngles)==1;
    }
    void TryClip(int now){
        StopClip();
        while(nextClip==saved && saved>0)nextClip++;
        if(clip==0 && saved>0 && saved<Clips.Length)clip=saved;
        else if(nextClip<Clips.Length)clip=nextClip++;
        else{Log("No riding clip met the shoulder and reach checks.");RefitMessage("Rider fit failed the eye or arm reach check on this bike.");End();return;}
        if(!requested){Function.Call(Hash.REQUEST_ANIM_DICT,dictionary);requested=true;}
        phase=Phase.Loading;started=now;stableAt=0;
    }
    internal static bool Fits(Vector3 left,Vector3 right,Vector3 view,Vector3 barL,Vector3 barR,float lenL,float lenR){
        float span=(right-left).Length(),width=(barR-barL).Length();
        return span>.20f && span<.66f && width>.20f && width<1.8f && lenL>.27f && lenL<.86f && lenR>.27f && lenR<.86f &&
            view.Z-Math.Max(left.Z,right.Z)>=.055f && view.Z-Math.Min(left.Z,right.Z)<.46f &&
            (left-barL).Length()<=lenL+.10f && (right-barR).Length()<=lenR+.10f;
    }
    Vector3 LocalBone(int index){
        Vector3 w=Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE,ped.Handle,index);
        return Function.Call<Vector3>(Hash.GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS,bike.Handle,w.X,w.Y,w.Z);
    }
    Vector3 Face(float shoulderSpan){
        if(leftEye>0 && rightEye>0 && leftEye!=rightEye){
            Vector3 l=LocalBone(leftEye),r=LocalBone(rightEye);
            float span=(r-l).Length();
            if(span>.035f && span<.09f)return (l+r)*.5f;
        }
        if(head<=0)return new Vector3(float.NaN,float.NaN,float.NaN);
        return LocalBone(head)+new Vector3(0,.22f,.18f)*shoulderSpan;
    }
    internal static bool FaceFits(Vector3 face,Vector3 view){
        // An open collar remains visible from behind the neck even with both shoulders below the camera.
        Vector3 d=view-face;
        return d.LengthSquared()<=.12f*.12f && d.Y>=-.07f;
    }
    // The neck base and high shoulder approximate the opening in the jacket.
    // Scale the margins to this rider. The final clothing outline is mesh-dependent.
    internal static bool CollarFits(Vector3 view,Vector3 neckBase,Vector3 left,Vector3 right){
        float span=(right-left).Length();
        return span>.20f && span<.66f && view.Y-neckBase.Y>=.14f*span &&
            view.Z-neckBase.Z>=.20f*span && view.Z-Math.Max(left.Z,right.Z)>=.18f*span;
    }
    bool MeasuredCollarFits(Vector3 view,Vector3 left,Vector3 right){
        return neck>0 && CollarFits(view,LocalBone(neck),left,right);
    }
    // Exclude transient mount poses, head motion and isolated single-tick animation samples.
    bool Stable(int now,Vector3 view,float clearance){
        if(stableAt==0 || (view-sampleEye).Length()>.035f || Math.Abs(clearance-previousClearance)>.025f){
            stableAt=now;sampleEye=view;previousClearance=clearance;return false;
        }
        return Elapsed(now,stableAt)>=250;
    }
    static Vector3 Point(float[] v,int i){return new Vector3(v[i],v[i+1],v[i+2]);}
    internal static Vector3 WristTarget(Vector3 bar,Vector3 wrist,Vector3 knuckle){return bar+(wrist-knuckle)*.5f;}
    internal static Vector3 ContactBias(Vector3 prior,Vector3 error,float dt){
        float miss=error.Length();
        if(!(miss<.18f))return Vector3.Zero;
        if(miss<.012f)return prior;
        Vector3 next=prior+error*Math.Min(dt*2f,.12f);
        float n=next.Length();
        return n>.05f ? next*(.05f/n) : next;
    }
    float UpdateTargets(int[] armBones,Vector3 leftBar,Vector3 rightBar,int now){
        float dt=lastTargetTick==0 ? 0 : .001f*Elapsed(now,lastTargetTick);
        lastTargetTick=now;
        int previous=targetMask;
        targetMask=0;float worst=0;
        if(held==0)return 0;
        Matrix frame=bike.Matrix;
        for(int h=0;h<2;h++){
            int bit=1<<h;
            if((held&bit)==0)continue;
            if(armBones[3*h+2]<=0 || knuckles[h]<=0){worst=float.PositiveInfinity;continue;}
            Vector3 wrist=frame.InverseTransformPoint(Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE,ped.Handle,armBones[3*h+2]));
            Vector3 knuckle=frame.InverseTransformPoint(Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE,ped.Handle,knuckles[h]));
            float length=(wrist-knuckle).Length();
            if(!(length>.025f && length<.16f)){worst=float.PositiveInfinity;continue;}
            Vector3 bar=h==0 ? leftBar : rightBar;
            Vector3 desired=WristTarget(bar,wrist,knuckle);
            Vector3 error=desired-wrist;
            wristBias[h]=(previous&bit)==0 || dt>.15f ? Vector3.Zero : ContactBias(wristBias[h],error,dt);
            targets[h]=desired+wristBias[h];targetMask|=bit;
            worst=Math.Max(worst,error.Length());
        }
        return worst;
    }
    internal void Apply(){
        skin.RefreshBikeApproach(bike==null ? 0 : bike.Handle);
        if(skin.Active){if(!skin.Apply())End();return;}
        if(targetMask==0)return;
        if(!Function.Call<bool>(Hash.IS_PED_SITTING_IN_VEHICLE,ped.Handle,bike.Handle)){End();return;}
        Matrix frame=bike.Matrix;
        for(int h=0;h<2;h++)if((targetMask & (1<<h))!=0){
            // A target on entity 0 is explicitly world-space. Place the palm back on its moving marker.
            Vector3 p=frame.TransformPoint(targets[h]);
            Function.Call(Hash.SET_IK_TARGET,ped.Handle,3+h,0,-1,p.X,p.Y,p.Z,1,80,100);
        }
    }
    void SampleBicycle(int now,int state,bool parked,float gripMiss,float[] lengths,Vector3 barL,Vector3 barR){
        if(phase==Phase.Finished)return;
        if(phase==Phase.Riding){
            if(storedAnchor)return;
            if(!parked || state!=1 || held!=3){anchorSince=0;stableAt=0;return;}
            Vector3 currentView=bike.Matrix.InverseTransformPoint(Point(eye,0));
            if(!skin.CycleViewFits(currentView)){
                anchorSince=0;
                // Grip alignment can finish after the first measurement. Refit once
                // the new view settles, while the fit is still unconfirmed.
                if((currentView-fittedEye).LengthSquared()>.055f*.055f && Stable(now,currentView,0)){
                    skin.Release();phase=Phase.Baseline;started=now;stableAt=0;failedGripMask=-1;
                }
                return;
            }
            if(!(gripMiss>=0 && gripMiss<=.025f)){anchorSince=0;return;}
            if(anchorSince==0){anchorSince=now;return;}
            if(Elapsed(now,anchorSince)<350)return;
            cycleAngles[0]=(int)skin.Solution.Torso;cycleAngles[1]=(int)skin.Solution.Neck;
            storedAnchor=GtavxrBikeCycleFit1(model,rider,1,cycleAngles)==1;
            anchorSince=now;
            if(storedAnchor){Log("Saved verified bicycle torso and neck pitch.");RefitMessage("Bicycle fit saved.");}
            return;
        }
        if(Elapsed(now,started)<900)return;
        if(!restoreCycle && (!parked || state!=1 || held!=3)){stableAt=0;return;}
        Vector3 a=Point(lengths,0),b=Point(lengths,4);
        float span=(a-b).Length();
        if(!(span>.20f && span<.66f))return;
        Vector3 face=Face(span);
        Vector3 view=state==1 ? bike.Matrix.InverseTransformPoint(Point(eye,0)) : face;
        if(!restoreCycle && !Stable(now,view,view.Z-Math.Max(a.Z,b.Z)))return;
        if(held==failedGripMask && (view-failedEye).LengthSquared()<.0016f && (face-failedFace).LengthSquared()<.0016f)return;
        if(!skin.Start(ped,bike,face,view,lengths,barL,barR,now,true,restoreCycle ? cycleAngles : null)){
            if(failedGripMask<0){Log("Bicycle fit deferred: "+skin.Reason);RefitMessage("Bicycle fit needs a stable eye position and reachable bars.");}
            failedGripMask=held;failedEye=view;failedFace=face;started=now;return;
        }
        skin.Bars(held,barL,barR);
        phase=Phase.Riding;storedAnchor=restoreCycle;anchorSince=0;stableAt=0;fittedEye=view;
        Log(String.Format(CultureInfo.InvariantCulture,"{0} bicycle pose: torso={1} neck={2} degrees",
            restoreCycle ? "Restored" : "Measured",skin.Solution.Torso,skin.Solution.Neck));
        if(!storedAnchor)RefitMessage("Bicycle fit applied. Hold both grips briefly while stopped to save.");
    }
    internal void Sample(Ped player,int vehicle,uint bikeModel,uint pedModel,bool cycleVehicle,float[] bars,float[] lengths,int[] armBones,int now){
        if(!available)return;
        if(bike==null || bike.Handle!=vehicle || ped.Handle!=player.Handle || rider!=pedModel || model!=bikeModel){
            Leave();ped=player;bike=Entity.FromHandle(vehicle) as Vehicle;model=bikeModel;rider=pedModel;
            if(bike==null)return;
            bicycle=cycleVehicle;
            dictionary=DictionaryFor(Function.Call<int>(Hash.GET_VEHICLE_LAYOUT_HASH,vehicle));
            head=Function.Call<int>(Hash.GET_PED_BONE_INDEX,ped.Handle,0x796E);
            neck=Function.Call<int>(Hash.GET_PED_BONE_INDEX,ped.Handle,0x9995);
            leftEye=Function.Call<int>(Hash.GET_ENTITY_BONE_INDEX_BY_NAME,ped.Handle,"FB_L_Eye_000");
            rightEye=Function.Call<int>(Hash.GET_ENTITY_BONE_INDEX_BY_NAME,ped.Handle,"FB_R_Eye_000");
            knuckles[0]=Function.Call<int>(Hash.GET_PED_BONE_INDEX,ped.Handle,(int)Bone.SkelLeftFinger20);
            knuckles[1]=Function.Call<int>(Hash.GET_PED_BONE_INDEX,ped.Handle,(int)Bone.SkelRightFinger20);
        }
        try{
            int serial;
            bool parked=bike.Speed<=.6f;
            int measuring=1;
            if(revision>=0 && (phase==Phase.Finished || (phase==Phase.Riding && verified && !(parked && skin.Active))))measuring=2;
            else if(phase==Phase.Riding)measuring=3;
            if(bicycle && phase==Phase.Riding && storedAnchor)measuring=2;
            if(driveBy && !hasFitEye)measuring=3;
            int state=GtavxrPsvr2BikeBodyEye1(vehicle,measuring|4|8,eye,out serial,out held);
            bool phone=(held&8)!=0;
            bool nativeRightHand=phone || (held&4)!=0 || Function.Call<bool>(Hash.IS_PED_DOING_DRIVEBY,ped.Handle) ||
                Function.Call<bool>(Hash.IS_PLAYER_FREE_AIMING,Game.Player.Handle);
            held&=nativeRightHand ? 1 : 3;
            if(ped.IsDead){
                skin.LeaveHands(true);End();revision=-1;return;
            }
            if(bars==null){
                skin.UpdateHands(ped,bike,bikeModel,armBones,0,Vector3.Zero,Vector3.Zero,Log,0,nativeRightHand);
                End();revision=-1;return;
            }
            Vector3 barL=Point(bars,0),barR=Point(bars,3);
            bool rest=parked && !nativeRightHand;
            if(rest && bicycle)
                rest=!Function.Call<bool>(Hash.IS_DISABLED_CONTROL_PRESSED,0,(int)Control.VehiclePushbikePedal) &&
                     !Function.Call<bool>(Hash.IS_DISABLED_CONTROL_PRESSED,0,(int)Control.VehiclePushbikeSprint);
            int leanMode=state<0 ? 0 : bicycle ? (rest ? 3 : 4) : (rest ? 1 : 2);
            float gripMiss=skin.UpdateHands(ped,bike,bikeModel,armBones,held,barL,barR,Log,leanMode,nativeRightHand);
            if(state<0 || (!bicycle && dictionary==null)){End();revision=-1;return;}
            if(revision!=serial){Reset(now);revision=serial;}
            skin.Bars(held,barL,barR,nativeRightHand,phone);
            if(parked && state==1 && skin.Active)
                skin.ObserveEye(bike.Matrix.InverseTransformPoint(Point(eye,0)));
            if(nativeRightHand){
                if(!driveBy){
                    resumeClip=playing;
                    if(playing){
                        Function.Call(Hash.STOP_ANIM_TASK,ped.Handle,dictionary,Clips[clip],2f);
                        playing=false;
                    }
                    targetMask&=1;
                    anchorSince=bothSince=contactSince=stableAt=0;
                    Log(phone ? "Phone active. Native wrist and fingers." : "Drive-by started. Native wrist and fingers.");
                }
                // A clip-only fit can lose its posture when GTA starts the weapon task.
                // Anchor it to the last accepted riding eye while the upper-body clip yields.
                if(!bicycle && phase==Phase.Riding && !skin.Active && !temporaryAimFit &&
                   (hasFitEye || state==1)){
                    temporaryAimFit=true;
                    if(!hasFitEye){fittedEye=bike.Matrix.InverseTransformPoint(Point(eye,0));hasFitEye=true;}
                    if(skin.Start(ped,bike,Face((Point(lengths,0)-Point(lengths,4)).Length()),fittedEye,lengths,barL,barR,now))
                        skin.Bars(held,barL,barR,nativeRightHand,phone);
                    else Log("Drive-by fit unavailable: "+skin.Reason);
                }
                if(!bicycle && hasFitEye && (!driveBy || Elapsed(now,lastAimFitCheck)>=2000)){
                    lastAimFitCheck=now;
                    var a=Point(lengths,0);var b=Point(lengths,4);
                    var aimFace=Face((a-b).Length());
                    Log(String.Format(CultureInfo.InvariantCulture,
                        "Drive-by fit active={0} parked={1} fitted_eye_minus_face_forward_m={2:F3} collar_clear={3} using_riding_torso={4}",
                        skin.Active,parked,fittedEye.Y-aimFace.Y,MeasuredCollarFits(fittedEye,a,b),skin.UsingRidingTorso));
                }
                driveBy=true;
                return;
            }
            if(driveBy){
                if(temporaryAimFit)skin.Release();
                if(resumeClip){
                    Function.Call(Hash.TASK_PLAY_ANIM,ped.Handle,dictionary,Clips[clip],3f,-3f,-1,1|16|32,1f,false,false,false);
                    playing=true;
                }
                checkedAt=started=now;
                driveBy=resumeClip=temporaryAimFit=false;
                Log("Native right-hand use ended. Riding pose resumed.");
            }
            if(bicycle){
                SampleBicycle(now,state,parked,gripMiss,lengths,barL,barR);
                return;
            }
            float contact;
            if(skin.HandsActive){
                targetMask=0;
                contact=held==0 ? 0 : gripMiss>=0 ? gripMiss : float.PositiveInfinity;
            }else contact=UpdateTargets(armBones,barL,barR,now);
            float contactLimit=skin.HandsActive ? .025f : .065f;
            if(phase==Phase.Finished)return;
            if(phase==Phase.Riding){
                if(!skin.Active || held!=3 || !skin.HeldContact || !(contact<=contactLimit))anchorSince=0;
                else if(anchorSince==0)anchorSince=now;
                if(verified && !storedAnchor && anchorSince!=0 && Elapsed(now,anchorSince)>=350){
                    anchorMm[0]=(int)Math.Round(1000*fittedEye.X);anchorMm[1]=(int)Math.Round(1000*fittedEye.Y);anchorMm[2]=(int)Math.Round(1000*fittedEye.Z);
                    storedAnchor=GtavxrBikeSkinAnchor1(model,rider,clip,anchorMm)==clip;
                    if(storedAnchor){Log("Saved fixed-view anchor after both modeled palms reached their bars.");RefitMessage("Rider fit saved for this bike.");}
                }
                if(held!=3 || contact>contactLimit || state!=1 || bike.Speed>.6f)bothSince=0;
                else if(!verified){
                    if(bothSince==0)bothSince=now;
                    if(Elapsed(now,bothSince)>=350){
                        Vector3 a=Point(lengths,0),b=Point(lengths,4);
                        Vector3 currentView=bike.Matrix.InverseTransformPoint(Point(eye,0));
                        if(Fits(a,b,currentView,barL,barR,lengths[3],lengths[7]) && FaceFits(Face((a-b).Length()),currentView) && MeasuredCollarFits(currentView,a,b)){
                            verified=true;
                            if(GtavxrBikeRidingClip1(model,rider,clip)!=clip)Log("Could not save verified riding pose.");
                            else{
                                if(!skin.Active && savedAnchor>0)GtavxrBikeSkinAnchor1(model,rider,-2,anchorMm);
                                Log("Saved riding pose with face, shoulders and both latched palms checked.");
                                if(!skin.Active)RefitMessage("Riding pose saved for this bike.");
                            }
                        }else if(!skin.Active){
                            Log("Both bars latched but measured body no longer fits the eyes.");
                            if(clip==saved)GtavxrBikeRidingClip1(model,rider,-2);
                            TryClip(now);return;
                        }
                        bothSince=now;
                    }
                }
                if(contact<=contactLimit)contactSince=0;
                else if(contactSince==0)contactSince=now;
                else if(!skin.Active && Elapsed(now,contactSince)>=600){
                    Log("Held palm missed its bar after the riding pose settled.");
                    GtavxrBikeRidingClip1(model,rider,-2);
                    if(bike.Speed<=.6f)TryClip(now);else End();
                    return;
                }
                if(playing && Elapsed(now,checkedAt)>=500){
                    checkedAt=now;
                    if(!Function.Call<bool>(Hash.IS_ENTITY_PLAYING_ANIM,ped.Handle,dictionary,Clips[clip],3))End();
                }
                return;
            }
            if(phase==Phase.Loading){
                if(!Function.Call<bool>(Hash.HAS_ANIM_DICT_LOADED,dictionary)){
                    if(Elapsed(now,started)>2500){Log("Animation dictionary unavailable: "+dictionary);End();}
                    return;
                }
                if(!parked && clip!=saved){End();return;}
                Function.Call(Hash.TASK_PLAY_ANIM,ped.Handle,dictionary,Clips[clip],3f,-3f,-1,1|16|32,1f,false,false,false);
                playing=true;phase=Phase.Trial;started=now;stableAt=0;return;
            }
            if(!parked){
                stableAt=0;
                if(phase==Phase.Baseline && saved>0 && Elapsed(now,started)>=900)TryClip(now);
                else if(phase==Phase.Trial){
                    if(clip==saved && Elapsed(now,started)>=750){
                        if(Function.Call<bool>(Hash.IS_ENTITY_PLAYING_ANIM,ped.Handle,dictionary,Clips[clip],3)){
                            if(clip==savedAnchor){
                                hasFitEye=true;fittedEye=new Vector3(anchorMm[0],anchorMm[1],anchorMm[2])*.001f;
                                Vector3 a=Point(lengths,0),b=Point(lengths,4);
                                if(!skin.Start(ped,bike,Face((b-a).Length()),fittedEye,lengths,barL,barR,now)){End();return;}
                                skin.Bars(held,barL,barR);storedAnchor=true;
                            }
                            phase=Phase.Riding;checkedAt=now;verified=!skin.Active;
                        }else End();
                    }else if(clip!=saved)End();
                }
                return;
            }
            if(phase==Phase.Trial && Elapsed(now,started)>4000){
                Log("Trial ended without a stable parked measurement.");End();return;
            }
            if(state!=1 || Elapsed(now,started)<(phase==Phase.Baseline ? 900u : 650u)){stableAt=0;return;}
            Vector3 view=bike.Matrix.InverseTransformPoint(Point(eye,0));
            Vector3 left=Point(lengths,0),right=Point(lengths,4);
            float span=(right-left).Length(), clearance=view.Z-Math.Max(left.Z,right.Z);
            if(!(span>.20f && span<.66f && lengths[3]>0 && lengths[7]>0)){stableAt=0;return;}
            if(!Stable(now,view,clearance))return;
            bool active=!playing || Function.Call<bool>(Hash.IS_ENTITY_PLAYING_ANIM,ped.Handle,dictionary,Clips[clip],3);
            Vector3 face=Face(span);
            bool fit=active && FaceFits(face,view) && Fits(left,right,view,barL,barR,lengths[3],lengths[7]) && MeasuredCollarFits(view,left,right) && contact<=contactLimit;
            Log(String.Format(CultureInfo.InvariantCulture,"clip={0} playing={1} eye_above_shoulders_m={2:F3} held={3} palm_error_m={4} candidate={5} eye_minus_face_forward_m={6:F3}",
                Clips[clip] ?? "native",playing && active,clearance,held,held==0 ? "unmeasured" : contact.ToString("F3",CultureInfo.InvariantCulture),fit,view.Y-face.Y));
            if(!fit && playing && active){
                Vector3 anchor=new Vector3(anchorMm[0],anchorMm[1],anchorMm[2])*.001f;
                bool restored=clip==savedAnchor && (anchor-view).LengthSquared()<=.25f*.25f &&
                    skin.Start(ped,bike,face,anchor,lengths,barL,barR,now);
                if(restored || skin.Start(ped,bike,face,view,lengths,barL,barR,now)){
                    skin.Bars(held,barL,barR);hasFitEye=true;fittedEye=restored ? anchor : view;storedAnchor=restored;phase=Phase.Riding;checkedAt=now;bothSince=0;
                    if(restored)Log("Restored saved rider anchor for this parked mount.");
                    RefitMessage("Rider fit applied. Keep both grips latched briefly to save.");
                    var solution=skin.Solution;
                    Log(String.Format(CultureInfo.InvariantCulture,"Fixed-view mesh torso_deg={0} neck_deg={1} saddle_delta_m={2:F3},{3:F3},{4:F3}; awaiting independent contact and face samples.",
                        solution.Torso,solution.Neck,solution.Slide.X,solution.Slide.Y,solution.Slide.Z));
                    return;
                }
            }
            if(!fit){
                if(playing && active)Log("Fixed-view mesh declined: "+skin.Reason);
                if(clip==saved)GtavxrBikeRidingClip1(model,rider,-2);
                TryClip(now);return;
            }
            fittedEye=view;hasFitEye=true;phase=Phase.Riding;checkedAt=now;bothSince=0;
        }catch(EntryPointNotFoundException){Leave();available=false;}
    }
}

// Visual bones only. GTA's ped, vehicle, seat reference and tracked camera keep their game transforms.
internal sealed class FixedViewRider
{
    const string AdapterName="GtavxrBikePose105.dll";
    static readonly bool bundledAdapter=typeof(FixedViewRider).Assembly.GetManifestResourceInfo(AdapterName)!=null;
    readonly bool latePose=bundledAdapter || Environment.GetEnvironmentVariable("GTAVXR_BIKE_LATE_POSE")=="1";
    static string adapterPath;
    long handToken;
    int reportedHandMask=-1,lastHandAttempt;
    Matrix[] restDigits;
    int restModel;
    static int FingerIndex(Ped player,int side,int digit){
        Bone tag;
        string prefix=side==0 ? "SkelLeftFinger" : "SkelRightFinger";
        return Enum.TryParse(prefix+(digit/3)+(digit%3),out tag)
            ? Function.Call<int>(Hash.GET_PED_BONE_INDEX,player.Handle,(int)tag) : -1;
    }
    // Snapshot the actual unarmed on-foot hand shape in wrist space. It follows
    // either tracked wrist on the same character without inheriting a seated clip.
    internal bool NeedsFoot(Ped player){return latePose && (restDigits==null || restModel!=player.Model.Hash);}
    internal void SampleFoot(Ped player){
        var bones=((Entity)player).Bones;
        var sample=new Matrix[30];
        for(int h=0;h<2;h++){
            int wrist=Function.Call<int>(Hash.GET_PED_BONE_INDEX,player.Handle,h==0 ? 0x49D9 : 0xDEAD);
            if(wrist<=0 || wrist>=bones.Count)return;
            var basis=AffineFrame(bones[wrist].RelativeMatrix);
            if(!(Math.Abs(basis.Determinant())>.001f))return;
            var inverse=Matrix.Invert(basis);
            for(int d=0;d<15;d++){
                int index=FingerIndex(player,h,d);
                if(index<=0 || index>=bones.Count)return;
                var m=AffineFrame(bones[index].RelativeMatrix)*inverse;
                float radius=Position(m).Length();
                if(!(radius>.012f && radius<.27f && Math.Abs(m.Determinant())>.001f))return;
                sample[h*15+d]=m;
            }
        }
        restModel=player.Model.Hash;restDigits=sample;
    }
    internal bool HandsActive {get{return handToken>0;}}
    [DllImport(AdapterName,CallingConvention=CallingConvention.Cdecl)]
    static extern long FootHandsBegin105(IntPtr player,[In] int[] indices);
    [DllImport(AdapterName,CallingConvention=CallingConvention.Cdecl)]
    static extern int FootHandsSqueeze105(long token,float left,float right);
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrReadFootWristTargets1([Out] float[] world);
    [DllImport(AdapterName,CallingConvention=CallingConvention.Cdecl)]
    static extern int FootTrackedWrists105(long token,uint mask,[In] Matrix[] wrists);
    readonly float[] footWristWorld=new float[32];
    readonly Matrix[] footWristLocal=new Matrix[2];
    readonly Matrix[] wristFromController=new Matrix[2];
    int wristModel,wristReferenceMask,lastWristReference;
    static Matrix RotationOnly(Matrix matrix){
        Matrix rotation=AffineFrame(matrix);
        rotation.M41=rotation.M42=rotation.M43=0;
        return rotation;
    }
    int ReadTrackedWrists(Ped p){
        if(wristModel!=p.Model.Hash){wristModel=p.Model.Hash;wristReferenceMask=0;lastWristReference=0;}
        int mask=GtavxrReadFootWristTargets1(footWristWorld);
        if(mask!=0){
            Matrix inverse=Matrix.Invert(AffineFrame(p.Matrix));
            for(int hand=0;hand<2;hand++)if((mask&(1<<hand))!=0){
                int i=16*hand;
                var world=new Matrix{
                    M11=footWristWorld[i],M12=footWristWorld[i+1],M13=footWristWorld[i+2],
                    M21=footWristWorld[i+4],M22=footWristWorld[i+5],M23=footWristWorld[i+6],
                    M31=footWristWorld[i+8],M32=footWristWorld[i+9],M33=footWristWorld[i+10],
                    M41=footWristWorld[i+12],M42=footWristWorld[i+13],M43=footWristWorld[i+14],M44=1
                };
                footWristLocal[hand]=world*inverse;
            }
        }
        return mask;
    }
    internal void RememberTrackedWrists(Ped p){
        int now=Environment.TickCount;
        if(wristReferenceMask==3 && wristModel==p.Model.Hash)return;
        if(unchecked((uint)(now-lastWristReference))<45)return;
        lastWristReference=now;
        int mask=ReadTrackedWrists(p);
        var bones=((Entity)p).Bones;
        for(int h=0;h<2;h++){
            int bit=1<<h;
            if((mask&bit)==0 || (wristReferenceMask&bit)!=0)continue;
            int index=Function.Call<int>(Hash.GET_PED_BONE_INDEX,p,h==0?0x49D9:0xDEAD);
            if(index<=0 || index>=bones.Count)continue;
            Matrix wrist=AffineFrame(bones[index].RelativeMatrix);
            Matrix target=footWristLocal[h];
            // A normal tracked draw must follow the physical controller before
            // its wrist basis is suitable for use with a broken weapon clip.
            if(!((Position(wrist)-Position(target)).LengthSquared()<.0289f &&
                  wrist.Determinant()>.8f && wrist.Determinant()<1.2f &&
                  target.Determinant()>.9f && target.Determinant()<1.1f))continue;
            wristFromController[h]=RotationOnly(wrist)*Matrix.Invert(RotationOnly(target));
            wristReferenceMask|=bit;
        }
    }
    internal void TrackStunRod(Ped p){
        int mask=ReadTrackedWrists(p);
        if(!BindFoot(p))return;
        int oriented=mask&wristReferenceMask;
        for(int h=0;h<2;h++)if((oriented&(1<<h))!=0){
            var target=footWristLocal[h];
            var corrected=wristFromController[h]*RotationOnly(target);
            corrected.M41=target.M41;corrected.M42=target.M42;corrected.M43=target.M43;
            footWristLocal[h]=corrected;
        }
        if(FootTrackedWrists105(handToken,(uint)(mask|(oriented<<4)),footWristLocal)==0)EndFoot();
    }
    int footPlayer,footModel;
    [DllImport(AdapterName,CallingConvention=CallingConvention.Cdecl)]
    static extern int FootHandsSurfaces105(long token,uint mask,[In] float[] planes);
    [DllImport(AdapterName,CallingConvention=CallingConvention.Cdecl)]
    static extern void FootPosePolish105(long token,uint tracked,int idle);
    [DllImport(AdapterName,CallingConvention=CallingConvention.Cdecl)]
    static extern void FootPoseLegs105(long token,[In] int[] indices);
    static readonly int[] legTags={0xE39F,0xF9BB,0x3779,0xCA72,0x9000,0xCC4D};
    bool footPolish=true;
    internal void FootSqueeze(Ped p,float left,float right,uint mask,float[] planes,uint tracked,bool idle){
        if(!footPolish && mask==0 && left<.02f && right<.02f){EndFoot();return;}
        if(BindFoot(p)){
            if(footPolish){
                try{FootPosePolish105(handToken,tracked,idle ? 1 : 0);}
                catch(EntryPointNotFoundException){footPolish=false;}
            }
            FootHandsSurfaces105(handToken,mask,planes);
            if(FootHandsSqueeze105(handToken,left,right)==0)handToken=0;
        }
    }
    [DllImport("GtavxrBikePose105.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int FootCompactWeapon105(long token,int side,int pistol,[In] float[] vectors);
    [DllImport(AdapterName,CallingConvention=CallingConvention.Cdecl)]
    static extern float FootCompactDrawError105(long token);
    [DllImport(AdapterName,CallingConvention=CallingConvention.Cdecl)]
    static extern int FootCompactDrawState105(long token);
    [DllImport(AdapterName,CallingConvention=CallingConvention.Cdecl)]
    static extern int FootCompactDrawLinks105(long token);
    [DllImport(AdapterName,CallingConvention=CallingConvention.Cdecl)]
    static extern int FootCompactDrawPalettes105(long token);
    enum SupportDraw { Awaiting, Skeleton, Knuckles, Reach, Palette, Applied }
    internal string SupportDrawStatus(){
        if(handToken<=0)return "Unbound";
        return ((SupportDraw)FootCompactDrawState105(handToken)).ToString();
    }
    internal float SupportError(){return handToken>0?FootCompactDrawError105(handToken):-1f;}
    internal int SupportDrawLinks(){return handToken>0?FootCompactDrawLinks105(handToken):-1;}
    internal int SupportDrawPalettes(){return handToken>0?FootCompactDrawPalettes105(handToken):0;}
    internal bool FitWeapon(Ped p,int side,bool pistol,float[] vectors,bool fittedReceiver){
        if(!BindFoot(p))return false;
        if(FootCompactWeapon105(handToken,side,pistol?1:fittedReceiver?2:0,vectors)!=0)return true;
        EndFoot();return false;
    }
    bool BindFoot(Ped p){
        if(!latePose)return false;
        if(p==null || footPlayer!=p.Handle || footModel!=p.Model.Hash){
            EndFoot();if(p==null)return false;
            footPlayer=p.Handle;footModel=p.Model.Hash;
        }
        if(handToken<=0){
            int now=Environment.TickCount;
            if(unchecked((uint)(now-lastHandAttempt))<250)return false;
            lastHandAttempt=now;
            int[] ids=new int[36];
            for(int h=0;h<2;h++){
                for(int j=0;j<3;j++)ids[18*h+j]=Function.Call<int>(Hash.GET_PED_BONE_INDEX,p,tags[3+3*h+j]);
                for(int j=0;j<15;j++)ids[18*h+3+j]=FingerIndex(p,h,j);
            }
            if(Array.Exists(ids,v=>v<=0))return false;
            IntPtr module=LoadAdapter();
            try{
                if(module!=IntPtr.Zero){
                    handToken=FootHandsBegin105(p.MemoryAddress,ids);
                    if(handToken>0 && footPolish){
                        var legs=Array.ConvertAll(legTags,id=>Function.Call<int>(Hash.GET_PED_BONE_INDEX,p,id));
                        try{FootPoseLegs105(handToken,legs);}
                        catch(EntryPointNotFoundException){footPolish=false;}
                    }
                }
            }
            finally{if(module!=IntPtr.Zero)FreeLibrary(module);}
        }
        return handToken>0;
    }
    internal void EndFoot(){if(handToken>0)BikeHandsEnd105(handToken);handToken=0;}

    IntPtr LoadAdapter(){
        string directory=Environment.GetEnvironmentVariable("GTAVXR_SESSION_DIR");
        if(String.IsNullOrEmpty(directory) || !Path.IsPathRooted(directory))return IntPtr.Zero;
        if(adapterPath==null)adapterPath=SessionAdapter(directory);
        return LoadLibraryExW(adapterPath,IntPtr.Zero,0x800);
    }
    [DllImport("GtavxrBikePose105.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern long BikeHandsBegin105(IntPtr rider,IntPtr vehicle,[In] int[] indices);
    [DllImport("GtavxrBikePose105.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern void BikeHandsBindSpine105(long token,int spine,int neck,float parkedPitch);
    [DllImport("GtavxrBikePose105.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern float BikeHandsParkedPitch105(long token);
    [DllImport(AdapterName,CallingConvention=CallingConvention.Cdecl)]
    static extern uint BikeHandsArmSample105(long token,[Out] float[] sample);
    readonly float[] ridingArmSample=new float[4];
    bool armSampleExport=true;
    int nextArmSample,loggedArmMask;
    float lastParkedPitch=float.NaN;
    [DllImport("GtavxrBikePose105.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern void BikeHandsLean105(long token,int mode,float fx,float fy,float fz,float ux,float uy,float uz);
    [DllImport("GtavxrBikePose105.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern float BikeHandsUpdatePose105(long token,int mask,int weapon,float lx,float ly,float lz,float rx,float ry,float rz);
    readonly float[] approachDelta=new float[6];
    bool approachExport=true;
    int approachVehicle;
    Matrix approachToPed;
    internal void RefreshBikeApproach(int vehicle){
        if(vehicle==0 || vehicle!=approachVehicle || !HandsActive || !approachExport)return;
        try{
            uint valid=GtavxrBikeApproach1(vehicle,approachDelta);
            var left=approachToPed.TransformVector(new Vector3(approachDelta[0],approachDelta[1],approachDelta[2]));
            var right=approachToPed.TransformVector(new Vector3(approachDelta[3],approachDelta[4],approachDelta[5]));
            BikeHandsApproach105(handToken,valid,left.X,left.Y,left.Z,right.X,right.Y,right.Z);
        }catch(EntryPointNotFoundException){approachExport=false;}
    }
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern uint GtavxrBikeApproach1(int vehicle,[Out] float[] xyz);
    [DllImport("GtavxrBikePose105.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern void BikeHandsApproach105(long token,uint valid,float lx,float ly,float lz,float rx,float ry,float rz);
    internal static float PublishBars(long token,uint model,int mask,Matrix bikeToPed,Vector3 left,Vector3 right,bool weapon=false){
        const uint Bagger=0x806B9CC3u,Avarus=0x81E38F7Fu;
        if(mask!=0 && (model==Bagger || model==Avarus)){
            // Measured from the stereo grip captures. Inward, rearward and down
            // are relative to the steering assembly. Only move a latched palm.
            Vector3 across=right-left;
            across.Z=0;
            if(across.LengthSquared()>.04f){
                across=across.Normalized;
                Vector3 inward=across*(model==Bagger ? .012f : .010f);
                Vector3 rear=Vector3.Cross(across,Up);
                Vector3 shift=model==Bagger ? rear*.020f-Up*.020f : rear*.016f-Up*.030f;
                if((mask&1)!=0)left+=shift+inward;
                if((mask&2)!=0)right+=shift-inward;
            }
        }
        left=bikeToPed.TransformPoint(left);
        right=bikeToPed.TransformPoint(right);
        // SHVDN Vector3 has a fourth padding lane. Pass six scalar coordinates across the ABI.
        return BikeHandsUpdatePose105(token,mask,weapon ? 1 : 0,left.X,left.Y,left.Z,right.X,right.Y,right.Z);
    }
    [DllImport("GtavxrBikePose105.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int BikeHandsRest105(long token,[In] Matrix[] pose);
    [DllImport("GtavxrBikePose105.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern void BikeHandsEnd105(long token);
    internal void LeaveHands(bool sameMount=false){
        if(!sameMount)lastParkedPitch=float.NaN;
        if(HandsActive){
            if(sameMount)lastParkedPitch=BikeHandsParkedPitch105(handToken);
            BikeHandsEnd105(handToken);
        }
        handToken=0;reportedHandMask=-1;loggedArmMask=0;nextArmSample=Environment.TickCount;
    }
    [DllImport("GtavxrBikePose105.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern float CarWheelTravel105(IntPtr ped,IntPtr car);
    internal float WheelTravelDegrees(Ped ped,Vehicle car){
        if(!latePose)return 0;
        IntPtr module=IntPtr.Zero;
        try{
            module=LoadAdapter();
            return module!=IntPtr.Zero ? CarWheelTravel105(ped.MemoryAddress,car.MemoryAddress) : 0f;
        }catch(IOException){return 0;}
         catch(UnauthorizedAccessException){return 0;}
         catch(EntryPointNotFoundException){return 0;}
         finally{if(module!=IntPtr.Zero)FreeLibrary(module);}
    }
    [DllImport("GtavxrBikePose105.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int CarHandsUpdate105(long token,int held,float px,float py,float pz,
        float ax,float ay,float az,float ux,float uy,float uz,float leftAngle,float rightAngle);

    [DllImport("GtavxrBikePose105.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int CarFreePalms105(long token,[Out] float[] points,out ulong tick);
    internal int FreePalms(float[] points,out ulong tick){
        tick=0;
        if(!HandsActive)return latePose && carPoseAvailable && handToken==0 ? 0 : -1;
        return Math.Max(0,CarFreePalms105(handToken,points,out tick));
    }

    IntPtr carPed,carPointer;
    int carPedModel;
    bool carPoseAvailable=true;
    int[] carHandIndices;
    internal void SuspendCar(){
        if(HandsActive)BikeHandsEnd105(handToken);
        handToken=0;
    }
    internal void ReleaseCar(){
        SuspendCar();
        carHandIndices=null;carPed=carPointer=IntPtr.Zero;carPedModel=0;
    }
    internal void ApplyCar(Ped player,Vehicle car,int held,Vector3 localPivot,Vector3 localAxis,float[] input){
        if(!latePose || !carPoseAvailable)return;
        IntPtr pedPointer=player.MemoryAddress,vehiclePointer=car.MemoryAddress;
        int model=player.Model.Hash;
        if(pedPointer!=carPed || vehiclePointer!=carPointer || model!=carPedModel){
            ReleaseCar();carPed=pedPointer;carPointer=vehiclePointer;carPedModel=model;
        }
        if(pedPointer==IntPtr.Zero || vehiclePointer==IntPtr.Zero)return;
        if(!HandsActive){
            int now=Environment.TickCount;
            if(handToken<0 && unchecked((uint)(now-lastHandAttempt))<1000)return;
            handToken=-1;lastHandAttempt=now;
            if(carHandIndices==null){
                var indices=new int[36];
                for(int h=0;h<2;h++){
                    for(int j=0;j<3;j++)indices[h*18+j]=Function.Call<int>(Hash.GET_PED_BONE_INDEX,player.Handle,tags[3+h*3+j]);
                    for(int d=0;d<15;d++)indices[h*18+3+d]=FingerIndex(player,h,d);
                }
                if(Array.Exists(indices,i=>i<=0))return;
                carHandIndices=indices;
            }
            IntPtr module=IntPtr.Zero;
            try{
                module=LoadAdapter();
                if(module!=IntPtr.Zero)handToken=BikeHandsBegin105(pedPointer,vehiclePointer,carHandIndices);
            }catch(IOException){return;}
             catch(UnauthorizedAccessException){return;}
             catch(EntryPointNotFoundException){carPoseAvailable=false;return;}
             finally{if(module!=IntPtr.Zero)FreeLibrary(module);}
        }
        if(!HandsActive)return;
        var toPed=AffineFrame(car.Matrix)*Matrix.Invert(AffineFrame(player.Matrix));
        Vector3 pivot=toPed.TransformPoint(localPivot);
        Vector3 axis=toPed.TransformVector(localAxis).Normalized;
        Vector3 up=toPed.TransformVector(Up).Normalized;
        try{
            if(CarHandsUpdate105(handToken,held,pivot.X,pivot.Y,pivot.Z,axis.X,axis.Y,axis.Z,
                                 up.X,up.Y,up.Z,input[1],input[2])==0)ReleaseCar();
        }catch(EntryPointNotFoundException){ReleaseCar();carPoseAvailable=false;}
    }

    internal float UpdateHands(Ped player,Vehicle vehicle,uint model,int[] arms,int mask,Vector3 l,Vector3 r,Action<string> log,int leanMode=0,bool weapon=false){
        if(!latePose)return -1;
        if(handToken<0 && unchecked((uint)(Environment.TickCount-lastHandAttempt))<2000)return -1;
        if(!HandsActive){
            foreach(int arm in arms)if(arm<=0)return -1;
            bool firstAttempt=handToken==0;
            lastHandAttempt=Environment.TickCount;
            int[] indices=new int[36];
            for(int h=0;h<2;h++){
                Array.Copy(arms,h*3,indices,h*18,3);
                for(int d=0;d<15;d++)indices[h*18+3+d]=FingerIndex(player,h,d);
            }
            IntPtr module=IntPtr.Zero;
            handToken=-1;
            try{
                module=LoadAdapter();
                if(module!=IntPtr.Zero){
                    handToken=BikeHandsBegin105(player.MemoryAddress,vehicle.MemoryAddress,indices);
                    if(HandsActive)BikeHandsBindSpine105(handToken,Function.Call<int>(Hash.GET_PED_BONE_INDEX,player.Handle,0x5C01),
                        Function.Call<int>(Hash.GET_PED_BONE_INDEX,player.Handle,0x9995),lastParkedPitch);
                    if(HandsActive && restDigits!=null && restModel==player.Model.Hash &&
                       BikeHandsRest105(handToken,restDigits)==1)log("Released fingers use the sampled on-foot hand pose.");
                }
            }catch(IOException e){log(e.Message);}
             catch(UnauthorizedAccessException e){log(e.Message);}
             catch(EntryPointNotFoundException){log("Hand adapter version mismatch.");}
             finally{if(module!=IntPtr.Zero)FreeLibrary(module);}
            if(HandsActive || firstAttempt)log(HandsActive ? "Per-hand finger pose and grip contact active." : "Per-hand finger rig unavailable.");
        }
        if(!HandsActive)return -1;
        Matrix unused;Matrix bikeToPed=Matrix.Invert(RiderToBike(player.Matrix,vehicle.Matrix,out unused));
        var forward=bikeToPed.TransformVector(new Vector3(0,1,0)).Normalized;
        var up=bikeToPed.TransformVector(Up).Normalized;
        BikeHandsLean105(handToken,leanMode,forward.X,forward.Y,forward.Z,up.X,up.Y,up.Z);
        approachVehicle=vehicle.Handle;
        approachToPed=bikeToPed;
        float miss=PublishBars(handToken,model,mask,bikeToPed,l,r,weapon);
        if(reportedHandMask!=mask && miss>=0){
            reportedHandMask=mask;
            if(mask!=0)log(String.Format(CultureInfo.InvariantCulture,"Finger contact mask={0} maximum residual={1:F3} m",mask,miss));
        }
        int armNow=Environment.TickCount;
        if(mask==0)loggedArmMask=0;
        if(armSampleExport && mask!=0 && mask!=loggedArmMask && unchecked(armNow-nextArmSample)>=0){
            nextArmSample=unchecked(armNow+250);
            try{
                if(BikeHandsArmSample105(handToken,ridingArmSample)==(uint)mask){
                    loggedArmMask=mask;
                    log(String.Format(CultureInfo.InvariantCulture,
                        "Held arm geometry mask={0} elbow_bend_deg_L_R={1:F1},{3:F1} elbow_flare_m_L_R={2:F3},{4:F3}",
                        mask,ridingArmSample[0],ridingArmSample[1],ridingArmSample[2],ridingArmSample[3]));
                }
            }catch(EntryPointNotFoundException){armSampleExport=false;}
        }
        return miss;
    }
    // Suite stages the managed script from its mod manifest on every Play. Keep the
    // matching native build inside that script and materialize it once per session.
    internal static string SessionAdapter(string directory){
        if(!bundledAdapter)return Path.Combine(directory,AdapterName);
        string folder=Path.Combine(directory,"rider-"+Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(folder);
        string path=Path.Combine(folder,AdapterName);
        using(var source=typeof(FixedViewRider).Assembly.GetManifestResourceStream(AdapterName))
        using(var output=new FileStream(path,FileMode.CreateNew,FileAccess.Write,FileShare.None))
            source.CopyTo(output);
        return path;
    }
    [DllImport("kernel32.dll", CharSet=CharSet.Unicode, ExactSpelling=true, SetLastError=true)]
    static extern IntPtr LoadLibraryExW(string path,IntPtr file,uint flags);
    [DllImport("kernel32.dll")]
    static extern bool FreeLibrary(IntPtr module);
    [DllImport("GtavxrBikePose105.dll", CallingConvention=CallingConvention.Cdecl)]
    static extern long BikePoseBegin105(IntPtr ped,IntPtr bike,int count,[In] int[] joints);
    [DllImport("GtavxrBikePose105.dll", CallingConvention=CallingConvention.Cdecl)]
    static extern long BikePosePublishGrips105(long token,[In] Matrix[] targets,int heldMask);
    [DllImport("GtavxrBikePose105.dll", CallingConvention=CallingConvention.Cdecl)]
    static extern void BikePoseEnd105(long token);
    [DllImport("GtavxrBikePose105.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern long BikeCyclePublish105(long token,int held,float torso,float neck,float ax,float ay,float az,float fx,float fy,float fz);
    [DllImport("GtavxrBikePose105.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int BikeCycleRead105(long token,[Out] float[] points);
    readonly float[] cyclePoints=new float[12];
    bool cyclePose;
    Vector3 cycleAxis,cycleFace;
    long poseToken,lateApplications;
    readonly Matrix[] renderTargets=new Matrix[15];
    [DllImport("gtavxr_native_openxr.dll", CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrBikeSkinHands1(int vehicle,int enable,[Out] float[] hands);

    internal struct Fit {
        internal float Torso,Neck;
        internal Vector3 Slide;
    }
    const int Pelvis=0,Torso=1,Neck=2,FirstLimb=3;
    // Each limb has a proximal joint, hinge and end joint. The foot and hand subtrees keep their rotations.
    static readonly int[] tags={0x2E28,0x5C01,0x9995,0xB1C5,0xEEEB,0x49D9,0x9D4D,0x6E5C,0xDEAD,
                                0xE39F,0xF9BB,0x3779,0xCA72,0x9000,0xCC4D};
    readonly int[] joints=new int[15];
    readonly float[] hands=new float[32];
    readonly Matrix[] neutralHand=new Matrix[2];
    int freeMask;
    bool leased;
    readonly Matrix[] groupChanges=new Matrix[15];
    // Bike-local targets from a collar-clear riding frame, scoped to this mount.
    readonly Matrix[] ridingRoots=new Matrix[3];
    readonly Vector3[] ridingShoulders=new Vector3[2];
    bool hasRidingTorso,nativeHandUse,usingPhone;
    internal bool UsingRidingTorso {get{return hasRidingTorso && nativeHandUse && !usingPhone;}}
    readonly Vector3[] jointsLocal=new Vector3[15];
    EntityBone[] bones;
    int[] groups,parents;
    Matrix[] native,localPose,written;
    readonly Matrix[] nextPose=new Matrix[15];
    bool[] owned,needed;
    Ped ped;
    Vehicle bike;
    uint rider,bikeModel;
    Fit fit;
    Vector3 leftBar,rightBar,leftPalm,rightPalm;
    int fingersL,fingersR,headIndex,held,started;
    float rearTravel;
    Vector3 neutralEye,faceOnHead;
    Vector3 observedEye,ridingEye;
    int lastEyeUpdate;
    internal bool Active {get{return bike!=null;}}
    internal Fit Solution {get{return fit;}}
    internal bool HeldContact {get;private set;}

    static Vector3 Position(Matrix m){return new Vector3(m.M41,m.M42,m.M43);}
    static readonly Vector3 Right=new Vector3(1,0,0), Up=new Vector3(0,0,1);
    static float Clamp(float x,float lo,float hi){return Math.Max(lo,Math.Min(hi,x));}
    static Matrix Level(Vector3 left,Vector3 right){
        Vector3 lateral=(right-left).Normalized,forward=Vector3.Cross(Up,lateral).Normalized,up=Vector3.Cross(lateral,forward);
        Matrix m=Matrix.Identity;
        m.M11=lateral.X;m.M21=lateral.Y;m.M31=lateral.Z;
        m.M12=forward.X;m.M22=forward.Y;m.M32=forward.Z;
        m.M13=up.X;m.M23=up.Y;m.M33=up.Z;
        return m;
    }
    static Matrix Pitch(float degrees){return Matrix.RotationAxis(Right,degrees*(float)Math.PI/180f);}
    static Matrix Pivot(Vector3 p,Matrix rotation){return Matrix.Translation(-p)*rotation*Matrix.Translation(p);}
    // Intersect the fore/aft seat interval with one arm's reach sphere, keeping
    // lateral and vertical placement fixed. Coordinates are in the bike frame.
    static bool ReachInterval(Vector3 shoulder,Vector3 wrist,float length,ref float low,ref float high){
        Vector3 delta=wrist-shoulder;
        float square=length*length-delta.X*delta.X-delta.Z*delta.Z;
        if(!(square>=0))return false;
        float radius=(float)Math.Sqrt(square);
        low=Math.Max(low,delta.Y-radius);high=Math.Min(high,delta.Y+radius);
        return low<=high;
    }
    internal static bool SolveBicycle(Vector3 spine,Vector3 neck,Vector3 face,Vector3 eye,Vector3 left,Vector3 right,
                                      Vector3 wristL,Vector3 wristR,float lenL,float lenR,out Fit result){
        result=new Fit();
        float faceLength=(face-neck).Length();
        if(!(faceLength>.06f && faceLength<.38f && (spine-neck).Length()>.10f))return false;
        float best=float.PositiveInfinity;
        for(int torso=-45;torso<=45;torso+=3){
            Matrix trunk=Pivot(spine,Pitch(torso));
            Vector3 n=trunk.TransformPoint(neck),a=trunk.TransformPoint(left),b=trunk.TransformPoint(right);
            if(!BikeBodyPose.CollarFits(eye,n,a,b) || !BikeBodyPose.Fits(a,b,eye,wristL,wristR,lenL,lenR) ||
               (a-wristL).Length()>lenL+.012f || (b-wristR).Length()>lenR+.012f)continue;
            Vector3 offset=trunk.TransformVector(face-neck);
            for(int head=-45;head<=45;head+=3){
                Vector3 residual=n+Pitch(head).TransformVector(offset)-eye;
                float score=residual.LengthSquared()+.00000012f*(torso*torso+head*head);
                if(residual.LengthSquared()<=.055f*.055f && residual.Y<=.035f && score<best){
                    best=score;result.Torso=torso;result.Neck=head;
                }
            }
        }
        return best<float.PositiveInfinity;
    }
    internal static bool Solve(Vector3 hip,Vector3 neck,Vector3 face,Vector3 view,Vector3 left,Vector3 right,
                               Vector3 barL,Vector3 barR,float lenL,float lenR,float rearTravel,out Fit result,Vector3? spine=null){
        result=new Fit();
        float span=(right-left).Length(),neckLength=(face-neck).Length();
        if(!(span>.20f && span<.66f && Math.Abs((right-left).Normalized.X)>.65f &&
             neckLength>.06f && neckLength<.38f && lenL>.27f && lenR>.27f && lenL<.86f && lenR<.86f &&
             rearTravel>=0 && (view-hip).Length()<1.1f))return false;
        Matrix level=Level(left,right);
        float defaultTravel=Math.Min(.28f,rearTravel);
        if(SearchSeat(hip,neck,face,view,left,right,barL,barR,lenL,lenR,level,span,defaultTravel,false,out result))return true;
        if(rearTravel>defaultTravel && SearchSeat(hip,neck,face,view,left,right,barL,barR,lenL,lenR,level,span,rearTravel,true,out result))return true;
        return spine.HasValue && SearchSeat(hip,neck,face,view,left,right,barL,barR,lenL,lenR,level,span,rearTravel,false,out result,spine);
    }
    static bool SearchSeat(Vector3 hip,Vector3 neck,Vector3 face,Vector3 view,Vector3 left,Vector3 right,
                           Vector3 barL,Vector3 barR,float lenL,float lenR,Matrix level,float span,float travel,bool extended,out Fit result,Vector3? spine=null){
        result=new Fit();
        double best=double.PositiveInfinity;
        for(int torso=-45;torso<=36;torso+=3){
            Matrix turn=Pivot(hip,level*Pitch(torso));
            Vector3 n=turn.TransformPoint(neck),a=turn.TransformPoint(left),b=turn.TransformPoint(right);
            Vector3 faceOffset=turn.TransformVector(face-neck);
            for(int head=-10;head<=65;head+=5){
                Vector3 predicted=n+Pitch(head).TransformVector(faceOffset);
                Vector3 d=view-predicted;
                Vector3 slide=new Vector3(Clamp(d.X,-.045f,.045f),0,Clamp(d.Z,-.045f,.045f));
                float low=-travel,high=.06f;
                if(extended){
                    high=Math.Min(high,view.Y-n.Y-.14f*span);
                    if(!ReachInterval(a+slide,barL,lenL,ref low,ref high) ||
                       !ReachInterval(b+slide,barR,lenR,ref low,ref high))continue;
                }
                slide.Y=Clamp(d.Y,low,high);
                Vector3 f=predicted+slide,neckBase=n+slide,sl=a+slide,sr=b+slide;
                float bendCost=0;
                if(spine.HasValue){
                    Vector3 pivot=hip+slide,lumbar=turn.TransformPoint(spine.Value)+slide;
                    Matrix lower,upper,headTurn;
                    if(!FollowEye(pivot,lumbar,neckBase,f,view,sl,sr,out lower,out upper,out headTurn))continue;
                    Vector3 newNeck=upper.TransformPoint(neckBase),newFace=headTurn.TransformPoint(f);
                    // Exclude solutions that fold the spine or reverse the neck.
                    float torsoCos=Vector3.Dot((neckBase-lumbar).Normalized,(newNeck-lower.TransformPoint(lumbar)).Normalized);
                    float neckCos=Vector3.Dot((f-neckBase).Normalized,(newFace-newNeck).Normalized);
                    if(!(torsoCos>.65f && neckCos>.5f))continue;
                    bendCost=.04f*(2-torsoCos-neckCos);
                    f=newFace;neckBase=newNeck;sl=upper.TransformPoint(sl);sr=upper.TransformPoint(sr);
                }
                Vector3 residual=f-view;
                if(residual.LengthSquared()>.055f*.055f || residual.Y>.035f ||
                   !BikeBodyPose.CollarFits(view,neckBase,sl,sr) ||
                   view.Z-Math.Max(sl.Z,sr.Z)<.085f ||
                   (sl-barL).Length()>lenL+.012f || (sr-barR).Length()>lenR+.012f)continue;
                // Prefer a little room for a seated lean before relying on head flexion.
                Vector3 eyeToNeck=view-neckBase;
                float margin=Math.Max(0,.30f*span-eyeToNeck.Y)+Math.Max(0,.32f*span-eyeToNeck.Z);
                double score=residual.Length()+margin+bendCost+.008*slide.Length()+.00003*(Math.Abs(torso)+Math.Abs(head));
                if(score<best){best=score;result.Torso=torso;result.Neck=head;result.Slide=slide;}
            }
        }
        return !double.IsPositiveInfinity(best);
    }
    internal static void UpperTransforms(Vector3 hip,Vector3 neck,Vector3 left,Vector3 right,Fit f,out Matrix torso,out Matrix head){
        torso=Pivot(hip,Level(left,right)*Pitch(f.Torso))*Matrix.Translation(f.Slide);
        head=torso*Pivot(torso.TransformPoint(neck),Pitch(f.Neck));
    }
    internal static bool Limb(Vector3 a,Vector3 e,Vector3 w,Vector3 start,Vector3 target,Vector3 fallback,
                              out Vector3 elbow,out Vector3 end){
        elbow=end=Vector3.Zero;
        float upper=(e-a).Length(),lower=(w-e).Length(),distance=(target-start).Length();
        if(!(upper>.05f && upper<.75f && lower>.05f && lower<.75f && distance>.001f && distance<2))return false;
        Vector3 axis=(target-start)/distance;
        float d=Clamp(distance,Math.Abs(upper-lower)+.0001f,upper+lower-.0001f);
        Vector3 oldAxis=(w-a).Normalized;
        Vector3 pole=e-a-oldAxis*Vector3.Dot(e-a,oldAxis);
        pole-=axis*Vector3.Dot(pole,axis);
        if(pole.LengthSquared()<.0001f)pole=fallback-axis*Vector3.Dot(fallback,axis);
        if(pole.LengthSquared()<1e-8f)pole=Vector3.Cross(axis,Math.Abs(axis.Z)<.8f ? Up : Right);
        float along=(upper*upper-lower*lower+d*d)/(2*d);
        elbow=start+axis*along+pole.Normalized*(float)Math.Sqrt(Math.Max(0,upper*upper-along*along));
        end=start+axis*d;return true;
    }
    // Bend about the seated pelvis and the neck, keeping both segment lengths.
    // Arms use the resulting shoulder positions; legs keep their saddle and peg targets.
    internal static bool FollowEye(Vector3 hip,Vector3 spine,Vector3 neck,Vector3 face,Vector3 eye,
                                  Vector3 left,Vector3 right,out Matrix lower,out Matrix trunk,out Matrix head){
        lower=trunk=head=Matrix.Identity;
        if((eye-face).LengthSquared()<1e-7f)return true;
        Vector3 bend,end;
        if(!Limb(hip,neck,face,hip,eye,new Vector3(0,-1,-1),out bend,out end))return false;
        lower=trunk=Segment(hip,neck,hip,bend);
        head=Segment(neck,face,bend,end);
        float span=(right-left).Length();
        float room=Math.Min(eye.Y-bend.Y-.14f*span,eye.Z-bend.Z-.20f*span);
        room=Math.Min(room,eye.Z-Math.Max(trunk.TransformPoint(left).Z,trunk.TransformPoint(right).Z)-.18f*span);
        float flex=Clamp(1-room/(.10f*span),0,1);
        if(flex>0){
            // A rigid torso can push the neck forward when the rider leans back.
            // Flex the lumbar joint to carry the neck with the eyes while keeping the seat.
            Vector3 offset=face-neck;
            float forward=Math.Max(offset.Y,.20f*span);
            float upSquared=offset.LengthSquared()-offset.X*offset.X-forward*forward;
            if(upSquared>0){
                Vector3 wantedNeck=eye-new Vector3(offset.X,forward,(float)Math.Sqrt(upSquared));
                Vector3 lumbar,newNeck;
                wantedNeck=bend+(wantedNeck-bend)*flex;
                if(Limb(hip,trunk.TransformPoint(spine),bend,hip,wantedNeck,new Vector3(0,-1,1),out lumbar,out newNeck)){
                    Matrix upper=Segment(spine,neck,lumbar,newNeck);
                    if((eye-newNeck).LengthSquared()>.001f){
                        lower=Segment(hip,spine,hip,lumbar);
                        trunk=upper;
                        head=Segment(neck,face,newNeck,eye);
                    }
                }
            }
        }
        return true;
    }
    internal void ObserveEye(Vector3 local){
        // Discard recenter jumps and invalid tracking. A moving bike keeps its last
        // parked target because the world-eye and vehicle samples are asynchronous.
        if((local-neutralEye).LengthSquared()<=.25f*.25f)observedEye=local;
    }
    static Matrix Segment(Vector3 pivot,Vector3 end,Vector3 target,Vector3 newEnd){
        Vector3 a=(end-pivot).Normalized,b=(newEnd-target).Normalized,axis=Vector3.Cross(a,b);
        float cos=Clamp(Vector3.Dot(a,b),-1,1);
        if(axis.LengthSquared()<1e-9f && cos<0)axis=Vector3.Cross(a,Math.Abs(a.Z)<.8f ? Up : Right);
        Matrix rotation=axis.LengthSquared()<1e-9f ? Matrix.Identity : Matrix.RotationAxis(axis.Normalized,(float)Math.Acos(cos));
        return Matrix.Translation(-pivot)*rotation*Matrix.Translation(target);
    }
    internal static Matrix WithPadding(Matrix spatial,Matrix original){
        spatial.M14=original.M14;spatial.M24=original.M24;spatial.M34=original.M34;spatial.M44=original.M44;
        return spatial;
    }
    static Matrix Skin(Matrix bone,Matrix change){
        return WithPadding(AffineFrame(bone)*change,bone);
    }
    internal static bool TryJointPose(Matrix original,Matrix target,Matrix targetParent,out Matrix pose){
        pose=original;
        float det=targetParent.Determinant();
        if(!(Math.Abs(det)>1e-7f) || float.IsInfinity(det))return false;
        Matrix local=target*Matrix.Invert(targetParent);
        // All twelve spatial fields must be finite before any write is committed.
        float sum=local.M11+local.M12+local.M13+local.M21+local.M22+local.M23+
                  local.M31+local.M32+local.M33+local.M41+local.M42+local.M43;
        if(float.IsNaN(sum) || float.IsInfinity(sum))return false;
        pose=WithPadding(local,original);return true;
    }
    int Index(int tag){return Function.Call<int>(Hash.GET_PED_BONE_INDEX,ped.Handle,tag);}
    internal Action<string> CoordinateTrace;
    static string XYZ(Vector3 v){
        return String.Format(CultureInfo.InvariantCulture,"{0:R},{1:R},{2:R}",v.X,v.Y,v.Z);
    }
    static string MatrixRows(Matrix m){
        return String.Format(CultureInfo.InvariantCulture,
            "{0:R},{1:R},{2:R},{3:R}/{4:R},{5:R},{6:R},{7:R}/{8:R},{9:R},{10:R},{11:R}/{12:R},{13:R},{14:R},{15:R}",
            m.M11,m.M12,m.M13,m.M14,m.M21,m.M22,m.M23,m.M24,
            m.M31,m.M32,m.M33,m.M34,m.M41,m.M42,m.M43,m.M44);
    }
    internal static Matrix AffineFrame(Matrix frame){
        // Entity frames carry GTA metadata in the fourth column. The Bati rider's M44 can be NaN.
        frame.M14=frame.M24=frame.M34=0;
        frame.M44=1;
        return frame;
    }
    internal static Matrix RiderToBike(Matrix riderFrame,Matrix bikeFrame,out Matrix worldToBike){
        worldToBike=Matrix.Invert(AffineFrame(bikeFrame));
        return AffineFrame(riderFrame)*worldToBike;
    }
    internal static string ShoulderTrace(int index,Matrix bone,Matrix riderFrame,Matrix bikeFrame,
                                         Matrix bikeInverse,Matrix toBike,Vector3 fitted,Vector3 world,Vector3 local){
        Vector3 raw=Position(bone);
        // Shadow calculation only. Compare it with both the actual fitter and GTA on this tick.
        Matrix affineBike=AffineFrame(bikeFrame);
        Matrix affineRider=AffineFrame(riderFrame);
        Vector3 affine=(affineRider*Matrix.Invert(affineBike)).TransformPoint(raw);
        return "shoulder_trace tag=B1C5 index="+index+" palette_xyz="+XYZ(raw)+
            " fit_xyz="+XYZ(fitted)+" native_world="+XYZ(world)+" native_bike="+XYZ(local)+
            " affine_xyz="+XYZ(affine)+" rider_frame="+MatrixRows(riderFrame)+
            " bike_frame="+MatrixRows(bikeFrame)+" bike_inverse="+MatrixRows(bikeInverse)+
            " rider_to_bike="+MatrixRows(toBike);
    }
    internal string Reason {get;private set;}
    bool Reject(string reason){Reason=reason;return false;}
    bool Ancestor(int ancestor,int joint){
        while(joint>ancestor)joint=parents[joint];
        return joint==ancestor;
    }
    bool Bind(int torsoIndex=-1){
        var collection=((Entity)ped).Bones;int count=collection.Count;
        if(count<=0 || count>1024)return Reject("bone count "+count);
        int[] roots=new int[count];parents=new int[count];
        for(int i=0;i<tags.Length;i++){
            int j=i==Torso && torsoIndex>0 ? torsoIndex : Index(tags[i]);if(j<=0 || j>=count || roots[j]!=0)return Reject("bone tag "+tags[i].ToString("X4")+" index "+j+" count "+count);
            joints[i]=j;roots[j]=i+1;
        }
        fingersL=Index((int)Bone.SkelLeftFinger20);fingersR=Index((int)Bone.SkelRightFinger20);
        if(fingersL<=0 || fingersR<=0 || fingersL>=count || fingersR>=count)return Reject("finger indices "+fingersL+","+fingersR);
        headIndex=Index(0x796E);
        if(headIndex<=0 || headIndex>=count)return Reject("head index "+headIndex);
        bones=new EntityBone[count];groups=new int[count];native=new Matrix[count];localPose=new Matrix[count];
        written=new Matrix[count];owned=new bool[count];needed=new bool[count];
        needed[headIndex]=needed[fingersL]=needed[fingersR]=true;
        foreach(int index in joints)needed[index]=true;
        for(int i=count-1;i>=0;i--)if(needed[i]){
            bones[i]=collection[i];int parent=i==0 ? -1 : bones[i].Parent.Index;
            if(i!=0 && (parent<0 || parent>=i))return Reject("invalid parent "+parent+" for "+i);
            parents[i]=parent;
            if(parent>=0)needed[parent]=true;
        }
        for(int i=0;i<count;i++)if(needed[i])
            groups[i]=roots[i]!=0 ? roots[i]-1 : parents[i]<0 ? -1 : groups[parents[i]];
        return groups[headIndex]==Neck && groups[fingersL]==5 && groups[fingersR]==8 || Reject("bone hierarchy head="+headIndex+" wrists="+groups[fingersL]+","+groups[fingersR]);
    }
    internal void Release(){
        hasRidingTorso=nativeHandUse=usingPhone=false;
        if(bike==null)return;
        if(poseToken>0)BikePoseEnd105(poseToken);
        poseToken=lateApplications=0;cyclePose=false;
        if(leased)GtavxrBikeSkinHands1(bike.Handle,0,hands);
        leased=false;freeMask=0;HeldContact=false;
        if(bones!=null && ped.Exists() && (uint)ped.Model.Hash==rider)
            foreach(int i in joints)if(owned[i]){
                Matrix current=bones[i].PoseMatrix;
                if(AffineFrame(current).Equals(AffineFrame(written[i])))bones[i].PoseMatrix=WithPadding(localPose[i],current);
            }
        bones=null;ped=null;bike=null;
    }
    void Read(Matrix toBike){
        for(int i=0;i<bones.Length;i++)if(needed[i]){
            Matrix current=bones[i].PoseMatrix;
            localPose[i]=owned[i] && AffineFrame(current).Equals(AffineFrame(written[i]))
                ? WithPadding(localPose[i],current) : current;
            native[i]=AffineFrame(localPose[i]);
            if(parents[i]>=0)native[i]*=native[parents[i]];
        }
        for(int j=0;j<joints.Length;j++)jointsLocal[j]=toBike.TransformPoint(Position(native[joints[j]]));
    }
    float NativeJointError(int joint){
        Vector3 w=Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE,ped.Handle,joints[joint]);
        Vector3 gta=Function.Call<Vector3>(Hash.GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS,bike.Handle,w.X,w.Y,w.Z);
        return (jointsLocal[joint]-gta).Length();
    }
    internal bool Start(Ped player,Vehicle vehicle,Vector3 face,Vector3 eyes,float[] lengths,Vector3 gl,Vector3 gr,int now,bool bicycle=false,int[] restoredAngles=null){
        Release();ped=player;bike=vehicle;rider=(uint)ped.Model.Hash;bikeModel=(uint)bike.Model.Hash;
        if(!Bind()){Release();return false;}
        Matrix frame=bike.Matrix, riderFrame=ped.Matrix, bikeInverse;
        Matrix toBike=RiderToBike(riderFrame,frame,out bikeInverse);
        Read(toBike);
        // Estimate the held wrist from the actual bar and this hand's wrist-to-knuckle offset.
        Vector3 wl=gl-(toBike.TransformPoint(Position(native[fingersL]))-jointsLocal[5])*.5f;
        Vector3 wr=gr-(toBike.TransformPoint(Position(native[fingersR]))-jointsLocal[8])*.5f;
        float lenL=(jointsLocal[4]-jointsLocal[3]).Length()+(jointsLocal[5]-jointsLocal[4]).Length();
        float lenR=(jointsLocal[7]-jointsLocal[6]).Length()+(jointsLocal[8]-jointsLocal[7]).Length();
        float leftReach=Math.Min(lenL,lengths[3]),rightReach=Math.Min(lenR,lengths[7]);
        if(bicycle){
            Matrix neck=native[joints[Neck]]*toBike;
            if(!latePose || !(Math.Abs(neck.Determinant())>.001f) || !(NativeJointError(3)<=.025f && NativeJointError(6)<=.025f)){
                Release();return Reject("mounted skeleton and shoulder coordinates unavailable");
            }
            cycleAxis=Matrix.Invert(toBike).TransformVector(Right).Normalized;
            cycleFace=neck.InverseTransformPoint(face);
            float distance=(face-jointsLocal[Neck]).Length();
            if(!(distance>.06f && distance<.38f)){Release();return Reject("face and neck coordinates unavailable");}
            if(restoredAngles!=null)fit=new Fit{Torso=restoredAngles[0],Neck=restoredAngles[1]};
            else if(!SolveBicycle(jointsLocal[Torso],jointsLocal[Neck],face,eyes,jointsLocal[3],jointsLocal[6],
                                  wl,wr,leftReach,rightReach,out fit)){
                Release();return Reject("no spine and neck angle meets the eye, collar and reach checks");
            }
            cyclePose=true;
            return BeginPose(now);
        }
        int front=Function.Call<int>(Hash.GET_ENTITY_BONE_INDEX_BY_NAME,bike.Handle,"seat_f");
        int rear=Function.Call<int>(Hash.GET_ENTITY_BONE_INDEX_BY_NAME,bike.Handle,"seat_r");
        float travel=0;
        if(front>=0 && rear>=0 && front!=rear){
            Vector3 f=Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE,bike.Handle,front);
            Vector3 r=Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE,bike.Handle,rear);
            travel=Math.Max(0,frame.InverseTransformPoint(f).Y-frame.InverseTransformPoint(r).Y);
        }
        bool fits=false;
        string testedSpines="";
        // Prefer a fit which reaches the bars with normal limb lengths. The late
        // hand pass can bridge a remaining gap if only an eye/seat fit is possible.
        for(int attempt=0;attempt<(latePose ? 2 : 1) && !fits;++attempt){
            Vector3 targetL=attempt==0 ? wl : jointsLocal[5],targetR=attempt==0 ? wr : jointsLocal[8];
            fits=Solve(jointsLocal[Pelvis],jointsLocal[Neck],face,eyes,jointsLocal[3],jointsLocal[6],
                       targetL,targetR,leftReach,rightReach,travel,out fit,jointsLocal[Torso]);
            if(fits)break;
            testedSpines=joints[Torso]+"="+XYZ(jointsLocal[Torso]);
            for(int joint=parents[joints[Neck]];joint>joints[Torso];joint=parents[joint]){
                if(!Ancestor(joint,joints[3]) || !Ancestor(joint,joints[6]))continue;
                Vector3 pivot=toBike.TransformPoint(Position(native[joint]));
                testedSpines+=" "+joint+"="+XYZ(pivot);
                if(!Solve(jointsLocal[Pelvis],jointsLocal[Neck],face,eyes,jointsLocal[3],jointsLocal[6],
                          targetL,targetR,leftReach,rightReach,travel,out fit,pivot))continue;
                if(!Bind(joint)){Release();return false;}
                Read(toBike);fits=true;break;
            }
        }
        if(!fits){
            if(CoordinateTrace!=null){
                int shoulder=joints[FirstLimb];
                Vector3 world=Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE,ped.Handle,shoulder);
                Vector3 local=Function.Call<Vector3>(Hash.GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS,bike.Handle,world.X,world.Y,world.Z);
                CoordinateTrace(ShoulderTrace(shoulder,bones[shoulder].RelativeMatrix,riderFrame,frame,bikeInverse,toBike,jointsLocal[FirstLimb],world,local)+
                    " joint_local="+MatrixRows(localPose[shoulder])+" rebuilt_object_xyz="+XYZ(Position(native[shoulder])));
                CoordinateTrace=null;
            }
            Reason=String.Format(CultureInfo.InvariantCulture,"geometry hip={0} neck={1} face={2} eye={3} shoulders={4}/{5} wrists={6}/{7} lengths={8:F3}/{9:F3} travel={10:F3}",jointsLocal[0],jointsLocal[2],face,eyes,jointsLocal[3],jointsLocal[6],wl,wr,lenL,lenR,travel)+" spine_pivots="+testedSpines;
            Release();return false;}
        float referenceError=Math.Max(NativeJointError(Pelvis),Math.Max(NativeJointError(3),NativeJointError(6)));
        if(!(referenceError<=.025f)){
            Reason="Palette and GTA disagree on pelvis or shoulders, error metres "+referenceError.ToString("R",CultureInfo.InvariantCulture);
            Release();return false;
        }
        // Keep each accepted fit inside the same saddle and reach envelope at runtime.
        rearTravel=Math.Max(Math.Min(.28f,travel),-fit.Slide.Y);neutralEye=observedEye=ridingEye=eyes;lastEyeUpdate=now;
        Matrix headBasis=Skin(native[headIndex],toBike);
        headBasis.M14=headBasis.M24=headBasis.M34=0;headBasis.M44=1;
        if(!(Math.Abs(headBasis.Determinant())>1e-5f)){
            // Some first-person models collapse the head bone. Its neck still carries the collar.
            headIndex=joints[Neck];
            headBasis=Skin(native[headIndex],toBike);
            headBasis.M14=headBasis.M24=headBasis.M34=0;headBasis.M44=1;
            if(!(Math.Abs(headBasis.Determinant())>1e-5f)){Reason="collapsed head and neck";Release();return false;}
        }
        faceOnHead=headBasis.InverseTransformPoint(face);
        return BeginPose(now);
    }
    bool BeginPose(int now){
        if(latePose){
            IntPtr module=IntPtr.Zero;
            try{
                if(Marshal.SizeOf(typeof(Matrix))!=64){Reason="unexpected rider matrix size";Release();return false;}
                module=LoadAdapter();
                if(module==IntPtr.Zero){Reason="mounted pose adapter load error "+Marshal.GetLastWin32Error();Release();return false;}
                poseToken=BikePoseBegin105(ped.MemoryAddress,bike.MemoryAddress,bones.Length,joints);
            }catch(DllNotFoundException){Reason="mounted pose adapter unavailable";Release();return false;}
             catch(IOException e){Reason="mounted pose adapter staging: "+e.Message;Release();return false;}
             catch(UnauthorizedAccessException e){Reason="mounted pose adapter staging: "+e.Message;Release();return false;}
             catch(EntryPointNotFoundException){Reason="mounted pose adapter ABI mismatch";Release();return false;}
             finally{if(module!=IntPtr.Zero)FreeLibrary(module);}
            if(poseToken<=0){Reason="mounted pose binding rejected "+poseToken;Release();return false;}
        }
        started=now;return true;
    }
    internal void Bars(int mask,Vector3 gl,Vector3 gr,bool nativeHand=false,bool phone=false){
        held=mask;leftBar=gl;rightBar=gr;nativeHandUse=nativeHand;usingPhone=phone;
    }
    internal static Matrix ChangeToRidingRoot(Matrix animated,Matrix riding){
        return Matrix.Invert(animated)*riding;
    }
    internal bool CycleViewFits(Vector3 eye){
        if(!cyclePose || unchecked((uint)(Environment.TickCount-started))<350 || BikeCycleRead105(poseToken,cyclePoints)!=1)return false;
        Matrix unused;Matrix toBike=RiderToBike(ped.Matrix,bike.Matrix,out unused);
        Vector3 face=CyclePoint(toBike,0),neck=CyclePoint(toBike,3);
        return (eye-face).Length()<=.0551f && BikeBodyPose.CollarFits(eye,neck,CyclePoint(toBike,6),CyclePoint(toBike,9));
    }
    Vector3 CyclePoint(Matrix frame,int offset){
        return frame.TransformPoint(new Vector3(cyclePoints[offset],cyclePoints[offset+1],cyclePoints[offset+2]));
    }
    internal bool Apply(){
        if(!Active)return false;
        if(!ped.Exists() || !bike.Exists() || (uint)ped.Model.Hash!=rider || (uint)bike.Model.Hash!=bikeModel ||
           Function.Call<int>(Hash.GET_PED_IN_VEHICLE_SEAT,bike.Handle,-1,false)!=ped.Handle){Release();return false;}
        if(cyclePose){
            float radians=(float)(Math.PI/180)*Clamp(unchecked((uint)(Environment.TickCount-started))/300f,0,1);
            return BikeCyclePublish105(poseToken,held,fit.Torso*radians,fit.Neck*radians,
                cycleAxis.X,cycleAxis.Y,cycleAxis.Z,cycleFace.X,cycleFace.Y,cycleFace.Z)>=0;
        }
        bool hostWrists=latePose && HandsActive;
        int tracked;
        try{tracked=hostWrists ? 0 : GtavxrBikeSkinHands1(bike.Handle,1,hands);
            if(hostWrists && leased)GtavxrBikeSkinHands1(bike.Handle,0,hands);
        }
        catch(EntryPointNotFoundException){Release();return false;}
        if(tracked<0){Release();return false;}
        leased=!hostWrists;
        int free=tracked & ~held;
        Matrix frame=bike.Matrix,worldToBike;
        Matrix toBike=RiderToBike(ped.Matrix,frame,out worldToBike),toPed=Matrix.Invert(toBike);
        Read(toBike);
        float blend=Clamp(unchecked((uint)(Environment.TickCount-started))/300f,0,1);
        Matrix level=Level(jointsLocal[3],jointsLocal[6]);
        Matrix rotation=Matrix.RotationQuaternion(Quaternion.Slerp(Quaternion.Identity,Quaternion.RotationMatrix(level),blend))*Pitch(fit.Torso*blend);
        groupChanges[Torso]=Pivot(jointsLocal[Pelvis],rotation)*Matrix.Translation(fit.Slide*blend);
        groupChanges[Pelvis]=groupChanges[Torso];
        groupChanges[Neck]=groupChanges[Torso]*Pivot(groupChanges[Torso].TransformPoint(jointsLocal[Neck]),Pitch(fit.Neck*blend));
        Matrix headBone=Skin(native[headIndex],toBike);
        headBone.M14=headBone.M24=headBone.M34=0;headBone.M44=1;
        Vector3 faceNow=groupChanges[Neck].TransformPoint(headBone.TransformPoint(faceOnHead));
        Vector3 residual=neutralEye-faceNow;
        // Counter small changes in the base animation within the same saddle envelope.
        // The target is the parked bike-local calibration. Later headset motion remains room scale.
        Vector3 slide=fit.Slide*blend, desired=slide+residual*blend;
        Vector3 add=new Vector3(Clamp(desired.X,-.045f,.045f),Clamp(desired.Y,-rearTravel,.06f),Clamp(desired.Z,-.045f,.045f))-slide;
        for(int g=Pelvis;g<=Neck;g++)groupChanges[g]*=Matrix.Translation(add);
        faceNow+=add;
        int now=Environment.TickCount;
        float dt=Clamp(unchecked((uint)(now-lastEyeUpdate))*.001f,0,.1f);
        lastEyeUpdate=now;
        ridingEye+=(observedEye-ridingEye)*(1f-(float)Math.Exp(-dt/.065f));
        if(blend>=1){
            Vector3 hip=groupChanges[Pelvis].TransformPoint(jointsLocal[Pelvis]);
            Vector3 neckBase=groupChanges[Neck].TransformPoint(jointsLocal[Neck]);
            Matrix lower,trunk,headTurn;
            if(FollowEye(hip,groupChanges[Torso].TransformPoint(jointsLocal[Torso]),neckBase,faceNow,ridingEye,
                         groupChanges[Torso].TransformPoint(jointsLocal[3]),groupChanges[Torso].TransformPoint(jointsLocal[6]),out lower,out trunk,out headTurn)){
                groupChanges[Pelvis]*=lower;
                groupChanges[Torso]*=trunk;
                groupChanges[Neck]*=headTurn;
                faceNow=headTurn.TransformPoint(faceNow);
            }
        }
        leftPalm=(toBike.TransformPoint(Position(native[fingersL]))-jointsLocal[5])*.5f;
        rightPalm=(toBike.TransformPoint(Position(native[fingersR]))-jointsLocal[8])*.5f;
        bool fitted=blend>=1 && (ridingEye-faceNow).Length()<=.0551f &&
            BikeBodyPose.CollarFits(ridingEye,groupChanges[Neck].TransformPoint(jointsLocal[Neck]),
                groupChanges[Torso].TransformPoint(jointsLocal[3]),groupChanges[Torso].TransformPoint(jointsLocal[6]));
        HeldContact=held==3 && fitted;
        if(!nativeHandUse && fitted && (held==3 || !hasRidingTorso)){
            for(int j=Pelvis;j<=Neck;j++)ridingRoots[j]=native[joints[j]]*toBike*groupChanges[j];
            for(int h=0;h<2;h++)ridingShoulders[h]=groupChanges[Torso].TransformPoint(jointsLocal[FirstLimb+3*h]);
            hasRidingTorso=true;
        }
        // The drive-by animation can move the whole spine forward even with the same
        // saddle fit. Keep the last fitted roots in bike space while the arms animate.
        bool anchor=UsingRidingTorso;
        if(anchor){
            for(int j=Pelvis;j<=Neck;j++)if(!(Math.Abs((native[joints[j]]*toBike).Determinant())>1e-5f))anchor=false;
            if(anchor)for(int j=Pelvis;j<=Neck;j++)groupChanges[j]=ChangeToRidingRoot(native[joints[j]]*toBike,ridingRoots[j]);
        }
        for(int limb=0;limb<4;limb++){
            int j=FirstLimb+limb*3;
            Matrix proximal=groupChanges[limb<2 ? Torso : Pelvis];
            if(anchor && limb<2)
                proximal*=Matrix.Translation(ridingShoulders[limb]-proximal.TransformPoint(jointsLocal[j]));
            if(latePose && limb<2 && (hostWrists || (held&(1<<limb))!=0)){
                // The native pass solves this arm against GTA's final animated wrist.
                groupChanges[j]=proximal;
                groupChanges[j+1]=groupChanges[j+2]=Matrix.Identity;
                continue;
            }
            Vector3 a=jointsLocal[j],e=jointsLocal[j+1],w=jointsLocal[j+2],target=w;
            Vector3 start=proximal.TransformPoint(a);
            Matrix wristTurn=Matrix.Identity;
            if(limb<2){
                if((held&(1<<limb))!=0)target=limb==0 ? leftBar-leftPalm : rightBar-rightPalm;
                else if((tracked&(1<<limb))!=0){
                    int k=limb*16;
                    target=frame.InverseTransformPoint(new Vector3(hands[k+12],hands[k+13],hands[k+14]));
                    Matrix controller=Matrix.Identity;
                    controller.M11=hands[k];controller.M12=hands[k+1];controller.M13=hands[k+2];
                    controller.M21=hands[k+4];controller.M22=hands[k+5];controller.M23=hands[k+6];
                    controller.M31=hands[k+8];controller.M32=hands[k+9];controller.M33=hands[k+10];
                    controller*=worldToBike;
                    controller.M41=controller.M42=controller.M43=0;
                    if((freeMask&(1<<limb))==0)neutralHand[limb]=Matrix.Invert(controller);
                    wristTurn=neutralHand[limb]*controller;
                }
            }
            Vector3 pole=limb<2 ? new Vector3(limb==0 ? -1 : 1,0,-.5f) : new Vector3(0,1,0);
            Vector3 elbow,end;
            if(!Limb(a,e,w,start,target,pole,out elbow,out end)){Release();return false;}
            if(limb<2 && (end-target).Length()>.025f)HeldContact=false;
            groupChanges[j]=Segment(a,e,start,elbow);groupChanges[j+1]=Segment(e,w,elbow,end);
            groupChanges[j+2]=Pivot(w,wristTurn)*Matrix.Translation(end-w);
        }
        freeMask=free;
        for(int g=0;g<groupChanges.Length;g++)groupChanges[g]=toBike*groupChanges[g]*toPed;
        if(latePose){
            for(int j=0;j<joints.Length;j++)renderTargets[j]=native[joints[j]]*groupChanges[j];
            lateApplications=BikePosePublishGrips105(poseToken,renderTargets,hostWrists ? 3 : held);
            if(lateApplications<0){Reason="mounted pose publication rejected "+lateApplications;Release();return false;}
            return true;
        }
        // GTA regenerates the global palette from the parent-local pose array.
        // Descendants inherit their group's transform. Write only the joints where it starts.
        for(int j=0;j<joints.Length;j++){
            int i=joints[j],parent=parents[i],parentGroup=groups[parent];
            Matrix parentTarget=native[parent];
            if(parentGroup>=0)parentTarget*=groupChanges[parentGroup];
            if(!TryJointPose(localPose[i],native[i]*groupChanges[j],parentTarget,out nextPose[j])){
                Release();return false;
            }
        }
        for(int j=0;j<joints.Length;j++){
            int i=joints[j];
            bones[i].PoseMatrix=nextPose[j];written[i]=nextPose[j];owned[i]=true;
        }
        return true;
    }
}

// Gentle on-foot contact with a standing human. The collision volumes follow the
// animated skeleton. Props and ragdolls continue through GTA's physical hand path.
[ScriptAttributes(NoScriptThread=true)]
public sealed class GtavxrPedTouch : Script {
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrReadPedHands1([Out] float[] sample);
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern void GtavxrSetPedHands1(int mask,[In] float[] delta);
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrFootSqueeze1([Out] float[] strength);
    [DllImport("GtavxrBikePose105.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int FootHandsProbeOffsets105([Out] float[] offsets);
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern void GtavxrPalmImpact1(uint hand);
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern void GtavxrPedDamageImpact1(uint hand);
    bool impactExport=true,damageExport=true;
    struct StrokeSample {
        public Vector3 start,end;
        public int time;
    }
    sealed class HandTravel {
        readonly StrokeSample[] strokes=new StrokeSample[48];
        int cursor,previousTime;
        Vector3 previous,relative;
        public void Clear(){if(previousTime!=0)Array.Clear(strokes,0,strokes.Length);previousTime=0;}
        public void Sample(Vector3 point,Vector3 root,int now,int time){
            uint dt=unchecked((uint)(now-previousTime));
            Vector3 local=point-root,move=local-relative;
            if(previousTime!=0 && dt>0 && dt<=120 && move.LengthSquared()>.00000016f*dt*dt && move.LengthSquared()<.55f*.55f){
                strokes[cursor]=new StrokeSample{start=previous,end=point,time=time};
                cursor=(cursor+1)%strokes.Length;
            }
            previous=point;relative=local;previousTime=now;
        }
        public float Score(Vector3 hit,int time,float reach){
            float best=float.MaxValue;
            foreach(var s in strokes){
                int age=unchecked(time-s.time);
                if(s.time==0 || age< -65 || age>250)continue;
                float distance=(Closest(hit,s.start,s.end)-hit).Length();
                if(distance<reach)best=Math.Min(best,distance+.00065f*Math.Abs(age));
            }
            return best;
        }
    }
    readonly HandTravel[] strokes={new HandTravel(),new HandTravel()};
    static readonly Ped[] emptyWatch=new Ped[0];
    Ped[] damageWatch=emptyWatch,priorWatch=emptyWatch;
    readonly int[] damageVictim=new int[32],damageTime=new int[32];
    int damageCheck,damageSlot;
    bool DamageSeen(int victim,int time){
        for(int i=0;i<damageVictim.Length;i++)if(damageVictim[i]==victim && damageTime[i]==time)return true;
        return false;
    }
    void MatchDamage(Ped player,int now){
        if(unchecked((uint)(now-damageCheck))<45)return;
        damageCheck=now;
        int time=Game.GameTime;
        for(int pass=0;pass<2;pass++){
            foreach(Ped victim in pass==0?damageWatch:priorWatch){
                if(victim==null || victim.Handle==player.Handle || !victim.Exists())continue;
                if(pass!=0 && Array.IndexOf(damageWatch,victim)>=0)continue;
                foreach(var hit in victim.DamageRecords){
                    if(unchecked((uint)(time-hit.GameTime))>400 || (uint)hit.WeaponHash!=0xA2719263u ||
                       DamageSeen(victim.Handle,hit.GameTime))continue;
                    var attacker=hit.Attacker;
                    if(attacker==null || attacker.Handle!=player.Handle)continue;
                    damageVictim[damageSlot]=victim.Handle;damageTime[damageSlot]=hit.GameTime;
                    damageSlot=(damageSlot+1)%damageVictim.Length;
                    if(PhysicalMeleeAudio.ButtonMelee(player))continue;
                    // GTA owns the hit. Hand attribution only selects the controller.
                    // Use the damaged bone before falling back to nearby body landmarks.
                    float left=float.MaxValue,right=float.MaxValue;
                    using(var bone=new OutputArgument()){
                        if(Function.Call<bool>(Hash.GET_PED_LAST_DAMAGE_BONE,victim,bone)){
                            var point=Bone(victim,bone.GetResult<int>());
                            left=strokes[0].Score(point,hit.GameTime,.50f);
                            right=strokes[1].Score(point,hit.GameTime,.50f);
                        }
                    }
                    if(left==float.MaxValue && right==float.MaxValue){
                        foreach(int joint in damageJoints){
                            var point=Bone(victim,joint);
                            left=Math.Min(left,strokes[0].Score(point,hit.GameTime,.45f));
                            right=Math.Min(right,strokes[1].Score(point,hit.GameTime,.45f));
                        }
                    }
                    int hand=Math.Abs(left-right)<.01f?-1:left<right?0:1;
                    if(hand<0)hand=PhysicalMeleeAudio.ContactHand(player.Handle,victim.Handle,now);
                    PhysicalMeleeAudio.PedSound(player,hand,victim.Handle,true);
                    if(hand<0)continue;
                    PhysicalMeleeAudio.Contact(hand,player.Handle,victim.Handle,now);
                    if(damageExport)try{GtavxrPedDamageImpact1((uint)hand);}
                    catch(EntryPointNotFoundException){damageExport=false;}
                }
            }
        }
    }
    static readonly int[] damageJoints={0x796e,0x60f2,0x2e28,0x49d9,0xdead,0xf9bb,0x9000};

    static readonly int[] joints={0xb1c5,0xeeeb,0x49d9,0x9d4d,0x6e5c,0xdead,0x2e28,0x60f2,0x796e};
    static readonly int[] first={0,1,3,4,6,7,7,7},last={1,2,4,5,7,8,0,3};
    // Limb radii provide a fallback for animated bones that GTA omits from its trace.
    static readonly float[] radius={.062f,.047f,.062f,.047f,.135f,.09f,.075f,.075f};
    static readonly int[,] distal=DigitIds(2),middle=DigitIds(1);
    static int[,] DigitIds(int link){
        var ids=new int[2,5];
        for(int h=0;h<2;h++)for(int d=0;d<5;d++)
            ids[h,d]=(int)(GTA.Bone)Enum.Parse(typeof(GTA.Bone),(h==0?"SkelLeftFinger":"SkelRightFinger")+d+link);
        return ids;
    }
    struct Surface {
        public Vector3 point,normal;
        public int entity,part;
        public float Gap(Vector3 p){return Vector3.Dot(p-point,normal);}
    }
    // A local patch of an observed wall or tabletop. Positive gap is free space.
    internal static bool FlatPad(Vector3 point,Vector3 hit,Vector3 normal,out float penetration){
        Vector3 d=point-hit;
        float gap=Vector3.Dot(d,normal);
        penetration=.006f-gap;
        return (normal.Z>.92f || Math.Abs(normal.Z)<.18f) && gap<.085f && gap>-.40f &&
            (d-normal*gap).LengthSquared()<.085f*.085f;
    }
    sealed class Trace {
        public ShapeTestHandle query;
        public Vector3 start,dir,hitDirection;
        public float length;
        public bool pending,hit;
        public bool flatOnly,frontSeen;
        public int when;
        public Surface surface;
        public Vector3 entityOrigin;
        public void Update(Ped player,Ped target,Vector3 point,Vector3 approach,bool request,int now){
            if(pending){
                ShapeTestResult result;
                var status=query.GetResult(out result);
                pending=(int)status==1;
                // Near() expires the previous face after 100 ms. A single missed async
                // result should not drop the contact or require a fresh approach from outside.
                if((int)status==2 && result.DidHit){
                    Vector3 relative=result.HitPosition-start;
                    float t=Vector3.Dot(relative,dir);
                    Vector3 normal=result.SurfaceNormal;
                    Entity entity;
                    result.TryGetHitEntity(out entity);
                    bool npc=target!=null && entity!=null && entity.Handle==target.Handle;
                    // Let the game's pickup system own movable props.
                    if(t>=-.005f && t<=length+.005f && (relative-dir*t).LengthSquared()<.0004f &&
                       normal.LengthSquared()>.8f && normal.LengthSquared()<1.2f &&
                       Vector3.Dot(dir,normal)<-.08f &&
                       (npc || entity==null || (entity.EntityType==EntityType.Prop && (entity.IsPositionFrozen || (entity.IsStatic && !Function.Call<bool>(Hash.IS_ENTITY_A_MISSION_ENTITY,entity)))))){
                        normal.Normalize();
                        if(flatOnly && (surface.entity!=(entity==null?0:entity.Handle) ||
                            Vector3.Dot(surface.normal,normal)<.97f || Math.Abs(Vector3.Dot(result.HitPosition-surface.point,normal))>.025f))
                            frontSeen=false;
                        surface=new Surface{point=result.HitPosition,normal=normal,entity=entity==null?0:entity.Handle,part=-1};
                        entityOrigin=npc?target.Position:Vector3.Zero;
                        hit=true;when=now;hitDirection=dir;
                    }
                }
            }
            if(!request || pending)return;
            dir=approach;start=point-dir*.52f;length=.66f;
            query=ShapeTest.StartTestLOSProbe(start,start+dir*length,(IntersectFlags)(1|8|16),player,(ShapeTestOptions)7);
            pending=!query.IsRequestFailed;
        }
        public bool FlatNear(Vector3 raw,Vector3 previous,bool havePrevious,int now,out Surface s){
            bool near=Near(raw,null,now,out s);
            if(!near)return false;
            float gap=s.Gap(raw);
            if(gap>=-.010f || (havePrevious && s.Gap(previous)>=0))frontSeen=true;
            return frontSeen;
        }
        public bool Near(Vector3 point,Ped target,int now,out Surface s){
            s=surface;
            if(!hit || unchecked((uint)(now-when))>100)return false;
            if(target!=null && s.entity==target.Handle)s.point+=target.Position-entityOrigin;
            Vector3 d=point-s.point;float depth=Vector3.Dot(d,s.normal);
            float rayDepth=Vector3.Dot(d,hitDirection);
            return depth<.11f && depth>-.42f && (d-hitDirection*rayDepth).LengthSquared()<.07f*.07f;
        }
    }
    sealed class Hand {
        public readonly Trace[] traces=new Trace[7];
        public readonly Trace table=new Trace{flatOnly=true},wall=new Trace{flatOnly=true};
        public bool haveLead;public Vector3 previousLead;
        public int lastFlatLog;
        public readonly Surface[] surfaces=new Surface[7],entry=new Surface[2];
        public readonly Vector3[] origin=new Vector3[2];
        public int anchored;
        public readonly Vector3[] pad=new Vector3[7];
        public int valid,part=-1,grace,scan;
        public bool down,armed,near,holding,contact;
        public int reactSide=-1;public Vector3 reactRest;
        public Vector3 start,wristStart,anchorDelta,wristOffset,travelSample,direction;
        public bool haveTravel;
        public bool offsetValid;
        public Hand(){for(int i=0;i<traces.Length;i++)traces[i]=new Trace();}
        public void Clear(){
            holding=near=armed=down=contact=offsetValid=haveTravel=false;direction=Vector3.Zero;part=-1;valid=anchored=0;grace=0;reactSide=-1;
            haveLead=table.frontSeen=table.hit=table.pending=wall.frontSeen=wall.hit=wall.pending=false;
            foreach(Trace t in traces){t.hit=false;t.pending=false;}
        }
    }
    readonly Hand[] hands={new Hand(),new Hand()};
    readonly FixedViewRider fingers=new FixedViewRider();
    readonly Vector3[] bones=new Vector3[joints.Length];
    readonly float[] sample=new float[14],delta=new float[6],squeeze=new float[2],planes=new float[40],offsets=new float[30];
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrWeaponSupportHand1();
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int GtavxrCompactWrap1(uint kind,IntPtr gun,int side,float x,float y,float z);
    bool nativeWrapAvailable=true;
    uint classifiedWeapon;
    SupportGrip classifiedGrip;
    int lastWrapSample;
    readonly float[] supportVectors=new float[12];
    int supportGun;uint supportModel,supportWeapon;bool supportModelMatches;
    bool supportActive;int lastSupportLog,supportLogCount;
    uint lastDrawWeapon;
    string lastDrawStatus;
    internal enum SupportGrip { None, Pistol, ForeEnd }
    internal static SupportGrip CompactGrip(uint weapon){
        switch(weapon){
            case 0x99AEEB3Bu: // Pistol .50
            case 0x1B06D571u: case 0x5EF9FEC4u: case 0x22D8FE39u: // Pistol, Combat Pistol, AP Pistol
            case 0xBFE256D4u: case 0xBFD21232u: case 0x88374054u: // Pistol Mk II and both SNS Pistols
            case 0xDB1AA450u: // Machine Pistol has no clearance for a separate fore-end grip.
                return SupportGrip.Pistol;
            case 0x13532244u: case 0xBD248B55u: case 0x14E5AFD5u: // Micro, Mini and Tactical SMG
                return SupportGrip.ForeEnd;
            default: return SupportGrip.None;
        }
    }
    // Mesh sections in the weapon's model space. For an SMG the anchor is
    // the underside of the receiver; for a pistol it is the grip centre.
    internal static bool FitsReceiver(uint weapon){return weapon==0xBD248B55u || weapon==0x14E5AFD5u;}
    internal static bool SupportSection(uint weapon,out Vector3 centre,out Vector3 shape){
        switch(weapon){
            case 0x1B06D571u: centre=new Vector3(-.077f,0,-.045f);shape=new Vector3(.0155f,.030f,0);return true;
            case 0xBFE256D4u: centre=new Vector3(-.076f,0,-.045f);shape=new Vector3(.0145f,.028f,0);return true;
            case 0xDB1AA450u: centre=new Vector3(-.083f,0,-.050f);shape=new Vector3(.015f,.027f,0);return true;
            case 0x13532244u: centre=new Vector3(.102f,0,-.018f);shape=new Vector3(.0255f,0,.074f);return true;
            case 0xBD248B55u: centre=new Vector3(.070f,.001f,.015f);shape=new Vector3(.0185f,0,.062f);return true;
            case 0x14E5AFD5u: centre=new Vector3(.108f,0,-.013f);shape=new Vector3(.020f,0,.074f);return true;
            default: centre=Vector3.Zero;shape=new Vector3(.016f,.030f,0);return false;
        }
    }
    void UpdateSupport(Ped p,uint weapon,SupportGrip grip){
        int side=GtavxrWeaponSupportHand1();
        if(side<0){if(supportActive)fingers.EndFoot();supportActive=false;return;}
        int gun=Function.Call<int>(Hash.GET_CURRENT_PED_WEAPON_ENTITY_INDEX,p,false);
        if(gun!=supportGun || weapon!=supportWeapon){
            supportGun=gun;supportWeapon=weapon;
            supportModel=gun==0?0:Function.Call<uint>(Hash.GET_ENTITY_MODEL,gun);
            supportModelMatches=gun!=0 && (supportModel==Function.Call<uint>(Hash.GET_WEAPONTYPE_MODEL,weapon) ||
                (weapon==0x1B06D571u && supportModel==Function.Call<uint>(Hash.GET_HASH_KEY,"w_pi_pistol_hi")) ||
                (weapon==0x14E5AFD5u && supportModel==Function.Call<uint>(Hash.GET_HASH_KEY,"w_pi_pistolsmg_m31_hi")));
        }
        if(gun==0 || !supportModelMatches){fingers.EndFoot();supportActive=false;SupportLog(weapon,side);return;}
        if(side==0 && nativeWrapAvailable){
            var entity=Entity.FromHandle(gun);
            if(entity!=null){
                Vector3 goal,section;
                if(grip==SupportGrip.Pistol){
                    var middle=Bone(p,(int)GTA.Bone.SkelRightFinger21);
                    var localMiddle=Function.Call<Vector3>(Hash.GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS,
                        gun,middle.X,middle.Y,middle.Z);
                    goal=localMiddle+new Vector3(-.072f,.043f,-.008f);
                }else if(SupportSection(weapon,out goal,out section)){
                    goal+=new Vector3(-.020f,section.X,-.014f);
                }else{return;}
                try{
                    if(GtavxrCompactWrap1((uint)grip,entity.MemoryAddress,side,goal.X,goal.Y,goal.Z)!=0){
                        if(!String.IsNullOrEmpty(sessionDir) && unchecked((uint)(Environment.TickCount-lastWrapSample))>=1000){
                            lastWrapSample=Environment.TickCount;
                            var palm=(Bone(p,0x49d9)+Bone(p,(int)GTA.Bone.SkelLeftFinger20))*.5f;
                            var observed=Function.Call<Vector3>(Hash.GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS,gun,palm.X,palm.Y,palm.Z);
                            try{File.AppendAllText(Path.Combine(sessionDir,"weapon-support.log"),
                                String.Format(CultureInfo.InvariantCulture,"{0} weapon={2:X8} native_grip={3} observed_palm_error_cm={1:F2}\n",
                                    lastWrapSample,(observed-goal).Length()*100f,weapon,grip));}
                            catch(IOException){}catch(UnauthorizedAccessException){}
                        }
                        if(!FitsReceiver(weapon)){
                            if(supportActive)fingers.EndFoot();
                            supportActive=false;
                            return;
                        }
                        // Fit the individual digits against the measured receiver after the hold is acquired.
                    }
                }catch(EntryPointNotFoundException){nativeWrapAvailable=false;}
            }
        }
        Matrix frame=FixedViewRider.AffineFrame(p.Matrix);
        Vector3 zero=frame.InverseTransformPoint(Function.Call<Vector3>(Hash.GET_ENTITY_COORDS,gun,false));
        Vector3 forward=frame.InverseTransformPoint(Function.Call<Vector3>(Hash.GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS,gun,1f,0f,0f))-zero;
        Vector3 vertical=frame.InverseTransformPoint(Function.Call<Vector3>(Hash.GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS,gun,0f,0f,1f))-zero;
        Vector3 lateral=Vector3.Cross(vertical,forward);
        Vector3 outside=lateral*(side==0?1f:-1f);
        bool pistol=grip==SupportGrip.Pistol;
        Vector3 local,shape;
        if(!SupportSection(weapon,out local,out shape)){
            local=new Vector3(-.075f,0,-.045f);
            int gripBone=Function.Call<int>(Hash.GET_ENTITY_BONE_INDEX_BY_NAME,gun,"Gun_GripR");
            if(gripBone>=0){
                var world=Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE,gun,gripBone);
                var marker=frame.InverseTransformPoint(world)-zero;
                local.X=Vector3.Dot(marker,forward)+.040f;
                local.Z=Vector3.Dot(marker,vertical);
            }
        }
        Vector3 centre=zero+forward*local.X+lateral*local.Y+vertical*local.Z;
        Vector3 along=pistol?forward:-outside;
        Vector3 up=pistol?vertical:forward;
        int index=Function.Call<int>(Hash.GET_PED_BONE_INDEX,p,side==0?0xDEAD:0x49D9);
        var bones=((Entity)p).Bones;
        if(index<=0 || index>=bones.Count){fingers.EndFoot();supportActive=false;return;}
        Matrix wrist=FixedViewRider.AffineFrame(bones[index].RelativeMatrix);
        float determinant=wrist.Determinant();
        if(!(determinant>.8f && determinant<1.2f)){fingers.EndFoot();supportActive=false;return;}
        Matrix inverse=Matrix.Invert(wrist);
        // Store the gun frame relative to the firing wrist. The draw hook
        // reconstructs it from that wrist after the latest animation and aim.
        Vector3 delta=inverse.TransformPoint(centre);
        Vector3 axis=inverse.TransformPoint(centre+along)-delta;
        Vector3 normal=inverse.TransformPoint(centre+up)-delta;
        axis.Normalize();normal-=axis*Vector3.Dot(axis,normal);normal.Normalize();
        supportVectors[0]=delta.X;supportVectors[1]=delta.Y;supportVectors[2]=delta.Z;
        supportVectors[3]=axis.X;supportVectors[4]=axis.Y;supportVectors[5]=axis.Z;
        supportVectors[6]=normal.X;supportVectors[7]=normal.Y;supportVectors[8]=normal.Z;
        supportVectors[9]=shape.X;supportVectors[10]=shape.Y;supportVectors[11]=shape.Z;
        supportActive=fingers.FitWeapon(p,side,pistol,supportVectors,FitsReceiver(weapon));
        SupportLog(weapon,side);
    }
    void SupportLog(uint weapon,int side){
        int now=Environment.TickCount;
        if(supportLogCount>=120 || String.IsNullOrEmpty(sessionDir))return;
        string draw=fingers.SupportDrawStatus();
        int interval=weapon==lastDrawWeapon && draw==lastDrawStatus ? 1500 : 250;
        if(unchecked((uint)(now-lastSupportLog))<(uint)interval)return;
        lastDrawWeapon=weapon;lastDrawStatus=draw;
        lastSupportLog=now;supportLogCount++;
        int mesh=fingers.SupportDrawLinks();
        try{File.AppendAllText(Path.Combine(sessionDir,"weapon-support.log"),String.Format(CultureInfo.InvariantCulture,
            "{0} weapon={1:X8} side={2} model={3:X8} submitted={4} draw={5} drawnPalmErrorM={6:F4} sectionLinks={7} crossing={8} palette_mask={9}\n",
            now,weapon,side,supportModel,supportActive,draw,fingers.SupportError(),mesh<0?-1:mesh&255,mesh<0?-1:mesh>>8,
            fingers.SupportDrawPalettes()));}
        catch(IOException){}catch(UnauthorizedAccessException){}
    }
    Ped target;int playerHandle,scanTick,nextLook,staleSince;bool stale,sent,linked=true;
    bool stunRodTracking,stunRodAvailable=true;
    public GtavxrPedTouch(){Tick+=Update;Aborted+=(s,e)=>Reset();}
    void Reset(){
        foreach(Hand h in hands)h.Clear();
        foreach(var travel in strokes)travel.Clear();
        damageWatch=priorWatch=emptyWatch;
        if(sent && linked)GtavxrSetPedHands1(0,delta);
        sent=false;supportActive=stunRodTracking=false;fingers.EndFoot();
    }
    static bool Eligible(Ped p){return p!=null && p.Exists() && p.IsAlive && p.IsHuman && p.IsOnFoot && !p.IsRagdoll && !p.IsGettingUp;}
    static Vector3 Bone(Ped p,int id){return Function.Call<Vector3>(Hash.GET_PED_BONE_COORDS,p.Handle,id,0f,0f,0f);}
    static Vector3 Read(float[] a,int i){return new Vector3(a[i],a[i+1],a[i+2]);}
    static Vector3 Limit(Vector3 v,float max){float length=v.Length();return length>max?v*(max/length):v;}
    static Vector3 Closest(Vector3 p,Vector3 a,Vector3 b){
        Vector3 ab=b-a;
        return a+ab*Math.Max(0,Math.Min(1,Vector3.Dot(p-a,ab)/Math.Max(.00001f,ab.LengthSquared())));
    }
    Ped observed;
    int observedModel,watchTick,lastBump,lastState=-1,entries;
    readonly string sessionDir=Environment.GetEnvironmentVariable("GTAVXR_SESSION_DIR");
    void ObserveBump(Ped p,int now){
        if(entries>=96 || String.IsNullOrEmpty(sessionDir) || unchecked((uint)(now-watchTick))<100)return;
        watchTick=now;
        if(observed==null){
            if(target==null || (p.Position-target.Position).LengthSquared()>.55f*.55f)return;
            observed=target;observedModel=target.Model.Hash;lastBump=now;lastState=-1;
        }
        bool exists=observed.Exists() && observed.Model.Hash==observedModel;
        float distance=exists?(p.Position-observed.Position).Length():-1;
        bool touching=exists && Function.Call<bool>(Hash.IS_ENTITY_TOUCHING_ENTITY,p,observed);
        if(touching || (exists && distance<.55f))lastBump=now;
        int alpha=exists?Function.Call<int>(Hash.GET_ENTITY_ALPHA,observed):-1;
        bool visible=exists && Function.Call<bool>(Hash.IS_ENTITY_VISIBLE,observed);
        bool screen=exists && Function.Call<bool>(Hash.IS_ENTITY_ON_SCREEN,observed);
        bool ragdoll=exists && observed.IsRagdoll;
        int state=(exists?1:0)|(touching?2:0)|(visible?4:0)|(screen?8:0)|(ragdoll?16:0)|(alpha<250?32:0);
        if(state!=lastState){
            lastState=state;entries++;
            try{File.AppendAllText(Path.Combine(sessionDir,"npc-bump.log"),String.Format(CultureInfo.InvariantCulture,
                "{0} ped={1} model={2:X8} exists={3} touching={4} visible={5} onScreen={6} alpha={7} distance={8:F3} ragdoll={9}\n",
                now,observed.Handle,observedModel,exists,touching,visible,screen,alpha,distance,ragdoll));}
            catch(IOException){}catch(UnauthorizedAccessException){}
        }
        if(!exists || unchecked((uint)(now-lastBump))>1500)observed=null;
    }
    void FindTarget(Ped p,int now){
        if(target!=null && (!Eligible(target) || (target.Position-p.Position).LengthSquared()>2.56f)){
            target=null;foreach(Hand h in hands)h.Clear();
        }
        if(unchecked((uint)(now-scanTick))<150)return;
        scanTick=now;priorWatch=damageWatch;damageWatch=World.GetNearbyPeds(p,2.8f);
        if(hands[0].holding || hands[1].holding)return;
        float best=1.55f*1.55f;Ped next=null;
        foreach(Ped q in damageWatch){
            if(q.Handle==p.Handle || !Eligible(q))continue;
            float distance=(p.Position-q.Position).LengthSquared();
            if(distance<best){best=distance;next=q;}
        }
        if((target==null?0:target.Handle)!=(next==null?0:next.Handle)){
            foreach(Hand h in hands)h.Clear();target=next;
        }
    }
    static readonly bool audit=Environment.GetEnvironmentVariable("GTAVXR_NPC_CONTACT_TEST")=="1";
    readonly int[] lastAudit=new int[2];
    bool Nearest(Vector3 point,Vector3 approach,int count,out Surface found){
        found=new Surface();float best=.105f;
        if(target==null)return false;
        for(int j=0;j<count;j++){
            Vector3 center=Closest(point,bones[first[j]],bones[last[j]]);
            Vector3 offset=point-center;float length=offset.Length();
            float gap=length-radius[j];
            if(gap>=best || length<.0001f)continue;
            Vector3 normal=offset/length;
            // Preserve the entry face as a pad passes the centre of a limb.
            if(length<radius[j] && Vector3.Dot(normal,approach)>.2f)normal=-approach;
            best=gap;found=new Surface{point=center+normal*radius[j],normal=normal,entity=target.Handle,part=j};
        }
        return best<.105f;
    }
    // First intersection along the approach direction. This also defines the
    // entry side when a raw controller goes completely through an animated limb.
    bool FrontSurface(Vector3 point,Vector3 dir,out Surface found){
        found=new Surface();if(target==null)return false;
        float deepest=-.095f;
        for(int j=0;j<first.Length;j++){
            Vector3 a=bones[first[j]],b=bones[last[j]],axis=b-a;
            float len=axis.Length();if(len<.001f)continue;
            axis/=len;Vector3 rel=point-a;
            float tilt=Vector3.Dot(dir,axis),along=Vector3.Dot(rel,axis);
            Vector3 across=dir-axis*tilt,side=rel-axis*along;
            float aa=across.LengthSquared(),ab=Vector3.Dot(across,side),r=radius[j];
            float disc=ab*ab-aa*(side.LengthSquared()-r*r),depth=-1;
            if(aa>.00001f && disc>=0){
                float t=(ab+(float)Math.Sqrt(disc))/aa;
                float projection=along-t*tilt;
                if(projection>=0 && projection<=len)depth=t;
            }
            for(int end=0;end<2;end++){
                Vector3 v=end==0?rel:point-b;
                float d=Vector3.Dot(v,dir),square=r*r-(v-dir*d).LengthSquared();
                if(square>=0)depth=Math.Max(depth,d+(float)Math.Sqrt(square));
            }
            if(depth<=deepest || depth>.42f)continue;
            deepest=depth;Vector3 hit=point-dir*depth;
            found=new Surface{point=hit,normal=-dir,entity=target.Handle,part=j};
        }
        return deepest>-.095f;
    }
    internal static bool PullTargets(Vector3 displacement,Vector3 contactOffset,out Vector3 npcTravel,out Vector3 handShift){
        float distance=displacement.Length();
        npcTravel=Limit(displacement,.35f);
        // A user can extend beyond the NPC's reach. Fade the small initial
        // contact offset before releasing, leaving the hand free to continue.
        handShift=contactOffset*Math.Max(0f,1f-distance/.35f);
        return distance<=.55f;
    }
    void Update(object sender,EventArgs args){
        if(!linked)return;
        Ped p=Game.Player.Character;
        if(StoryInteractions.NativeFeet || !Eligible(p) || !Game.Player.CanControlCharacter || Game.IsPaused || Function.Call<bool>(Hash.IS_CUTSCENE_ACTIVE) ||
           Function.Call<bool>(Hash.IS_PED_RUNNING_MOBILE_PHONE_TASK,p) ||
           GtavxrPsvr2Crouch.NativeWeaponWheelOpen()){
            Reset();target=null;return;
        }
        if(p.Handle!=playerHandle){Reset();target=null;playerHandle=p.Handle;}
        uint weapon=Function.Call<uint>(Hash.GET_SELECTED_PED_WEAPON,p);
        if(weapon==PhysicalMeleeAudio.StunRod && stunRodAvailable){
            if(!stunRodTracking){Reset();target=null;stunRodTracking=true;}
            try{fingers.TrackStunRod(p);}
            catch(EntryPointNotFoundException){Reset();stunRodAvailable=false;}
            catch(DllNotFoundException){Reset();stunRodAvailable=false;}
            return;
        }
        if(stunRodTracking)Reset();
        if(stunRodAvailable && (weapon==0xA2719263u || weapon==0x678B81B1u || weapon==0x958A4A8Fu)){
            try{fingers.RememberTrackedWrists(p);}
            catch(EntryPointNotFoundException){stunRodAvailable=false;}
            catch(DllNotFoundException){stunRodAvailable=false;}
        }
        if(weapon!=0xA2719263u){
            if(classifiedWeapon!=weapon){
                classifiedWeapon=weapon;
                classifiedGrip=CompactGrip(weapon);
                if(classifiedGrip==SupportGrip.None && Function.Call<uint>(Hash.GET_WEAPONTYPE_GROUP,weapon)==0x18D5FA97u)
                    classifiedGrip=SupportGrip.Pistol;
            }
            var grip=classifiedGrip;
            if(grip!=SupportGrip.None){
                if(sent || target!=null){Reset();target=null;}
                UpdateSupport(p,weapon,grip);
            }else{Reset();target=null;}
            return;
        }
        if(supportActive){Reset();target=null;}
        int now=Environment.TickCount,active,tracked;
        try{active=GtavxrFootSqueeze1(squeeze);tracked=GtavxrReadPedHands1(sample);}
        catch(EntryPointNotFoundException){Reset();linked=false;return;}
        catch(DllNotFoundException){Reset();linked=false;return;}
        FindTarget(p,now);
        if(tracked<0){MatchDamage(p,now);if(!stale){stale=true;staleSince=now;}else if(unchecked((uint)(now-staleSince))>250)Reset();return;}
        stale=false;
        if(active==0 || tracked==0){MatchDamage(p,now);Reset();return;}
        ObserveBump(p,now);
        if(target!=null)for(int j=0;j<joints.Length;j++)bones[j]=Bone(target,joints[j]);
        Matrix frame=FixedViewRider.AffineFrame(p.Matrix);
        Vector3 chest=Bone(p,0x60f2);
        bool haveSkin=fingers.HandsActive && FootHandsProbeOffsets105(offsets)!=0;
        uint mask=0;int corrected=0;
        for(int i=0;i<2;i++){
            if((tracked&active&(1<<i))==0){hands[i].Clear();continue;}
            Vector3 shift=Solve(p,i,frame,chest,haveSkin,now,ref mask);
            int k=3*i;delta[k]=shift.X;delta[k+1]=shift.Y;delta[k+2]=shift.Z;
            if(shift.LengthSquared()>.000001f)corrected|=1<<i;
        }
        MatchDamage(p,now);
        bool idle=Function.Call<bool>(Hash.IS_PED_STILL,p) && !Function.Call<bool>(Hash.GET_PED_STEALTH_MOVEMENT,p) &&
            !Function.Call<bool>(Hash.IS_PED_IN_COVER,p,false);
        fingers.FootSqueeze(p,(tracked&active&1)!=0?squeeze[0]:0,(tracked&active&2)!=0?squeeze[1]:0,
            mask,planes,(uint)(tracked&active),idle);
        if(corrected!=0 || sent)GtavxrSetPedHands1(corrected,delta);
        sent=corrected!=0;
    }
    Vector3 Solve(Ped p,int side,Matrix frame,Vector3 chest,bool haveSkin,int now,ref uint planeMask){
        Hand h=hands[side];Vector3 raw=Read(sample,3*side);
        Vector3 drawn=Bone(p,side==0?0x49d9:0xdead);
        Vector3 elbow=Bone(p,side==0?0xeeeb:0x6e5c);
        Vector3 calibration=drawn-raw;
        // Learn the controller-to-wrist offset only in free space. Mixing
        // corrections from different frames creates a feedback loop during a pull.
        if((!h.offsetValid || (!h.near && !h.holding && Read(sample,6+3*side).LengthSquared()<.0001f)) &&
           calibration.LengthSquared()<.18f*.18f){h.wristOffset=calibration;h.offsetValid=true;}
        Vector3 wrist=raw+h.wristOffset,approach=wrist-chest;
        if(approach.LengthSquared()<.01f)approach=wrist-elbow;
        if(approach.LengthSquared()<.003f)return Vector3.Zero;
        approach.Normalize();
        if(!h.haveTravel){h.haveTravel=true;h.travelSample=raw;}
        Vector3 motion=raw-h.travelSample;
        if(motion.LengthSquared()>.012f*.012f){
            h.travelSample=raw;
            if(Vector3.Dot(motion.Normalized,approach)>.20f)
                h.direction=motion.Normalized;
        }
        if(Vector3.Dot(h.direction,approach)>.20f)approach=h.direction;
        if(target!=null){
            Vector3 to=target.Position-p.Position;to.Z=0;
            if(to.LengthSquared()>.025f && (wrist-target.Position).LengthSquared()<1.3f)approach=to.Normalized;
        }
        Vector3 knuckle=Bone(p,side==0?(int)GTA.Bone.SkelLeftFinger20:(int)GTA.Bone.SkelRightFinger20)-drawn;
        h.pad[0]=wrist+knuckle*.5f;h.pad[1]=wrist+knuckle;
        strokes[side].Sample(h.pad[1],p.Position,now,Game.GameTime);
        bool down=sample[12+side]>(h.down?.30f:.65f);
        if(down && !h.down && h.armed)h.grace=unchecked(now+140);
        if(!down){h.holding=false;h.armed=true;h.grace=0;}
        h.down=down;
        bool scan=unchecked((uint)(now-h.scan))>=40;
        if(scan)h.scan=now;
        // Probe from above and from the player's side independently. Either face
        // can be touched fingers-first while the palm is still in free space.
        Vector3 lead;
        if(haveSkin)lead=wrist+frame.TransformVector(Read(offsets,(side*5+2)*3));
        else{
            var end=Bone(p,distal[side,2]);
            lead=wrist+(end-drawn)+(end-Bone(p,middle[side,2]))*.65f;
        }
        Vector3 horizontal=lead-chest;horizontal.Z=0;
        Surface top=new Surface(),wall=new Surface();
        bool topNear=false,wallNear=false;
        if(!h.holding){
            h.table.Update(p,null,lead,new Vector3(0,0,-1),scan,now);
            topNear=h.table.FlatNear(lead,h.previousLead,h.haveLead,now,out top) && top.normal.Z>.92f && top.Gap(chest)>.0f;
            if(horizontal.LengthSquared()>.0025f){
                h.wall.Update(p,null,lead,horizontal.Normalized,scan,now);
                wallNear=h.wall.FlatNear(lead,h.previousLead,h.haveLead,now,out wall) && Math.Abs(wall.normal.Z)<.18f && wall.Gap(chest)>.0f;
            }
        }
        h.previousLead=lead;h.haveLead=!h.holding;
        int flatDigits=0,flatPad=-1;Surface flatFace=new Surface();
        h.valid=0;
        bool wasNear=h.near;h.near=false;
        Vector3 shift=Vector3.Zero;float deepest=0;
        bool contact=false;int contactEntity=0;float closestGap=float.MaxValue;
        int gripPart=-1,touchPart=-1;float gripDistance=.055f,load=0;Vector3 touchPoint=Vector3.Zero;
        for(int k=0;k<7;k++){
            if(k>=2){
                // Rotate one fingertip probe through free space. Scan all five once
                // any pad or the shared lead probe approaches a surface.
                if(!wasNear && !h.near && !topNear && !wallNear && target==null && !h.holding &&
                   k!=2+(int)((uint)h.scan/40%5))continue;
                // Query the undeformed finger at the corrected wrist. Using the
                // previous curl would release its own contact constraint.
                if(haveSkin)h.pad[k]=wrist+frame.TransformVector(Read(offsets,(side*5+k-2)*3));
                else{Vector3 end=Bone(p,distal[side,k-2]);h.pad[k]=wrist+(end-drawn)+(end-Bone(p,middle[side,k-2]))*.65f;}
                h.pad[k]+=shift;
            }
            Vector3 point=h.pad[k];Trace tr=h.traces[k];
            Vector3 testDirection=approach;
            if(k>=2 && (topNear || wallNear))
                testDirection=-(topNear && (!wallNear || top.Gap(point)<wall.Gap(point)) ? top.normal : wall.normal);
            tr.Update(p,target,point,testDirection,scan,now);
            Surface s,body;bool native=tr.Near(point,target,now,out s);
            if(native && (target==null || target.Handle!=s.entity) && s.Gap(chest)<0f)native=false;
            bool directFlat=native && (target==null || target.Handle!=s.entity) &&
                (s.normal.Z>.92f || Math.Abs(s.normal.Z)<.18f) && s.Gap(chest)>.0f;
            Surface tracedFace=s;
            bool anatomy=FrontSurface(point,approach,out body);
            if(!native && anatomy)s=body;
            if(k<2 && native && target!=null && s.entity==target.Handle &&
               anatomy && Math.Abs(body.Gap(point)-s.Gap(point))>.08f)s=body;
            bool valid=native || anatomy;
            if(k<2 && !h.holding){
                int bit=1<<k;
                if((h.anchored&bit)!=0){
                    Surface old=h.entry[k];
                    if(target!=null && old.entity==target.Handle)old.point+=target.Position-h.origin[k];
                    Vector3 d=point-old.point;float entryGap=Vector3.Dot(d,old.normal);
                    // Keep the contact face across query misses and deep strokes.
                    // Sliding to the edge or withdrawing immediately releases it.
                    if(entryGap<=.012f && entryGap>-.40f && (d-old.normal*entryGap).LengthSquared()<.085f*.085f &&
                       (!valid || old.entity==s.entity)){
                        if(!valid || s.Gap(point)>entryGap+.018f){s=old;valid=true;}
                    }else h.anchored&=~bit;
                }
                if(valid && s.Gap(point)<.01f && (h.anchored&bit)==0){
                    h.anchored|=bit;h.entry[k]=s;h.origin[k]=target==null?Vector3.Zero:target.Position;
                }
            }
            float topDepth=0,wallDepth=0;
            bool atTop=topNear && FlatPad(point,top.point,top.normal,out topDepth);
            bool atWall=wallNear && FlatPad(point,wall.point,wall.normal,out wallDepth);
            if(atTop || atWall){
                Surface flat=atTop && (!atWall || topDepth>=wallDepth) ? top : wall;
                if(!valid || flat.Gap(point)<s.Gap(point)){s=flat;valid=true;}
            }
            if(!valid && k>=2 && (h.valid&3)!=0){
                // A verified palm face also covers adjacent fingertips on the
                // same fixed surface when an individual fingertip query misses.
                Surface face=h.surfaces[(h.valid&1)!=0?0:1];
                Vector3 d=point-face.point;float depth=Vector3.Dot(d,face.normal);
                if((target==null || face.entity!=target.Handle) && depth<.07f && depth>-.30f &&
                   (d-face.normal*depth).LengthSquared()<.10f*.10f){s=face;valid=true;}
            }
            if(!valid)continue;
            h.surfaces[k]=s;h.valid|=1<<k;float gap=s.Gap(point);
            if(k<2 && target!=null && s.entity==target.Handle && .006f-gap>load){
                load=.006f-gap;touchPoint=s.point;
                touchPart=(touchPoint-bones[0]).LengthSquared()<(touchPoint-bones[3]).LengthSquared()?0:1;
            }
            h.near|=gap<.085f;
            bool flatContact=!h.holding && (target==null || s.entity!=target.Handle) &&
                ((directFlat && s.entity==tracedFace.entity && Vector3.Dot(s.normal,tracedFace.normal)>.97f) ||
                 (atTop && s.entity==top.entity && Vector3.Dot(s.normal,top.normal)>.97f) ||
                 (atWall && s.entity==wall.entity && Vector3.Dot(s.normal,wall.normal)>.97f));
            if(flatContact && k>=2)flatDigits|=1<<(k-2);
            float rawGap=k>=2 ? gap-Vector3.Dot(shift,s.normal) : gap;
            if((k<2 || flatContact) && rawGap<(h.contact?.025f:.006f) && rawGap<closestGap){
                contact=true;closestGap=rawGap;contactEntity=s.entity;
            }
            if(target!=null && s.entity==target.Handle && gap<.035f){
                Surface arm;
                if(Nearest(point,approach,4,out arm)){
                    float distance=Math.Abs(arm.Gap(point));
                    if(distance<gripDistance){gripDistance=distance;gripPart=arm.part;}
                }
            }
            if(k<2 || flatContact){
                // Give the finger joints the first 20 mm of fingertip travel.
                // The palm and knuckle keep their full surface stop.
                float penetration=.006f-rawGap-(flatContact && k>=2?.020f:0f);
                if(penetration>deepest){
                    deepest=penetration;shift=s.normal*penetration;
                    flatPad=flatContact?k:-1;flatFace=s;
                }
            }
        }
        if(contact)PhysicalMeleeAudio.Contact(side,p.Handle,contactEntity,now);
        if(contact && !h.contact && !h.holding && impactExport){
            try{GtavxrPalmImpact1((uint)side);}
            catch(EntryPointNotFoundException){impactExport=false;}
        }
        h.contact=contact;
        if(!h.holding && down && h.grace!=0 && unchecked(h.grace-now)>=0 && gripPart>=0 &&
           !(hands[1-side].holding && hands[1-side].part/2==gripPart/2)){
            h.holding=true;h.grace=0;h.part=gripPart;h.start=raw;h.anchorDelta=Limit(shift,.085f);
            h.wristStart=bones[gripPart/2*3+2]-target.Position;
        }
        if(h.holding && target!=null){
            // The controller drives both wrists. The player's wrist never
            // chases the NPC bone that its own previous frame just moved.
            Vector3 pull=raw-h.start;
            Vector3 travel,heldShift;
            if(!PullTargets(pull,h.anchorDelta,out travel,out heldShift))h.holding=false;
            else{
                Vector3 goal=target.Position+h.wristStart+travel;
                Function.Call(Hash.SET_IK_TARGET,target.Handle,3+h.part/2,0,-1,goal.X,goal.Y,goal.Z,1,60,120);
                shift=heldShift;
            }
        }
        if(touchPart>=0 && !h.holding && !hands[1-side].holding && target!=null){
            if(h.reactSide<0){
                h.reactSide=touchPart;h.reactRest=bones[3*touchPart+2]-target.Position;
                if(unchecked(now-nextLook)>=0 && !target.IsInCombat){
                    Function.Call(Hash.TASK_LOOK_AT_ENTITY,target,p,900,2048,2);nextLook=unchecked(now+1600);
                }
            }
            Vector3 rest=target.Position+h.reactRest;
            Vector3 goal=rest+Limit(touchPoint-rest,.10f)*Math.Min(1f,load/.07f);
            Function.Call(Hash.SET_IK_TARGET,target.Handle,3+h.reactSide,0,-1,goal.X,goal.Y,goal.Z,1,90,150);
        }else h.reactSide=-1;
        shift=Limit(shift,.44f);
        for(int d=0;d<5;d++){
            int k=d+2;if((h.valid&(1<<k))==0)continue;
            Surface s=h.surfaces[k];float gap=s.Gap(h.pad[k]);
            if(gap>.06f || gap<((flatDigits&(1<<d))!=0?-.40f:-.15f))continue;
            Vector3 n=frame.InverseTransformVector(s.normal);
            int i=side*5+d;planes[4*i]=n.X;planes[4*i+1]=n.Y;planes[4*i+2]=n.Z;
            if((flatDigits&(1<<d))!=0){
                // Bind fixed geometry to the ped frame, independently of the estimated wrist shift.
                planes[4*i+3]=Vector3.Dot(s.point-new Vector3(frame.M41,frame.M42,frame.M43),s.normal);
                planeMask|=1u<<(16+i);
            }else planes[4*i+3]=Vector3.Dot(s.point-(wrist+shift),s.normal);
            planeMask|=1u<<i;
        }
        if(flatPad>=0 && !String.IsNullOrEmpty(sessionDir) && unchecked((uint)(now-h.lastFlatLog))>=1000){
            h.lastFlatLog=now;
            Vector3 observed=drawn+knuckle*(flatPad==0?.5f:1f);
            if(flatPad>=2){
                Vector3 end=Bone(p,distal[side,flatPad-2]);
                observed=end+(end-Bone(p,middle[side,flatPad-2]))*.65f;
            }
            try{File.AppendAllText(Path.Combine(sessionDir,"flat-contact.log"),String.Format(CultureInfo.InvariantCulture,
                "{0} hand={1} face={2} pad={3} correction_cm={4:F2} observed_gap_cm={5:F2}\n",
                now,side,flatFace.normal.Z>.92f?"top":"wall",flatPad,100f*shift.Length(),100f*flatFace.Gap(observed)));}
            catch(IOException){}catch(UnauthorizedAccessException){}
        }
        if(audit && unchecked((uint)(now-lastAudit[side]))>=100){
            lastAudit[side]=now;
            try{File.AppendAllText(Path.Combine(sessionDir,"pad-contact.log"),String.Format(CultureInfo.InvariantCulture,
                "{0} side={1} target={2} surfaces={3} traced={4}/{5} near={6} anchor={7} grip={8} raw={9} shift={10} dir={11} planes={12}\n",
                now,side,target==null?0:target.Handle,h.valid,h.traces[0].hit,h.traces[1].hit,h.near,h.anchored,h.holding,raw,shift,approach,planeMask));}
            catch(IOException){}
        }
        return shift;
    }
}
