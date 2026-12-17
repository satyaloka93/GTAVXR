using System;
using System.Collections.Generic;
using System.Collections.Specialized;
using System.IO;
using System.IO.Compression;
using System.Reflection;
using System.Security.Cryptography;
using System.Text.RegularExpressions;

namespace GtavxrSuite {
    internal static class Psvr2Release {
        const string Prefix = "GtavxrSuite.Psvr2.";
        const string Rider = "GtavxrPsvr2Crouch.dll";
        const string Bridge = "gtavxr_native_openxr.dll";
        const string Trainer = "gtavxr_trainer.dll";

        internal static bool Enabled(VersionManifest version) {
            return version != null && version.embedded_release && version.id == "gtavxr-1-0-5" &&
                version.script_host == "switch" &&
                typeof(Psvr2Release).Assembly.GetManifestResourceInfo(Prefix + Rider) != null;
        }

        internal static bool ReplacesMod(VersionManifest version, ModManifest mod) {
            // Place() supplies this exact script path for every fork session.
            // A package that contributes anything else still needs normal preflight.
            return mod != null && mod.kind == "script" && String.IsNullOrEmpty(mod.companion) &&
                (mod.args == null || mod.args.Count == 0) && (mod.files == null || mod.files.Count == 0) &&
                (mod.asi_files == null || mod.asi_files.Count == 0) && mod.script_files != null &&
                mod.script_files.Count == 1 && mod.script_files[0] != null &&
                String.Equals(mod.script_files[0].path, Rider, StringComparison.OrdinalIgnoreCase) && Enabled(version);
        }

        // Recover an interrupted session created by a launcher that temporarily mapped A to X.
        internal static void RestoreLegacyJump(SessionRecord session) {
            string path = session.vr_settings;
            if (session.settings_mode != "suite" || String.IsNullOrEmpty(path) || !File.Exists(path + ".fork-jump") || !File.Exists(path)) return;
            string text = File.ReadAllText(path);
            int map;
            if (!Int32.TryParse(VrIni.Get(text, "button_map_foot165"), out map) || map < 0 || (map & 15) != 3) return;
            string temp = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
            try {
                File.WriteAllText(temp, VrIni.Set(text, "button_map_foot165", (map & ~15).ToString(System.Globalization.CultureInfo.InvariantCulture)));
                File.Replace(temp, path, null);
            } finally { File.Delete(temp); }
        }

        // Refs are generated from the user's retail archive. The upstream mod manifest stays intact.
        internal static void ApplyMvgaGraphics(VersionManifest version, List<ModManifest> mods, Blobs blobs, Env env) {
            if (!Enabled(version)) return;
            // The native mount has one set of slots: MVGA and an imported native pack (VisualV) replace the same files.
            int native = 0;
            foreach (ModManifest mod in mods) if (mod.kind == "mvga-native" || mod.kind == VisualKind) ++native;
            if (native > 1) throw new InvalidDataException("Enable only one native graphics mod (MVGA or VisualV) in this profile.");
            string index = Path.Combine(env.DataRoot, "mvga-graphics-v1.json");
            if (!File.Exists(index)) return;
            foreach (ModManifest mod in mods) {
                if (mod.id != "mvga-2-65-vr" || mod.kind != "mvga-native") continue;
                FileRef[] refs = Json.Read<FileRef[]>(index);
                string[] paths = {"hbaosettings.xml", "visualsettings.dat", "timecycle/timecycle_mods_1.xml"};
                string[] original = {"2A52B04652DC0F49AE6694DD3C9EDF6E94DC8779302BF60ABA748BCA086356FF",
                    "8CEE86C3092D7A486EC22B72B09F60ED30C5D54E6F727D0153F77611A17AF76B",
                    "C4562078B4F796A41648422840A47FDFA76E00442977CC232B217BCAA35971FE"};
                if (refs == null || refs.Length != paths.Length) throw new InvalidDataException("Invalid MVGA graphics overlay.");
                var files = new List<FileRef>(mod.files);
                for (int i = 0; i < paths.Length; ++i) {
                    string path = "gtavxr_mvga147/common/data/" + paths[i];
                    FileRef replacement = refs[i];
                    if (replacement == null || replacement.path != path || !blobs.Has(replacement.sha256,replacement.bytes))
                        throw new InvalidDataException("Rebuild the local MVGA graphics overlay.");
                    int slot = 0;
                    while (slot < files.Count && files[slot].path != path) ++slot;
                    if (slot == files.Count || files[slot].sha256 != original[i]) return;
                    // Older locally generated overlays exceed the native mount table. Fall back as a set.
                    if (replacement.bytes != files[slot].bytes) return;
                    files[slot] = replacement;
                }
                mod.files = files;
            }
        }

