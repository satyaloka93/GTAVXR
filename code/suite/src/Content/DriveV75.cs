using System;
using System.Collections.Generic;
using System.IO;
using System.Security.Cryptography;

namespace GtavxrSuite.Content {
    // The Legacy install manifest identifies the author’s four handling tables, including the three DLC overrides.
    internal static class DriveV75 {
        const string InstallManifest = "E56A45766010DECC17454D831244EC8C2927C67DF529B293FBB430906D0AD201";
        static readonly MergeMode Physics = new MergeMode();
        static readonly Dictionary<string,string> Handling = new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase) {
            {"handling.meta","7F53B415AEB7D1B017C9F358638F0740DAC950BEC7055697ED5E1BAAA5D68DA1"},
            {"mp25/handling.meta","E6F2E1A831AF3707D98302A1078A94BFFD30A6A6A464EC55F25D1F799A9FACF5"},
            {"mp25_2/handling.meta","F2E49A5D25B8EA7ADDF5C59388F1223267F6075C44EA2A3413325A1A3EF9D6E6"},
            {"mp26/handling.meta","1310CACF5D7AC67BACB246262F0C9404CCDC17194692E45A0BAC1166240BF896"}
        };

        static bool KnownManifest(string root) {
            var info = new FileInfo(Path.Combine(root, "assembly.xml"));
            return info.Exists && info.Length == 10484 && SafeFs.Hash(info.FullName) == InstallManifest;
        }

        internal static ModSource SelectOperations(ModSource source) {
            if (!KnownManifest(source.Root)) return source;
            string content = Path.Combine(source.Root,"content") + Path.DirectorySeparatorChar;
            var tables = new List<ModOp>();
            foreach (ModOp op in source.Ops) {
                string path = op.Source.Substring(content.Length).Replace('\\','/');
                string hash;
                if (!Handling.TryGetValue(path,out hash)) continue;
                if (SafeFs.Hash(op.Source) != hash) throw new InvalidDataException("Unexpected DriveV 7.5 handling table: " + path);
                op.Target = op.Target.TrimStart('/');
                tables.Add(op);
            }
            if (tables.Count != Handling.Count) throw new InvalidDataException("Incomplete DriveV 7.5 handling set.");
            source.Ops.Clear();
            source.Ops.AddRange(tables);
            return source;
        }

        // Decide once per input document. Sources sharing a target still get their own merge policy.
        internal static MergeMode ModeFor(KeyValuePair<string,byte[]> input) {
            if (!String.Equals(Path.GetFileName(input.Key),"handling.meta",StringComparison.OrdinalIgnoreCase)) return MergeMode.Xml;
            var parent = new DirectoryInfo(Path.GetDirectoryName(Path.GetFullPath(input.Key)));
            string key = "handling.meta";
            if (!String.Equals(parent.Name,"content",StringComparison.OrdinalIgnoreCase)) {
                key = parent.Name + "/" + key;
                parent = parent.Parent;
            }
            string expected;
            if (!Handling.TryGetValue(key,out expected) || parent == null || parent.Parent == null ||
                !String.Equals(parent.Name,"content",StringComparison.OrdinalIgnoreCase) || !KnownManifest(parent.Parent.FullName)) return MergeMode.Xml;
            using (var sha = SHA256.Create()) {
                string actual = BitConverter.ToString(sha.ComputeHash(input.Value)).Replace("-","");
                return actual == expected ? Physics : MergeMode.Xml;
            }
        }

        internal static FieldRule RuleFor(string path, MergeMode mode) {
            if (mode == Physics && path == "CHandlingDataMgr/HandlingData") return null;
            FieldRule rule;
            XmlMerge.FieldRules.TryGetValue(path,out rule);
            return rule;
        }

        internal static string CacheSource(string id, FileRef file) {
            return file.path == "assembly.xml" && file.sha256 == InstallManifest ? id + "/drivev75-handling-v1" : id;
        }
    }
}
