"""Link the fork's Suite integration to the exact retail-capable upstream 1.0.5 launcher.

Run ildasm /utf8 on stock GTAVXR.exe and on Psvr2Release.cs compiled against it.
Keep the original resources in the ildasm output directory. See the release README.
"""
import argparse
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument("directory", type=Path)
directory = parser.parse_args().directory
source = (directory / "stock.il").read_text(encoding="utf-8-sig")
helper = (directory / "helper.il").read_text(encoding="utf-8-sig")
start = helper.index(".class private abstract auto ansi sealed beforefieldinit GtavxrSuite.Psvr2Release")
end = helper.index("} // end of class GtavxrSuite.Psvr2Release", start) + 1
source += "\n" + helper[start:end].replace("[GTAVXR]GtavxrSuite.", "GtavxrSuite.") + "\n"

drive_class = ".class private abstract auto ansi sealed beforefieldinit GtavxrSuite.Content.DriveV75"
start = helper.index(drive_class)
end = helper.index("} // end of class GtavxrSuite.Content.DriveV75", start) + 1
source += "\n" + helper[start:end].replace("[GTAVXR]GtavxrSuite.", "GtavxrSuite.") + "\n"

def replace_once(old, new):
    global source
    if source.count(old) != 1:
        raise ValueError("Unexpected 1.0.5 launcher at " + old)
    source = source.replace(old, new)

replace_once("IL_00ae:  stloc.3\n      IL_00af:  ldloc.3\n      IL_00b0:  brfalse.s  IL_00bd",
             """IL_00ae:  stloc.3
      ldarg.2
      ldloc.3
      call bool GtavxrSuite.Psvr2Release::ReplacesMod(class GtavxrSuite.VersionManifest, class GtavxrSuite.ModManifest)
      brtrue IL_0169
      IL_00af:  ldloc.3
      IL_00b0:  brfalse.s  IL_00bd""")

# Include the same session provider used in the combined launcher.
name = "GtavxrSuite.MgReceiverContent"
start = helper.index(".class public abstract auto ansi sealed beforefieldinit " + name)
end = helper.index("} // end of class " + name, start) + 1
source += "\n" + helper[start:end].replace("[GTAVXR]GtavxrSuite.", "GtavxrSuite.") + "\n"
replace_once('    IL_02e8:  stloc.s    V_14\n    IL_02ea:  ldloc.s    V_13', """    IL_02e8:  stloc.s    V_14
              ldloc.0
              ldloc.1
              ldloc.s    V_14
              ldarg.0
              ldfld      class GtavxrSuite.Blobs GtavxrSuite.PlaySession::blobs
              ldarg.0
              ldfld      class GtavxrSuite.Env GtavxrSuite.PlaySession::env
              call       bool GtavxrSuite.MgReceiverContent::Apply(class GtavxrSuite.Profile, class GtavxrSuite.VersionManifest, class [mscorlib]System.Collections.Generic.List`1<class GtavxrSuite.ModManifest>, class GtavxrSuite.Blobs, class GtavxrSuite.Env)
              pop
    IL_02ea:  ldloc.s    V_13""")

selection = "IL_0000:  newobj     instance void GtavxrSuite.PlaySession/'<>c__DisplayClass23'::.ctor()"
replace_once(selection, """IL_0000: ldarg.2
    ldarg.3
    ldarg.0
    ldfld class GtavxrSuite.Blobs GtavxrSuite.PlaySession::blobs
    ldarg.0
    ldfld class GtavxrSuite.Env GtavxrSuite.PlaySession::env
    call void GtavxrSuite.Psvr2Release::ApplyMvgaGraphics(class GtavxrSuite.VersionManifest, class [mscorlib]System.Collections.Generic.List`1<class GtavxrSuite.ModManifest>, class GtavxrSuite.Blobs, class GtavxrSuite.Env)
    """ + selection.split(":  ",1)[1])

# Add mod: a native graphics pack (VisualV fitted for the native mount) becomes a card before the stock importers run.
import_archive = """IL_0000:  ldarg.0
    IL_0001:  ldfld      class GtavxrSuite.Env GtavxrSuite.Importers::env
    IL_0006:  ldarg.0
    IL_0007:  ldfld      class GtavxrSuite.Library GtavxrSuite.Importers::lib
    IL_000c:  ldstr      "gtavxr-1-0-5"
    IL_0011:  callvirt   instance class GtavxrSuite.VersionManifest GtavxrSuite.Library::Version(string)
    IL_0016:  ldarg.1
    IL_0017:  call       class [mscorlib]System.Collections.Generic.List`1<class GtavxrSuite.FileRef> GtavxrSuite.MvgaOptional::TryImport("""
