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

selection = "IL_0000:  newobj     instance void GtavxrSuite.PlaySession/'<>c__DisplayClass23'::.ctor()"
replace_once(selection, """IL_0000: ldarg.2
    ldarg.3
    ldarg.0
    ldfld class GtavxrSuite.Blobs GtavxrSuite.PlaySession::blobs
    ldarg.0
    ldfld class GtavxrSuite.Env GtavxrSuite.PlaySession::env
    call void GtavxrSuite.Psvr2Release::ApplyMvgaGraphics(class GtavxrSuite.VersionManifest, class [mscorlib]System.Collections.Generic.List`1<class GtavxrSuite.ModManifest>, class GtavxrSuite.Blobs, class GtavxrSuite.Env)
    """ + selection.split(":  ",1)[1])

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