        // Add mod: a native graphics pack (gtavxr-native-graphics.json + the 31 gtavxr_mvga147/ files, for example VisualV
        // fitted by tools/psvr2-release/VisualvSetup.cs) becomes a card for the runtime's native mount. A v1 file must match the
        // original slot length. V2 uses an exact allowlist of all 31 paths, lengths and hashes. Any other archive
        // returns null and continues through the normal importer.
        public sealed class NativePackFile { public string path { get; set; } public string sha256 { get; set; } public long bytes { get; set; } }
        public sealed class NativePack {
            public string schema { get; set; } public string id { get; set; } public string name { get; set; }
            public string version { get; set; } public string family { get; set; } public string category { get; set; }
            public List<NativePackFile> files { get; set; }
        }
        public sealed class NativeSlot { public string path { get; set; } public long bytes { get; set; } public string base_path { get; set; } }
        public sealed class NativeRecipe { public List<NativeSlot> jobs { get; set; } }
        // The v2 layout is fixed by the port. Neither a ZIP nor a library card
        // supplies executable offsets, code, untrusted lengths or resource flags.
        const string VisualId = "visualv-1-630-original";
        const string VisualKind = "visualv-native";
        const string VisualName = "VisualV 1.0.630 (Original textures)";
        const string VisualSchema = "gtavxr-native-graphics-v2";
        const string VisualOiv = "CD3A2923637F93D068EA1FF33349A09196A61C46916DDD03EC9259DFA6080526";
        const string OriginalRuntime = "A6776E715859B9299A2951018FE639198FA7B7CCEA5322985B6A06C99ABE390D";
        const string VisualRuntime = "557F42237BE80460B82DFBD712580B330936C939C0E20418434B5F76ED3435DD";
        const string RuntimeName = "GTAVXR_SourceBaseline.exe";
        const int RuntimeBytes = 46629888;
        // verify-visualv-layout.py output in the order of the embedded recipe.
        const string VisualInventory =
            "687 4D81A35E3FB62D574A0BB64BA7BC3FA657FD6B914D3BC54E05902F9B1905BEDF;" +
            "43823 2D1EDD685D1B1DA04B345CC593EB50FC50F8631B25D26ECCB96B85489DAFB392;" +
            "1353295 A12F301E54441793525473BF81E85BCAD5C16131B13842FDAB5A2F6DD9913CDA;" +
            "129292 795259440862E8F8B6A91CC5BCF77D12AA51AF02282802E8FBDE43EAF1668C8F;" +
            "129743 E86F0A7AF1B9008C4583F63DAAD35A1F7FA54E2E7C0D9A78686BABC31F7000BC;" +
            "129767 56C3825800415BA73765E5044DBCBDA1E20E3882A46838D53854BC9F7DCAC2D8;" +
            "129746 2AAE112956A539FDDB70B0B608164749E752DC76767720E71B54BB8EA18A2707;" +
            "129715 0B20D2B7D95D63FB01BAFAAA5487EC4B2BFEFB53EC9E6182CD22D1DE6F5CB3F0;" +
            "129329 C0F373332AB8489D413FC94D7CD5902F20D643F3CC908EC74200BE80386F17FF;" +
            "129826 89A0CDB00AEF6D91DDBC1C4DA3783A3B4EDA7F1BD469C98A6FA213D094C24086;" +
            "129684 F64614DA9BE96A45BC2E75B952C8B039398B514B4C0CDC01FABF2D7EF52E87F0;" +
            "129489 FB199EAABE27C189242538FE711252B354D85D3E83E0CB50D19CDA00ADEDB665;" +
            "129615 86633682152FE49A5E88A66C709A75925463C43ADADECD821D3C34AA6EC24196;" +
            "129386 78994241656CC5BB92A7F7997FC93659C6457D924B49835E055B22804BF03798;" +
            "129359 916C53AAB63AA4C75A1B10012BCF0A6BFB3E7DAD4107A2FC412874588E854BE1;" +
            "5083166 2E02A8CF774249FAC81394F23ACB7132C646BE310E241CE2AD39ABC8FADDE936;" +
            "2232573 65BFB42A1078A49F71796558487F700150EC2111E1B6BD4E0346393C1C99782C;" +
            "260015 D34AA4BEC579826369CE57E6E112993E39B1951C11207C5FE44F2E27D2D7632B;" +
            "55616 A7CBB61F648E4E178A2C6BA65AE300406F8C6FDB557192E8E84D66DABCED19B9;" +
            "429 8A12514FD80B26A99EC27AEA30FE8CFBEA4C712E92D060F5846D97DC446FCC8B;" +
            "432 12FD673D3953F32D6018C6EC5958C335B30499E6C98038EAD02A9C70D88236DB;" +
            "1141 654970D9D870B344FD7C7E2ED241F136AAE7B184467438C03067C7AF06224C06;" +
            "1195 D9828B47075A358A808A3314396852CD557AE0D3AC8BA6E43C94217E98DD1F1C;" +
            "1194 6905556A728790EC164A351DB70ACF16533A63036C8A35A5BB90588D71453116;" +
            "1142 ECA2D1A6ACE162A9E96E771FA25FA0C9FF6C1119046E37CD1D2B73A71F5CCD8F;" +
            "1194 CA208D04561887AD2CDBF9B59291EDF95EFBEC4B5BDAA0AF6F93731E9E4C7BB5;" +
            "389151 D46DD50B4A36344E1DCC74A4917F93D01BC875BC5BD94B7238ABBCED2D4D4F57;" +
            "368216 D9B43C322392ACE55DC217205B7841C3DBE7787573C1079F73954AED98AEC3FC;" +
            "42913 377C4D07EEE79DCBEEEBC0F2812C128ACC7EAB486EF38E9AF4CDBAE9C03E9929;" +
            "47759 C3A55ACD3A1E4E1C6684B5322AE389EBBB7C6F463B4E3013954D2064515098D9;" +
            "47223 F8C35B5D856B036837EB769F7970096928EF21B22C0C788B5A7113DB14A340F1";

