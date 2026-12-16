"""Read-only layout check for GTAVXR 1.0.5, VisualV 1.0.630 and local retail data.

Supply the original OIV, the 31-slot Suite recipe, the installed Suite data
directory and a directory with the retail common/data and x64/textures trees.
Print a candidate inventory. Never write the executable, mod library or game.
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


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("exe", "oiv", "recipe", "suite", "retail"):
        parser.add_argument("--" + key, type=Path, required=True)
    rows = inventory(parser.parse_args())
    print(json.dumps(dict(runtime=BASELINE, sources=Counter(r["source"] for r in rows),
                          changed_lengths=sum(r["previous_bytes"] != r["bytes"] for r in rows),
                          files=rows), indent=2))
