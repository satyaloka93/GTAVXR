"""Write the deterministic DriveV import ticket recognized by the PSVR2.7 launcher."""
from pathlib import Path
import sys
from zipfile import ZipFile, ZipInfo

entry = ZipInfo("GTAVXR-DriveV.txt", date_time=(2026, 1, 1, 0, 0, 0))
entry.create_system = 0
entry.external_attr = 0x20
with ZipFile(Path(sys.argv[1]), "w") as archive:
    archive.writestr(entry, (
        "GTAVXR DriveV 7.5 Legacy handling import, version 1\r\n"
        "Select this ZIP in Mods > Add mod in GTAVXR PSVR2.7. Suite downloads "
        "PermissionToLand's original 7.5 archive from GTA5-Mods.com. For offline use "
        "select the original archive itself. Enable DriveV in your profile.\r\n"
        "https://www.gta5-mods.com/vehicles/drive-v-realistic-driving-car-handling\r\n"
    ).encode("ascii"))
