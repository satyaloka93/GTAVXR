"""Check a local passenger overlay against the original Legacy XML and model map."""
from pathlib import Path
import sys
import xml.etree.ElementTree as ET


def verify(stock, overlay, vehicles):
    def records(path):
        return {(group.tag, item.findtext("Name")): item
                for group in ET.parse(path).getroot() for item in group.findall("Item")
                if item.findtext("Name")}

    old, new = records(stock), records(overlay)
    layouts = {"LAYOUT_" + s for s in (
        "BISON STANDARD STD_EXITFIXUP STD_LOWROOF STD_HABANERO STD_HIGHWINDOW "
        "LOW STD_STRATUM LOW_SENTINEL2 VAN VAN_PONY RANGER RANGER_SWAT RANGER_SANDKING"
    ).split()}
    changes = {k for k, v in old.items() if ET.tostring(v) != ET.tostring(new[k])}
    assert changes == {("VehicleLayoutInfos", layout) for layout in layouts}, changes
    added = set(new) - set(old)
    visited = set()

    def child(table, name):
        assert (table, name) in added, name
        visited.add((table, name))
        return new[table, name]

    def identical_except(a, b, pairs):
        expected = ET.tostring(a)
        for x, y in pairs:
            assert expected.count(x.encode()) == 1, x
            expected = expected.replace(x.encode(), y.encode())
        assert expected == ET.tostring(b), a.findtext("Name")

    for layout in sorted(layouts):
        key = ("VehicleLayoutInfos", layout)
        before = old[key].findall("Seats/Item")[1]
        after = new[key].findall("Seats/Item")[1]
        assert before.find("SeatInfo").get("ref").endswith("_FRONT_RIGHT")
        a, b = [seat.find("SeatAnimInfo").get("ref") for seat in (before, after)]
        identical_except(old[key], new[key], [(a, b)])
        seat = old["VehicleSeatAnimInfos", a]
        alt = child("VehicleSeatAnimInfos", b)
        c, d = [s.find("DriveByInfo").get("ref") for s in (seat, alt)]
        identical_except(seat, alt, [(a, b), (c, d)])
        info = old["VehicleDriveByInfos", c]
        variant = child("VehicleDriveByInfos", d)
        e, = [n.get("ref") for n in info.iter() if "ONE_HANDED_PS" in n.get("ref", "")]
        f, = [n.get("ref") for n in variant.iter() if n.get("ref", "").endswith("_PS_ANIM")]
        identical_except(info, variant, [(c,d), (e,f), (" LeftHandedFirstPersonAnims ", " ")])
        assert "LeftHandedUnarmedFirstPersonAnims" in variant.findtext("DriveByFlags")
        identical_except(old["VehicleDriveByAnimInfos", e], child("VehicleDriveByAnimInfos", f),
                         [(e, f)] + [("passenger_left_handed@" + suffix, "passenger_right_handed@" + suffix)
                                     for suffix in ("1h", "smg")])
    assert added == visited
    types = [(i.findtext("modelName"), i.findtext("type")) for i in ET.parse(vehicles).find("InitDatas")
             if i.findtext("layout") in layouts]
    cars = {name for name, kind in types if kind == "VEHICLE_TYPE_CAR"}
    assert {"bison2", "gauntlet", "coquette", "feltzer2", "burrito", "ambulance", "granger"} <= cars
    assert [n for n, k in types if k != "VEHICLE_TYPE_CAR"] == ["cargoplane"]
    print("PASS", len(changes), "front passenger references,", len(added), "private records,",
          len(cars), "car models plus shared cargoplane van layout")


if __name__ == "__main__":
    verify(*map(Path, sys.argv[1:]))
