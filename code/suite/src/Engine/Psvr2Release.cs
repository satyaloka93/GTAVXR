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
                if (member.path == Bridge) expected = "CE9F48457C29DD8055493A0A8E01561EE57AC1ED8ED849E1C30009615EA14495";
                if (member.path == Trainer) expected = "DD9461560FA97615DBF51CBDDD2EFE54C047EE9293A0DD04ACCD37F4B1299987";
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