        internal static bool VisualvAvailable(ModManifest card, VersionManifest version) {
            return card != null && card.loadable && card.kind == VisualKind && card.id == VisualId &&
                Enabled(version) && version.mvga == "switch";
        }
        static NativeRecipe ReadRecipe(Env env) {
            string tmp = SafeFs.Under(env.Dir("scratch"), "native-" + Ids.New() + ".json");
            try {
                using (var input = typeof(Psvr2Release).Assembly.GetManifestResourceStream("GtavxrSuite.mvga-native-2-65.json")) {
                    if (input == null) throw new InvalidDataException("NATIVE_GRAPHICS_UNSUPPORTED");
                    using (var output = File.Open(tmp, FileMode.CreateNew, FileAccess.Write)) input.CopyTo(output);
                }
                NativeRecipe recipe = Json.Read<NativeRecipe>(tmp);
                if (recipe == null || recipe.jobs == null || recipe.jobs.Count != 31)
                    throw new InvalidDataException("NATIVE_GRAPHICS_RECIPE");
                return recipe;
            } finally { File.Delete(tmp); }
        }
        static NativePack VisualLayout(NativeRecipe recipe) {
            var pack = new NativePack { schema=VisualSchema, id=VisualId, name=VisualName, family="visualv",
                version="1.0.630", category="graphics", files=new List<NativePackFile>() };
            string[] rows = VisualInventory.Split(';');
            for (int i=0; i<rows.Length; ++i) {
                string[] parts = rows[i].Split(' ');
                pack.files.Add(new NativePackFile { path=recipe.jobs[i].path, bytes=Int32.Parse(parts[0],
                    System.Globalization.CultureInfo.InvariantCulture), sha256=parts[1] });
            }
            return pack;
        }
        static void PutEntry(ZipArchive zip, string name, byte[] data) {
            using (var output = zip.CreateEntry(name).Open()) output.Write(data, 0, data.Length);
        }
        // Local use only. Source all assets independently of any MVGA installation.
        internal static void ExportVisualv(Env env, string oiv, string output) {
            SafeFs.NoLinks(oiv);
            if (Sha256(oiv) != VisualOiv) throw new InvalidDataException("Expected the original VisualV 1.0.630 OIV.");
            var recipe = ReadRecipe(env);
            var pack = VisualLayout(recipe);
            var version = new Library(env).Version("gtavxr-1-0-5");
            if (!Enabled(version) || version.files == null) throw new InvalidDataException("INSTALL_REQUIRED");
            var game = new GtavxrSuite.Content.GameFiles(env.GameDir);
            var blobs = new Blobs(env);
            string tmp = output + "." + Ids.New() + ".tmp";
            try {
                using (var src = ZipFile.OpenRead(oiv))
                using (var dest = ZipFile.Open(tmp, ZipArchiveMode.Create)) {
                    for (int i=0; i<pack.files.Count; ++i) {
                        var member = pack.files[i];
                        string rel = member.path.Substring("gtavxr_mvga147/".Length).Replace("platform/", "x64/");
                        byte[] bytes;
                        if (i >= 26) {
                            string path = recipe.jobs[i].base_path;
                            bool found = false;
                            foreach (var shader in version.files)
                                if (shader.path == path && shader.sha256 == member.sha256 && shader.bytes == member.bytes) found = true;
                            if (!found) throw new InvalidDataException("Missing GTAVXR shader " + path);
                            bytes = File.ReadAllBytes(blobs.PathOf(member.sha256));
                        } else if (i==16 || i==17 || i>=19) {
                            string where; bool launch;
                            bytes = i < 19 ? game.ResourceBase("update/update.rpf", rel, out launch, out where) :
                                game.BaseOf("update/update.rpf", rel, out where);
                        } else {
                            var entry = src.GetEntry("content/update.rpf/" + rel);
                            if (entry == null || entry.Length != member.bytes) throw new InvalidDataException("VisualV member " + rel);
                            using (var stream = entry.Open())
                            using (var buffer = new MemoryStream()) { stream.CopyTo(buffer); bytes=buffer.ToArray(); }
                        }
                        if (bytes == null || bytes.Length != member.bytes || Digest(bytes) != member.sha256)
                            throw new InvalidDataException("VisualV source mismatch " + rel);
                        PutEntry(dest, member.path, bytes);
                    }
                    PutEntry(dest, NativeManifest, System.Text.Encoding.UTF8.GetBytes(Json.Encode(pack)));
                }
                File.Move(tmp, output);
            } finally { File.Delete(tmp); }
        }
        static string Digest(byte[] data) {
            using (var sha = SHA256.Create()) return BitConverter.ToString(sha.ComputeHash(data)).Replace("-", "");
        }
        static void SetLength(byte[] image, int offset, long expected, long value) {
            if (BitConverter.ToUInt32(image,offset) != expected) throw new InvalidDataException("VISUALV_TABLE_MISMATCH");
            Array.Copy(BitConverter.GetBytes(checked((uint)value)),0,image,offset,4);
        }
        // Use Suite's journaled SwapIn/SwapOut, including Recover on interruption.
        // Never modify the installed version record, the source blob, or GTA5.exe.
        internal static List<ReplaceRef> SessionSwaps(VersionManifest version, List<ModManifest> mods, Blobs blobs, Env env) {
            ModManifest selected = null;
            foreach (var mod in mods) if (mod.kind == VisualKind) selected = mod;
            if (selected == null) return version.replaces == null || version.replaces.Count == 0 ? null : version.replaces;
            if (!VisualvAvailable(selected,version) || version.launch == null || version.launch.exe != RuntimeName ||
                (version.replaces != null && version.replaces.Count != 0)) throw new InvalidDataException("VISUALV_VERSION");
            bool found=false;
            foreach (var f in version.files)
                if (f.path == RuntimeName && f.sha256 == OriginalRuntime && f.bytes == RuntimeBytes) found=true;
            if (!found) throw new InvalidDataException("VISUALV_BASELINE");
            var recipe = ReadRecipe(env);
            var layout = VisualLayout(recipe);
            if (selected.files == null || selected.files.Count != layout.files.Count ||
                selected.args == null || selected.args.Count != 1 || selected.args[0] != "-gtavxrMvga")
                throw new InvalidDataException("VISUALV_CARD");
            for (int i=0; i<layout.files.Count; ++i) {
                var slot = layout.files[i]; var file = selected.files[i];
                if (file == null || file.path != slot.path || file.sha256 != slot.sha256 || file.bytes != slot.bytes)
                    throw new InvalidDataException("VISUALV_CARD:" + slot.path);
                blobs.Verify(file.sha256,file.bytes);
            }
            blobs.Verify(OriginalRuntime,RuntimeBytes);
            if (!blobs.Has(VisualRuntime,RuntimeBytes)) {
                byte[] image = File.ReadAllBytes(blobs.PathOf(OriginalRuntime));
                for (int i=0; i<layout.files.Count; ++i) {
                    long oldLength = recipe.jobs[i].bytes, length = layout.files[i].bytes;
                    SetLength(image,0x216D3B0 + 24*i,oldLength,length);
                    if (i>=15 && i<=17) SetLength(image,0x23B3CF0 + 24*(i-15),oldLength,length);
                }
                if (Digest(image) != VisualRuntime) throw new InvalidDataException("VISUALV_RUNTIME");
                string temp = SafeFs.Under(env.Dir("scratch"),"visualv-" + Ids.New() + ".tmp");
                try {
                    using (var dst = File.Open(temp,FileMode.CreateNew,FileAccess.Write)) dst.Write(image,0,image.Length);
                    blobs.Put(temp,VisualRuntime,RuntimeBytes);
                } finally { File.Delete(temp); }
            }
            blobs.Verify(VisualRuntime,RuntimeBytes);
            return new List<ReplaceRef> { new ReplaceRef { path=RuntimeName, sha256=VisualRuntime,
                bytes=RuntimeBytes, original_sha256=OriginalRuntime, original_bytes=RuntimeBytes } };
        }

