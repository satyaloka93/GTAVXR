using System;
using System.Collections.Generic;
using System.Collections.Specialized;
using System.IO;
using System.Reflection;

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
                if (member.path == Bridge) expected = "523E87C0A47959C09B14A6EE8F0AB405914D758C5B36C575E3F3C4D897C7BF71";
                if (member.path == Trainer) expected = "B02F4EA5A49780C459C81CD91E0FB4FE64C03307FC3D9433BC2B440B114242F5";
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
