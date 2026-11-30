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
            string directory = SafeFs.Under(Path.GetDirectoryName(stock), "psvr2-1.0.5-1");
            Directory.CreateDirectory(directory);
            foreach (var member in version.runtime) {
                string destination = SafeFs.Under(directory, member.path);
                FileRef file = member;
                string expected = member.sha256;
                if (member.path == Bridge) expected = "B238E4487F77C5D0A280CCBF8277FD5485264FE2B904CBA36AEE310240F97F96";
                if (member.path == Trainer) expected = "87F19F826DD2083925C6314DAFC013CEC760AAA09CD7C218626F7D38C77E4D3B";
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