replace_once(import_archive, """ldarg.0
    ldfld class GtavxrSuite.Env GtavxrSuite.Importers::env
    ldarg.1
    call class GtavxrSuite.ModManifest GtavxrSuite.Psvr2Release::ImportNativeGraphics(class GtavxrSuite.Env, string)
    dup
    brfalse.s GxNativeGraphicsNone
    ret
    GxNativeGraphicsNone: pop
    """ + import_archive)

# Give the separate original-texture card a capability only this launcher
# understands. Older launchers will leave the unsupported card inactive.
works = """WorksWith(class GtavxrSuite.VersionManifest v) cil managed
  {
    // Code size       204 (0xcc)
    .maxstack  2
    IL_0000:  ldarg.0"""
replace_once(works, works.replace("IL_0000:  ldarg.0", """ldarg.0
    ldarg.1
    call bool GtavxrSuite.Psvr2Release::VisualvAvailable(class GtavxrSuite.ModManifest, class GtavxrSuite.VersionManifest)
    brfalse.s IL_0000
    ldc.i4.1
    ret
    IL_0000:  ldarg.0"""))

# PlayOwned has a journaled replacement transaction for the lifetime of a
# session. Use it after GameLayer.Apply. Leave install/repair and the persisted
# version manifest on the original 1.0.5 file.
swap_start = "IL_0638:  ldloc.1\n        IL_0639:  callvirt   instance class [mscorlib]System.Collections.Generic.List`1<class GtavxrSuite.ReplaceRef> GtavxrSuite.VersionManifest::get_replaces()"
swap_end = "IL_065b:  ldloc.s    V_16\n        IL_065d:  ldc.i4.1\n        IL_065e:  callvirt   instance void GtavxrSuite.SessionRecord::set_swapped(bool)"
swap_at = source.index(swap_start)
swap = source[swap_at:source.index(swap_end,swap_at)]
if (swap.count("VersionManifest::get_replaces()") != 3 or "SessionRecord::set_swaps(" not in swap
    or "IL_05da:  ldloc.s    V_14" not in source[swap_at-4000:swap_at] or "brfalse.s  IL_067a" not in swap):
    raise ValueError("Unexpected session replacement block")
replace_once(swap, """IL_0638:  ldloc.s V_16
        ldloc.1
        ldloc.s V_14
        ldarg.0
        ldfld class GtavxrSuite.Blobs GtavxrSuite.PlaySession::blobs
        ldarg.0
        ldfld class GtavxrSuite.Env GtavxrSuite.PlaySession::env
        call class [mscorlib]System.Collections.Generic.List`1<class GtavxrSuite.ReplaceRef> GtavxrSuite.Psvr2Release::SessionSwaps(class GtavxrSuite.VersionManifest, class [mscorlib]System.Collections.Generic.List`1<class GtavxrSuite.ModManifest>, class GtavxrSuite.Blobs, class GtavxrSuite.Env)
        callvirt instance void GtavxrSuite.SessionRecord::set_swaps(class [mscorlib]System.Collections.Generic.List`1<class GtavxrSuite.ReplaceRef>)
        ldloc.s V_16
        callvirt instance class [mscorlib]System.Collections.Generic.List`1<class GtavxrSuite.ReplaceRef> GtavxrSuite.SessionRecord::get_swaps()
        brfalse.s IL_067a
        """)

resources = ("gtavxr_native_openxr.dll", "gtavxr_trainer.dll", "GtavxrPsvr2Crouch.dll")
replace_once(".module GTAVXR.exe", "".join(".mresource public GtavxrSuite.Psvr2." + r + "\n{\n}\n" for r in resources) + ".module GTAVXR.exe")
replace_once("IL_06b5:  callvirt   instance void GtavxrSuite.SessionRecord::set_script_host(bool)",
             """IL_06b5: ldloc.1
        call bool GtavxrSuite.Psvr2Release::Enabled(class GtavxrSuite.VersionManifest)
        or
        callvirt instance void GtavxrSuite.SessionRecord::set_script_host(bool)""")