        const string NativeManifest = "gtavxr-native-graphics.json";

        internal static ModManifest ImportNativeGraphics(Env env, string path) {
            if (path == null || !File.Exists(path)) return null;
            if (path.EndsWith(".oiv", StringComparison.OrdinalIgnoreCase)) {
                SafeFs.NoLinks(path);
                if (new FileInfo(path).Length > 64L*1024*1024 || Sha256(path) != VisualOiv) return null;
                string archive = SafeFs.Under(env.Dir("scratch"),"visualv-" + Ids.New() + ".zip");
                try {
                    ExportVisualv(env,path,archive);
                    return ImportNativeGraphics(env,archive);
                } finally { File.Delete(archive); }
            }
            if (!path.EndsWith(".zip", StringComparison.OrdinalIgnoreCase)) return null;
            SafeFs.NoLinks(path);
            if (new FileInfo(path).Length > 256L * 1024 * 1024) return null;
            using (var zip = ZipFile.OpenRead(path)) {
                ZipArchiveEntry manifestEntry = null;
                foreach (var e in zip.Entries) if (e.FullName == NativeManifest) manifestEntry = e;
                if (manifestEntry == null) return null;
                string scratch = env.Dir("scratch/native-" + Ids.New());
                try {
                    NativePack pack = Json.Read<NativePack>(Extract(manifestEntry, Path.Combine(scratch, "manifest.json"), 1024 * 1024));
                    NativeRecipe recipe = ReadRecipe(env);
                    bool original = pack != null && pack.schema == VisualSchema;
                    if (pack == null || (!original && pack.schema != "gtavxr-native-graphics-v1")) throw new InvalidDataException("NATIVE_GRAPHICS_SCHEMA");
                    if (original) {
                        NativePack pinned = VisualLayout(recipe);
                        if (pack.id != VisualId || pack.family != pinned.family || pack.files == null || pack.files.Count != pinned.files.Count)
                            throw new InvalidDataException("VISUALV_MANIFEST");
                        for (int i=0; i<pinned.files.Count; ++i) {
                            var actual = pack.files[i]; var expected = pinned.files[i];
                            if (actual == null || actual.path != expected.path || actual.bytes != expected.bytes || actual.sha256 != expected.sha256)
                                throw new InvalidDataException("VISUALV_INVENTORY:" + expected.path);
                            recipe.jobs[i].bytes = expected.bytes;
                        }
                        pack = pinned;
                    } else if (pack.id == VisualId) throw new InvalidDataException("NATIVE_GRAPHICS_ID");
                    if (pack.id == null || !Regex.IsMatch(pack.id, "^[a-z0-9][a-z0-9-]{2,47}$") || pack.id.StartsWith("mvga", StringComparison.Ordinal) ||
                        pack.family == null || pack.family == "mvga")
                        throw new InvalidDataException("NATIVE_GRAPHICS_ID");
                    if (recipe == null || recipe.jobs == null || pack.files == null || pack.files.Count != recipe.jobs.Count || zip.Entries.Count != recipe.jobs.Count + 1)
                        throw new InvalidDataException("NATIVE_GRAPHICS_SLOTS");
                    var blobs = new Blobs(env);
                    var files = new List<FileRef>();
                    for (int i = 0; i < recipe.jobs.Count; ++i) {
                        NativeSlot slot = recipe.jobs[i]; NativePackFile file = pack.files[i];
                        if (file == null || file.path != slot.path || file.bytes != slot.bytes || file.sha256 == null)
                            throw new InvalidDataException("NATIVE_GRAPHICS_SLOT:" + slot.path);
                        ZipArchiveEntry entry = null;
                        foreach (var e in zip.Entries) if (e.FullName == slot.path) entry = e;
                        if (entry == null || entry.Length != slot.bytes) throw new InvalidDataException("NATIVE_GRAPHICS_SLOT:" + slot.path);
                        string tmp = Extract(entry, Path.Combine(scratch, i + ".bin"), slot.bytes);
                        if (!String.Equals(Sha256(tmp), file.sha256, StringComparison.OrdinalIgnoreCase))
                            throw new InvalidDataException("NATIVE_GRAPHICS_HASH:" + slot.path);
                        FileRef made = blobs.PutFile(tmp, slot.path);
                        blobs.Verify(made.sha256, made.bytes);
                        files.Add(new FileRef { path = slot.path, sha256 = made.sha256, bytes = made.bytes });
                    }
                    var library = new Library(env);
                    ModManifest existing = library.Mod(pack.id);
                    string kind = original ? VisualKind : "mvga-native";
                    if (existing != null && existing.kind != kind) throw new InvalidDataException("NATIVE_GRAPHICS_ID");
                    var card = new ModManifest { id = pack.id, name = pack.name ?? pack.id, version = pack.version ?? "", category = pack.category ?? "graphics",
                        added_utc = existing != null ? existing.added_utc : DateTime.UtcNow.ToString("o"), loadable = true, kind = kind,
                        files = files, args = new List<string> { "-gtavxrMvga" }, family = pack.family };
                    library.SaveMod(card);
                    return library.Mod(pack.id);
                } finally {
                    try { Directory.Delete(scratch, true); } catch (Exception) { }
                }
            }
        }
        static string Extract(ZipArchiveEntry entry, string target, long limit) {
            if (entry.Length > limit) throw new InvalidDataException("NATIVE_GRAPHICS_SIZE:" + entry.FullName);
            using (var input = entry.Open())
            using (var output = File.Create(target)) {
                var buffer = new byte[81920]; long total = 0; int n;
                while ((n = input.Read(buffer, 0, buffer.Length)) > 0) {
                    total += n;
                    if (total > limit) throw new InvalidDataException("NATIVE_GRAPHICS_SIZE:" + entry.FullName);
                    output.Write(buffer, 0, n);
                }
            }
            return target;
        }
        static string Sha256(string file) {
            using (var sha = SHA256.Create()) using (var s = File.OpenRead(file)) return BitConverter.ToString(sha.ComputeHash(s)).Replace("-", "");
        }

