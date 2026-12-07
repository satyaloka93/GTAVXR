using System;
using System.Collections.Generic;
using System.IO;
using System.Security.Cryptography;
using System.IO.Compression;
using System.Net;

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

        const int ArchiveSize = 4332563;
        const string ArchiveHash = "96D11E27D3AB4F06C5E33413A691081B9C4C285AF2827BEA4EFDE05E22BB6CCF";
        const string TicketHash = "992EF239423EDBCE5C71697A5607C19F672C321DFC2CBFE529567C167EC0CC7E";
        const string InstallerHash = "F121CF674857F64D471B7B1586E468E4557B26A6EDFD2E5E67ADD44FA92D815A";
        const string ArchiveUrl = "https://files.gta5-mods.com/uploads/drive-v-realistic-driving-car-handling/6b9a30-DriveV%207.5.zip";

        static bool Matches(string path, int size, string hash) {
            var file = new FileInfo(path);
            return file.Exists && file.Length == size && SafeFs.Hash(path) == hash;
        }

        internal static bool ExtractInstaller(string path, string root) {
            if (!String.Equals(Path.GetExtension(path), ".zip", StringComparison.OrdinalIgnoreCase)) return false;
            if (Matches(path, 473, TicketHash)) {
                string beside = Path.Combine(Path.GetDirectoryName(Path.GetFullPath(path)), "6b9a30-DriveV 7.5.zip");
                if (Matches(beside, ArchiveSize, ArchiveHash)) path = beside;
                else {
                    path = Path.Combine(root, "DriveV.download");
                    try {
                        DownloadArchive(path);
                        ExtractVerified(path, root);
                    } catch (Exception e) {
                        throw new InvalidDataException("DriveV 7.5 import failed. Download the original 7.5 ZIP from " +
                            "https://www.gta5-mods.com/vehicles/drive-v-realistic-driving-car-handling and select it in Mods > Add mod.", e);
                    } finally {
                        if (File.Exists(path)) File.Delete(path);
                    }
                    return true;
                }
            } else if (!Matches(path, ArchiveSize, ArchiveHash)) return false;
            ExtractVerified(path, root);
            return true;
        }

        static void DownloadArchive(string path) {
            var request = (HttpWebRequest)WebRequest.Create(ArchiveUrl);
            request.UserAgent = "GTAVXR-DriveV-Importer/1.0";
            request.Timeout = request.ReadWriteTimeout = 30000;
            using (var response = request.GetResponse())
            using (var stream = response.GetResponseStream())
            using (var output = File.Create(path)) {
                byte[] buffer = new byte[65536];
                int count;
                while ((count = stream.Read(buffer, 0, buffer.Length)) > 0) {
                    if (output.Length + count > ArchiveSize) throw new InvalidDataException("Unexpected DriveV download size.");
                    output.Write(buffer, 0, count);
                }
            }
            if (!Matches(path, ArchiveSize, ArchiveHash)) throw new InvalidDataException("Unexpected DriveV 7.5 download.");
        }

        static void ExtractVerified(string path, string root) {
            string installer = Path.Combine(root, "Install.oiv");
            using (var zip = ZipFile.OpenRead(path)) {
                var entry = zip.GetEntry("Install.oiv");
                if (entry == null || entry.Length != 1150353) throw new InvalidDataException("Missing DriveV Legacy installer.");
                entry.ExtractToFile(installer);
            }
            if (!Matches(installer, 1150353, InstallerHash)) throw new InvalidDataException("Unexpected DriveV Legacy installer.");
        }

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