replace_once("IL_00eb:  ldarg.1\n    IL_00ec:  ldloc.3\n    IL_00ed:  callvirt   instance void GtavxrSuite.SessionRecord::set_scripts_placed",
             """IL_00eb: ldarg.3
    ldloc.3
    ldarg.0
    ldfld class GtavxrSuite.Blobs GtavxrSuite.PlaySession::blobs
    ldarg.0
    ldarg.1
    callvirt instance string GtavxrSuite.SessionRecord::get_id()
    call instance string GtavxrSuite.PlaySession::SessionDir(string)
    call void GtavxrSuite.Psvr2Release::Place(class GtavxrSuite.VersionManifest, class [mscorlib]System.Collections.Generic.List`1<class GtavxrSuite.FileRef>, class GtavxrSuite.Blobs, string)
    ldarg.1
    IL_00ec: ldloc.3
    IL_00ed: callvirt instance void GtavxrSuite.SessionRecord::set_scripts_placed""")
replace_once("IL_0017:  ret\n  } // end of method PlaySession::RuntimeDir", """IL_0017: ldarg.1
    ldarg.0
    ldfld class GtavxrSuite.Blobs GtavxrSuite.PlaySession::blobs
    call string GtavxrSuite.Psvr2Release::Runtime(string, class GtavxrSuite.VersionManifest, class GtavxrSuite.Blobs)
    ret
  } // end of method PlaySession::RuntimeDir""")
replace_once("IL_0297:  stloc.s    V_8\n    IL_0299:  ldc.i4.s   9", """IL_0297: stloc.s V_8
    ldarg.3
    ldloc.s V_8
    call void GtavxrSuite.Psvr2Release::Configure(class GtavxrSuite.VersionManifest, class [System]System.Collections.Specialized.StringDictionary)
    IL_0299: ldc.i4.s 9""")
capture_entry = "valuetype [mscorlib]System.TimeSpan V_12)\n    IL_0000:  ldarg.1\n    IL_0001:  callvirt   instance bool GtavxrSuite.SessionRecord::get_script_host()"
replace_once(capture_entry, capture_entry.replace("IL_0000:  ldarg.1", """IL_0000:  ldarg.1
    call void GtavxrSuite.Psvr2Release::RestoreLegacyJump(class GtavxrSuite.SessionRecord)
    ldarg.1"""))
untar = "IL_0180:  call       void GtavxrSuite.ContentSources::Untar(string,\n                                                                    string)"
replace_once(untar, """IL_0180: call bool GtavxrSuite.Content.DriveV75::ExtractInstaller(string,string)
        brtrue IL_0185
        ldloc.3
        ldloc.s V_5
        call void GtavxrSuite.ContentSources::Untar(string,string)""")
replace_once("IL_00f5:  ldloc.0\n    IL_00f6:  ret\n  } // end of method ModSource::FromOiv",
             "IL_00f5: ldloc.0\n    call class GtavxrSuite.Content.ModSource GtavxrSuite.Content.DriveV75::SelectOperations(class GtavxrSuite.Content.ModSource)\n    ret\n  } // end of method ModSource::FromOiv")
replace_once("IL_005d:  ldsfld     class GtavxrSuite.Content.MergeMode GtavxrSuite.Content.MergeMode::Xml\n      IL_0062:",
             "IL_005d: ldloc.3\n      call class GtavxrSuite.Content.MergeMode GtavxrSuite.Content.DriveV75::ModeFor(valuetype [mscorlib]System.Collections.Generic.KeyValuePair`2<string,uint8[]>)\n      IL_0062:")
rule_start = source.index("IL_0044:  ldsfld     class [mscorlib]System.Collections.Generic.Dictionary`2<string,class GtavxrSuite.Content.FieldRule> GtavxrSuite.Content.XmlMerge::FieldRules")
rule_end = source.index("IL_0057:  ldloc.1", rule_start)
replace_once(source[rule_start:rule_end], """IL_0044: ldloc.s V_16
    ldarg.3
    ldarg.s mode
    call class GtavxrSuite.Content.FieldRule GtavxrSuite.Content.DriveV75::RuleFor(string, class GtavxrSuite.Content.MergeMode)
    stfld class GtavxrSuite.Content.FieldRule GtavxrSuite.Content.XmlMerge/'<>c__DisplayClass30'::rule
    """)
replace_once("IL_012e:  br.s       IL_01ad", "IL_012e: br IL_01ad")
replace_once("IL_015f:  ldloc.0\n        IL_0160:  ldloc.3\n        IL_0161:",
             "IL_015f: ldloc.0\n        ldloc.3\n        ldloc.s V_5\n        call string GtavxrSuite.Content.DriveV75::CacheSource(string, class GtavxrSuite.FileRef)\n        IL_0161:")
(directory / "port.il").write_text(source, encoding="utf-8-sig")
