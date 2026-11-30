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
    int lastSampleTime,lastFootAttempt;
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
            bodyPose.Leave();
            poseTrace.Close();
            FinishRide();
            if (bridge) ReportGrips(0, 0, Environment.TickCount);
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

    bool FootSampleDue(int now){
        if(unchecked((uint)(now-lastFootAttempt))<750)return false;
        lastFootAttempt=now;return true;
    }

    void OnTick(object sender, EventArgs e)
    {
        if (!bridge) return;
        int now = Environment.TickCount;
        if (riding && unchecked((uint)(now - lastSampleTime)) < BikeSampleMs)
        {
            bodyPose.Apply();
            rideCallbacks++;
            return;
        }
        lastSampleTime = now;
        long started = Stopwatch.GetTimestamp();
        int state = 0;
        int driverBike = 0;
        Ped p = Game.Player.Character;
        if (p != null && p.Exists())
        {
            if (Function.Call<bool>(Hash.IS_PED_IN_ANY_VEHICLE, p, false))
            {
                if (Function.Call<bool>(Hash.IS_PED_ON_ANY_BIKE, p))
                {
                    state = 4;
                    int vehicle = Function.Call<int>(Hash.GET_VEHICLE_PED_IS_IN, p, false);
                    if (vehicle != 0 && Function.Call<int>(Hash.GET_PED_IN_VEHICLE_SEAT, vehicle, -1, false) == p.Handle)
                    {
                        state |= 8;
                        driverBike = vehicle;
                    }
                }
            }
            else if (p.IsAlive && !Function.Call<bool>(Hash.IS_PED_IN_ANY_VEHICLE, p, true))
            {
                if(FootSampleDue(now) && bodyPose.NeedsFoot(p) && Function.Call<bool>(Hash.IS_PED_ON_FOOT,p) &&
                   Function.Call<bool>(Hash.IS_PED_STILL,p) && Function.Call<uint>(Hash.GET_SELECTED_PED_WEAPON,p)==0xA2719263u &&
                   !Function.Call<bool>(Hash.IS_CONTROL_PRESSED,0,24) && !Function.Call<bool>(Hash.IS_CONTROL_PRESSED,0,25))
                    bodyPose.SampleFoot(p);
                if (Function.Call<bool>(Hash.GET_PED_STEALTH_MOVEMENT, p))
                    state = 1;
                else if (Function.Call<bool>(Hash.IS_PED_IN_COVER, p, false) &&
                         !Function.Call<bool>((Hash)IS_PED_STANDING_IN_COVER, p) &&
                         !Function.Call<bool>(Hash.IS_PED_AIMING_FROM_COVER, p))
                    state = 2;
            }
        }
        try { GtavxrPsvr2SetCrouch1(state); }
        catch (Exception) { bridge = false; }
        if (bridge) ReportGrips(driverBike, driverBike != 0 ? p.Handle : 0, now);
        if (bridge && gripExport && riderExport && driverBike!=0){
            bool markers=gripBones[0]>=0 && gripBones[1]>=0 && gripBones[0]!=gripBones[1];
            bodyPose.Sample(p,driverBike,bikeModel,riderModel,markers ? points : null,arms,armBones,now);
            bodyPose.Apply();
        }else bodyPose.Leave();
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
    int savedAnchor=-1,anchorSince;
    bool storedAnchor;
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
    internal void Sample(Ped player,int vehicle,uint bikeModel,uint pedModel,float[] bars,float[] lengths,int[] armBones,int now){
        if(!available)return;
        if(bike==null || bike.Handle!=vehicle || ped.Handle!=player.Handle || rider!=pedModel || model!=bikeModel){
            Leave();ped=player;bike=Entity.FromHandle(vehicle) as Vehicle;model=bikeModel;rider=pedModel;
            if(bike==null)return;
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
            int state=GtavxrPsvr2BikeBodyEye1(vehicle,measuring,eye,out serial,out held);
            if(ped.IsDead || Function.Call<bool>(Hash.IS_PED_DOING_DRIVEBY,ped.Handle) ||
               Function.Call<bool>(Hash.IS_PLAYER_FREE_AIMING,Game.Player.Handle)){
                skin.LeaveHands();End();revision=-1;return;
            }
            if(bars==null){
                skin.UpdateHands(ped,bike,bikeModel,armBones,0,Vector3.Zero,Vector3.Zero,Log);
                End();revision=-1;return;
            }
            Vector3 barL=Point(bars,0),barR=Point(bars,3);
            float gripMiss=skin.UpdateHands(ped,bike,bikeModel,armBones,held,barL,barR,Log);
            if(state<0 || dictionary==null){End();revision=-1;return;}
            if(revision!=serial){Reset(now);revision=serial;}
            skin.Bars(held,barL,barR);
            float contact;
            if(skin.HandsActive){
                targetMask=0;
                contact=held==0 ? 0 : gripMiss>=0 ? gripMiss : float.PositiveInfinity;
            }else contact=UpdateTargets(armBones,barL,barR,now);
            float contactLimit=skin.HandsActive ? .025f : .065f;
            if(phase==Phase.Finished)return;
            if(phase==Phase.Riding){
                if(parked && state==1 && skin.Active)
                    skin.ObserveEye(bike.Matrix.InverseTransformPoint(Point(eye,0)));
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
                                fittedEye=new Vector3(anchorMm[0],anchorMm[1],anchorMm[2])*.001f;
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
                    skin.Bars(held,barL,barR);fittedEye=restored ? anchor : view;storedAnchor=restored;phase=Phase.Riding;checkedAt=now;bothSince=0;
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
            phase=Phase.Riding;checkedAt=now;bothSince=0;
        }catch(EntryPointNotFoundException){Leave();available=false;}
    }
}

// Visual bones only. GTA's ped, vehicle, seat reference and tracked camera keep their game transforms.
internal sealed class FixedViewRider
{
    const string AdapterName="GtavxrBikePose105.dll";
    static readonly bool bundledAdapter=typeof(FixedViewRider).Assembly.GetManifestResourceInfo(AdapterName)!=null;
    readonly bool latePose=bundledAdapter || Environment.GetEnvironmentVariable("GTAVXR_BIKE_LATE_POSE")=="1";
    string adapterPath;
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
    IntPtr LoadAdapter(){
        string directory=Environment.GetEnvironmentVariable("GTAVXR_SESSION_DIR");
        if(String.IsNullOrEmpty(directory) || !Path.IsPathRooted(directory))return IntPtr.Zero;
        if(adapterPath==null)adapterPath=SessionAdapter(directory);
        return LoadLibraryExW(adapterPath,IntPtr.Zero,0x800);
    }
    [DllImport("GtavxrBikePose105.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern long BikeHandsBegin105(IntPtr rider,IntPtr vehicle,[In] int[] indices);
    [DllImport("GtavxrBikePose105.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern float BikeHandsUpdateXYZ105(long token,int mask,float lx,float ly,float lz,float rx,float ry,float rz);
    readonly float[] approachDelta=new float[6];
    bool approachExport=true;
    [DllImport("gtavxr_native_openxr.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern uint GtavxrBikeApproach1(int vehicle,[Out] float[] xyz);
    [DllImport("GtavxrBikePose105.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern void BikeHandsApproach105(long token,uint valid,float lx,float ly,float lz,float rx,float ry,float rz);
    internal static float PublishBars(long token,uint model,int mask,Matrix bikeToPed,Vector3 left,Vector3 right){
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
        return BikeHandsUpdateXYZ105(token,mask,left.X,left.Y,left.Z,right.X,right.Y,right.Z);
    }
    [DllImport("GtavxrBikePose105.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern int BikeHandsRest105(long token,[In] Matrix[] pose);
    [DllImport("GtavxrBikePose105.dll",CallingConvention=CallingConvention.Cdecl)]
    static extern void BikeHandsEnd105(long token);
    internal void LeaveHands(){
        if(HandsActive)BikeHandsEnd105(handToken);
        handToken=0;reportedHandMask=-1;
    }
    internal float UpdateHands(Ped player,Vehicle vehicle,uint model,int[] arms,int mask,Vector3 l,Vector3 r,Action<string> log){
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
        if(approachExport){
            try{
                uint valid=GtavxrBikeApproach1(vehicle.Handle,approachDelta);
                var a=bikeToPed.TransformVector(new Vector3(approachDelta[0],approachDelta[1],approachDelta[2]));
                var b=bikeToPed.TransformVector(new Vector3(approachDelta[3],approachDelta[4],approachDelta[5]));
                BikeHandsApproach105(handToken,valid,a.X,a.Y,a.Z,b.X,b.Y,b.Z);
            }catch(EntryPointNotFoundException){approachExport=false;}
        }
        float miss=PublishBars(handToken,model,mask,bikeToPed,l,r);
        if(reportedHandMask!=mask && miss>=0){
            reportedHandMask=mask;
            if(mask!=0)log(String.Format(CultureInfo.InvariantCulture,"Finger contact mask={0} maximum residual={1:F3} m",mask,miss));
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
    static Matrix WithPadding(Matrix spatial,Matrix original){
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
    static Matrix AffineFrame(Matrix frame){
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
        if(bike==null)return;
        if(poseToken>0)BikePoseEnd105(poseToken);
        poseToken=lateApplications=0;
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
    internal bool Start(Ped player,Vehicle vehicle,Vector3 face,Vector3 eyes,float[] lengths,Vector3 gl,Vector3 gr,int now){
        Release();ped=player;bike=vehicle;rider=(uint)ped.Model.Hash;bikeModel=(uint)bike.Model.Hash;
        if(!Bind()){Release();return false;}
        Matrix frame=bike.Matrix, riderFrame=ped.Matrix, bikeInverse;
        Matrix toBike=RiderToBike(riderFrame,frame,out bikeInverse);
        Read(toBike);
        int front=Function.Call<int>(Hash.GET_ENTITY_BONE_INDEX_BY_NAME,bike.Handle,"seat_f");
        int rear=Function.Call<int>(Hash.GET_ENTITY_BONE_INDEX_BY_NAME,bike.Handle,"seat_r");
        float travel=0;
        if(front>=0 && rear>=0 && front!=rear){
            Vector3 f=Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE,bike.Handle,front);
            Vector3 r=Function.Call<Vector3>(Hash.GET_WORLD_POSITION_OF_ENTITY_BONE,bike.Handle,rear);
            travel=Math.Max(0,frame.InverseTransformPoint(f).Y-frame.InverseTransformPoint(r).Y);
        }
        // Estimate the held wrist from the actual bar and this hand's wrist-to-knuckle offset.
        Vector3 wl=gl-(toBike.TransformPoint(Position(native[fingersL]))-jointsLocal[5])*.5f;
        Vector3 wr=gr-(toBike.TransformPoint(Position(native[fingersR]))-jointsLocal[8])*.5f;
        float lenL=(jointsLocal[4]-jointsLocal[3]).Length()+(jointsLocal[5]-jointsLocal[4]).Length();
        float lenR=(jointsLocal[7]-jointsLocal[6]).Length()+(jointsLocal[8]-jointsLocal[7]).Length();
        float leftReach=Math.Min(lenL,lengths[3]),rightReach=Math.Min(lenR,lengths[7]);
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
    internal void Bars(int mask,Vector3 gl,Vector3 gr){held=mask;leftBar=gl;rightBar=gr;}
    internal bool Apply(){
        if(!Active)return false;
        if(!ped.Exists() || !bike.Exists() || (uint)ped.Model.Hash!=rider || (uint)bike.Model.Hash!=bikeModel ||
           Function.Call<int>(Hash.GET_PED_IN_VEHICLE_SEAT,bike.Handle,-1,false)!=ped.Handle){Release();return false;}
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
        HeldContact=held==3 && blend>=1 && (ridingEye-faceNow).Length()<=.0551f &&
            BikeBodyPose.CollarFits(ridingEye,groupChanges[Neck].TransformPoint(jointsLocal[Neck]),
                groupChanges[Torso].TransformPoint(jointsLocal[3]),groupChanges[Torso].TransformPoint(jointsLocal[6]));
        for(int limb=0;limb<4;limb++){
            int j=FirstLimb+limb*3;
            if(latePose && limb<2 && (hostWrists || (held&(1<<limb))!=0)){
                // The native pass solves this arm against GTA's final animated wrist.
                groupChanges[j]=groupChanges[Torso];
                groupChanges[j+1]=groupChanges[j+2]=Matrix.Identity;
                continue;
            }
            Vector3 a=jointsLocal[j],e=jointsLocal[j+1],w=jointsLocal[j+2],target=w;
            Vector3 start=groupChanges[limb<2 ? Torso : Pelvis].TransformPoint(a);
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
