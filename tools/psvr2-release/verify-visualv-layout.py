"""Read-only layout check for GTAVXR 1.0.5, VisualV 1.0.630 and local retail data.

Supply the original OIV, the 31-slot Suite recipe, the installed Suite data
directory and a directory with the retail common/data and x64/textures trees.
Print a candidate inventory. With --extended check the complete v3 ZIP
independently against the OIV, retail files and runtime shader blobs.
Never write the executable, mod library or game.
"""
import argparse
from collections import Counter
from hashlib import sha256
import json
from pathlib import Path
import struct
from xml.etree import ElementTree
import zipfile

BASELINE = "a6776e715859b9299a2951018fe639198fa7b7ccea5322985b6a06c99abe390d"
ORIGINAL_OIV = "cd3a2923637f93d068ea1ff33349a09196a61c46916ddd03ec9259dfa6080526"
PREFIX = "gtavxr_mvga147/"


def require(ok, msg):
    if not ok:
        raise ValueError(msg)


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def inventory(args):
    image = args.exe.read_bytes()
    require(sha256(image).hexdigest() == BASELINE, "Expected the original 1.0.5 runtime")
    # Offsets into the hash-identified file, not virtual addresses.
    table, stream, base = 0x216D3A0, 0x23B3CE0, 0x140000000

    def read_string(pointer):
        # All of these pointers reference the same read-only section.
        start = pointer - base - 0x3400
        require(0 < start < len(image), "invalid string pointer")
        return image[start:image.index(0, start, start + 160)].decode("ascii")

    jobs = read_json(args.recipe)["jobs"]
    require(len(jobs) == 31, "unexpected mount count")
    require(sha256(args.oiv.read_bytes()).hexdigest() == ORIGINAL_OIV, "Expected the inspected VisualV 1.0.630 OIV")
    installed = read_json(args.suite / "versions/gtavxr-1-0-5.json")
    shaders = {item["path"]: item for item in installed["files"]}
    result = []
    with zipfile.ZipFile(args.oiv) as oiv:
        members = Counter(oiv.namelist())
        for index, job in enumerate(jobs):
            root, name, length, version = struct.unpack_from("<QQII", image, table + 24 * index)
            rel = read_string(root).replace(":/", "/") + read_string(name)
            require((PREFIX + rel, length, version) ==
                    (job["path"], job["bytes"], job["resource_version"]), rel)
            asset = rel.replace("platform/", "x64/")
            member = "content/update.rpf/" + asset
            if index in (16, 17) or 19 <= index <= 25:
                require(not members[member], "Unexpected VisualV replacement " + member)
                origin = "retail"
                data = (args.retail / asset).read_bytes()
            elif index >= 26:
                origin = "gtavxr"
                file = shaders[job["base_path"]]
                digest = file["sha256"]
                require(len(digest) == 64 and digest == job["sha256"], rel)
                int(digest, 16)
                data = (args.suite / "blobs" / digest[:2] / digest).read_bytes()
                require(len(data) == length and sha256(data).hexdigest().upper() == digest, rel)
            else:
                origin = "visualv"
                require(members[member] == 1 and oiv.getinfo(member).file_size <= 16 << 20, member)
                data = oiv.read(member)
            row = dict(path=job["path"], source=origin, bytes=len(data),
                       sha256=sha256(data).hexdigest().upper(), previous_bytes=length)
            if rel.endswith(".xml"):
                xml = ElementTree.fromstring(data)
                if index == 2:
                    row["unique_modifiers"] = len({m.attrib["name"] for m in xml.findall("modifier")})
            if 15 <= index <= 17:
                leaf, full, size = struct.unpack_from("<QQI", image, stream + (index - 15) * 24)
                require(read_string(leaf) == Path(rel).name and read_string(full) == "platform:/" +
                        read_string(name) and size == length, "streaming table mismatch " + rel)
                magic, resource = struct.unpack_from("<4sI", data)
                require(magic == b"RSC7" and version == resource == 13 and len(data) < 0xffffff, rel)
                row["resource_version"] = resource
            result.append(row)
    return result


def verify_extended(args, rows):
    # Match the source archive independently of Suite's compiled-in inventory.
    existing = {row["path"] for row in rows}
    root = "content/update.rpf/"
    with zipfile.ZipFile(args.oiv) as oiv:
        for name in sorted(oiv.namelist()):
            if not name.startswith(root) or name.endswith(("/", "playerswitch.meta", ".bik")):
                continue
            path = PREFIX + name[len(root):].replace("x64/", "platform/")
            if path in existing:
                continue
            data = oiv.read(name)
            if name.endswith("/firefx.dat"):
                # Legacy reads the version before enabling comment handling.
                lines = data.splitlines(keepends=True)
                require(lines[2].strip() == b"1.00" and all(line.startswith(b"#") for line in lines[:2]), name)
                data = lines[2] + b"".join(lines[:2] + lines[3:])
            if name.endswith("/skydome.ytd"):
                require(struct.unpack_from("<4sI", data) == (b"RSC7", 13), name)
            if name.endswith("/v_clouds.rpf"):
                require(data[:4] == b"7FPR", name)
            rows.append(dict(path=path, source="visualv", bytes=len(data),
                             sha256=sha256(data).hexdigest().upper(), previous_bytes=None))
    require(len(rows) == 55, "wrong extended inventory")
    with zipfile.ZipFile(args.extended) as archive:
        manifest = "gtavxr-native-graphics.json"
        require(Counter(archive.namelist()) == Counter([manifest] + [r["path"] for r in rows]), "ZIP members")
        require(archive.getinfo(manifest).file_size <= 1 << 20, "manifest size")
        pack = json.loads(archive.read(manifest))
        require(pack["schema"] == "gtavxr-native-graphics-v3" and pack["id"] == "visualv-1-630-original"
                and pack["family"] == "visualv" and len(pack["files"]) == len(rows), "v3 manifest")
        for row, entry in zip(rows, pack["files"]):
            path = row["path"]
            require(all(entry[k] == row[k] for k in ("path", "bytes", "sha256")), "manifest " + path)
            require(archive.getinfo(path).file_size == row["bytes"] and
                    sha256(archive.read(path)).hexdigest().upper() == row["sha256"], "content " + path)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("exe", "oiv", "recipe", "suite", "retail"):
        parser.add_argument("--" + key, type=Path, required=True)
    parser.add_argument("--extended", type=Path, help="check a locally generated v3 ZIP")
    args = parser.parse_args()
    rows = inventory(args)
    if args.extended:
        verify_extended(args, rows)
    print(json.dumps(dict(runtime=BASELINE, sources=Counter(r["source"] for r in rows),
                          changed_lengths=sum(r["previous_bytes"] != r["bytes"] for r in rows[:31]),
                          files=rows), indent=2))