        internal static void Configure(VersionManifest version, StringDictionary variables) {
            if (!Enabled(version)) return;
            variables["CHEEKY_OPENXR_LAYER_DISABLE"] = "1";
            variables["DISABLE_XR_APILAYER_VIRTUALDESKTOP_OCULUS_COMPATIBILITY"] = "1";
        }

        static FileRef Extract(Blobs blobs, string directory, string name) {
            string temp = SafeFs.Under(directory, Guid.NewGuid().ToString("N") + ".tmp");
            try {
                using (var input = typeof(Psvr2Release).Assembly.GetManifestResourceStream(Prefix + name))
                using (var output = new FileStream(temp, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                    input.CopyTo(output);
                return blobs.PutFile(temp, name);
            } finally { File.Delete(temp); }
        }

        internal static void Place(VersionManifest version, List<FileRef> placed, Blobs blobs, string session) {
            if (!Enabled(version)) return;
            for (int i = placed.Count - 1; i >= 0; --i)
                if (String.Equals(placed[i].path, Rider, StringComparison.OrdinalIgnoreCase)) placed.RemoveAt(i);
            placed.Add(Extract(blobs, session, Rider));
        }

        internal static string Runtime(string stock, VersionManifest version, Blobs blobs) {
            if (!Enabled(version)) return stock;
            string directory = SafeFs.Under(Path.GetDirectoryName(stock), "psvr2-1.0.5-fork-bike-aim");
            Directory.CreateDirectory(directory);
            foreach (var member in version.runtime) {
                string destination = SafeFs.Under(directory, member.path);
                FileRef file = member;
                string expected = member.sha256;
                if (member.path == Bridge) expected = "7690C7E90C430B3B871B04DA719E879C97C023FFD175277EE84325ACF12C36B9";
                if (member.path == Trainer) expected = "342887904ADFE112674A8F22A1F31642B4313BB33FD0AA184D4F600860A4AA28";
                if (File.Exists(destination) && SafeFs.Hash(destination) == expected) continue;
                if (member.path == Bridge || member.path == Trainer) file = Extract(blobs, directory, member.path);
                if (!String.Equals(file.sha256, expected, StringComparison.OrdinalIgnoreCase))
                    throw new InvalidDataException("Unexpected PSVR2 payload: " + member.path);
                blobs.Materialize(file, destination);
            }
            return directory;
        }
    }
}
