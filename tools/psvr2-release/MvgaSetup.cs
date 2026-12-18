// Build with Build-MvgaSetup.ps1 against the release launcher. No mod files are embedded.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.CompilerServices;
using System.Security.Cryptography;
using System.Windows.Forms;
using Microsoft.Win32;

internal static class MvgaSetup {
#if VISUALV
    public const string Label="GTAVXR  |  VisualV 1.0.630";
    public const string Title="VisualV 1.0.630 (Extended VR)",Restore="Disable VisualV",
        ChooseProfile="Choose the profile where you want VisualV enabled",
        SelectFile="Choose VisualV.oiv or the GTAVXR Extended ZIP.",
        Lighting="Enabling VisualV turns off MVGA and the older native VisualV in this profile.",
        Pattern="VisualV 1.0.630|*.oiv;*.zip";
#else
    public const string Label="GTAVXR  |  MVGA 2.65";
    public const string Title="Make Visuals Great Again 2.65",Restore="Restore lighting",
        ChooseProfile="Choose the profile where you want MVGA enabled",
        SelectFile="Choose Make Visuals Great Again - v2.65.zip. Keep the ZIP intact.",
        Lighting="Enabling MVGA deselects native VisualV here. Lighting affects all MVGA profiles.",
        Pattern="Original MVGA archive|*.zip";
#endif
    const string Release="AB114A405E9882E60EF725BCC01B656374D4E24ABF310A04179D2CC4F4C7B255";
    const string Stock="83469B72C10F2D35F9F6025C4E31C75AE7632E413165B46343749DE5A31FFF7C";
    public static readonly string Local=Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
    public static readonly string Here=AppDomain.CurrentDomain.BaseDirectory;
    public static string Launcher,Library,Archive,Profile,Mode="gui";
    public static Assembly Engine;
    public static string Hash(byte[] data){
        using(var sha=SHA256.Create())return BitConverter.ToString(sha.ComputeHash(data)).Replace("-","");
    }
    static IEnumerable<string> Candidates(){
        yield return Path.Combine(Here,"GTAVXR.exe");
        string desktop=Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory);
        string shortcut=Path.Combine(desktop,"GTAVXR (PSVR2).lnk");
        if(File.Exists(shortcut)){
            string target=null;
            try{
                dynamic shell=Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell"));
                target=shell.CreateShortcut(shortcut).TargetPath;
            }catch(Exception){}
            if(!String.IsNullOrEmpty(target))yield return target;
        }
        var roots=new[]{Here,Path.GetFullPath(Path.Combine(Here,"..","..")),Path.Combine(Local,"GTAVXR-PSVR2","Switcher")};
        foreach(var root in roots){
            var saved=Path.Combine(root,"launcher-path.local.txt");
            string path=null;
            try{if(File.Exists(saved)&&new FileInfo(saved).Length<8192)path=File.ReadAllText(saved).Trim();}catch(IOException){}
            if(!String.IsNullOrEmpty(path))yield return path;
        }
        yield return Path.Combine(Local,"Programs","GTAVXR","GTAVXR.exe");
    }
    public static string Browse(string title,string filter){
        using(var dlg=new OpenFileDialog{Title=title,Filter=filter,CheckFileExists=true,RestoreDirectory=true})
            return dlg.ShowDialog()==DialogResult.OK?dlg.FileName:null;
    }
    static bool LocalFile(string path){
        return !String.IsNullOrWhiteSpace(path)&&Path.IsPathRooted(path)&&!path.StartsWith(@"\\")&&
            new DriveInfo(Path.GetPathRoot(path)).DriveType!=DriveType.Network&&File.Exists(path);
    }
    static bool Choose(string path,bool explicitChoice){
        if(!LocalFile(path) || !String.Equals(Path.GetFileName(path),"GTAVXR.exe",StringComparison.OrdinalIgnoreCase)
            || new FileInfo(path).Length>128*1024*1024)return false;
        var data=File.ReadAllBytes(path);
        string hash=Hash(data);
        if(hash==Stock){
            if(explicitChoice)throw new InvalidOperationException("Upstream is active. Switch to PSVR2.12 and try again.");
            return false;
        }
        if(hash!=Release){
#if VISUALV
            return false;
#else
            // Never execute an unrecognized candidate during discovery. Local
            // builds are opt-in from the interactive picker only.
            if(!explicitChoice||Mode!="gui")return false;
            try{
                if(AssemblyName.GetAssemblyName(path).Name!="GTAVXR")return false;
                var probe=Assembly.ReflectionOnlyLoad(data);
                if(!probe.GetManifestResourceNames().Contains("GtavxrSuite.Psvr2.gtavxr_native_openxr.dll") ||
                   probe.GetType("GtavxrSuite.Psvr2Release")==null)return false;
            }catch(BadImageFormatException){return false;}
            var message="This is a custom build. Setup will run code from the launcher you selected. Continue only if you trust this build and it supports PSVR2.12 lighting.\n\n"+path+"\nSHA-256  "+hash;
            if(MessageBox.Show(message,Label,MessageBoxButtons.YesNo,MessageBoxIcon.Warning,
                MessageBoxDefaultButton.Button2)!=DialogResult.Yes)return false;
#endif
        }
        Launcher=Path.GetFullPath(path);
        // Load into the ordinary binding context as well as resolving portable
        // locations. An adjacent GTAVXR.exe must not create two type identities.
        using(var locked=File.OpenRead(Launcher)){
            using(var sha=SHA256.Create()){
                if(BitConverter.ToString(sha.ComputeHash(locked)).Replace("-","")!=hash)
                    throw new IOException("Launcher changed. Please reopen setup.");
            }
            Engine=Assembly.LoadFrom(Launcher);
        }
        AppDomain.CurrentDomain.AssemblyResolve+=(sender,e)=>e.Name==Engine.FullName?Engine:null;
        return true;
    }
    static bool Locate(){
        const string hint="Select your PSVR2.12 GTAVXR.exe (the Target of your usual shortcut).";
        if(Launcher!=null){
            if(!Choose(Path.GetFullPath(Launcher),true))throw new InvalidDataException(hint);
            return true;
        }
        foreach(string p in Candidates().Distinct(StringComparer.OrdinalIgnoreCase)){
            try{if(Choose(p,false))return true;}
            catch(IOException){}catch(UnauthorizedAccessException){}catch(ArgumentException){}
        }
        if(Mode!="gui")throw new InvalidDataException(hint);
        for(;;){
            var p=Browse(hint,"PSVR2.12 launcher|GTAVXR.exe");
            if(p==null)return false;
            if(Choose(p,true))return true;
            MessageBox.Show("This is not the published PSVR2.12 launcher. Use the PSVR2.12 switcher first, or select a different installation.",Label);
        }
    }
    public static string Downloads(){
        using(var key=Registry.CurrentUser.OpenSubKey(@"Software\Microsoft\Windows\CurrentVersion\Explorer\User Shell Folders")){
            var s=key==null?null:key.GetValue("{374DE290-123F-4565-9164-39C4925E467B}") as string;
            return s??Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile),"Downloads");
        }
    }
    public static string FindArchive(){
        string downloads=Downloads();
        foreach(var folder in new[]{Here,downloads,Path.Combine(downloads,"GTAMODS")}){
#if VISUALV
            string[] names={"VisualV-1.0.630-GTAVXR-Extended.zip","VisualV.oiv"};
#else
            string[] names={"Make Visuals Great Again - v2.65.zip"};
#endif
            foreach(string name in names){
                string candidate=Path.Combine(folder,name);
                if(LocalFile(candidate))return candidate;
            }
        }
        return null;
    }
    [STAThread]
    static int Main(string[] args){
        try{
            for(int i=0;i<args.Length;++i){
                switch(args[i]){
                    case "--install":case "--status":case "--restore":Mode=args[i].Substring(2);break;
                    case "--launcher":Launcher=args[++i];break;
                    case "--library":Library=Path.GetFullPath(args[++i]);break;
                    case "--profile":Profile=args[++i];break;
                    case "--oiv":case "--zip":Archive=Path.GetFullPath(args[++i]);break;
                    default:
                        if(args.Length!=1||!File.Exists(args[i]))throw new ArgumentException(SelectFile);
                        Archive=Path.GetFullPath(args[i]);break;
                }
            }
            if(Mode=="gui"){Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);}
            if(!Locate())return 1;
            return Run();
        }catch(Exception ex){
            string error=ex.GetBaseException().Message;
            if(Mode=="gui")MessageBox.Show(error,Label,MessageBoxButtons.OK,MessageBoxIcon.Error);
            else Console.Error.WriteLine(error);
            return 1;
        }
    }
    [MethodImpl(MethodImplOptions.NoInlining)]
    static int Run(){
        var library=new MvgaLibrary(Library);
        if(Mode!="gui"){
            Console.WriteLine(library.Perform(Mode,Profile??library.Selected,Archive));
            return 0;
        }
        using(var form=new MvgaWindow(library))Application.Run(form);
        return 0;
    }
}

internal sealed class MvgaWindow:Form {
    readonly MvgaLibrary library;
    readonly ComboBox profiles=new ComboBox{DropDownStyle=ComboBoxStyle.DropDownList};
    readonly TextBox zip=new TextBox();
    readonly Button browse=new Button{Text="Browse..."},install=new Button{Text="Install and enable"},restore=new Button{Text=MvgaSetup.Restore};
    readonly Label status=new Label();
    void Row(string text,int y){
        var label=new Label{Text=text,AutoEllipsis=true};
        label.SetBounds(20,y,630,24);Controls.Add(label);
    }
    public MvgaWindow(MvgaLibrary lib){
        library=lib;
        Text=MvgaSetup.Label;AutoScaleMode=AutoScaleMode.Dpi;AutoScaleDimensions=new SizeF(96F,96F);
        Font=new Font("Segoe UI",10);
        ClientSize=new Size(675,464);StartPosition=FormStartPosition.CenterScreen;
        FormBorderStyle=FormBorderStyle.FixedDialog;MaximizeBox=false;
        var title=new Label{Text=MvgaSetup.Title,Font=new Font("Segoe UI",16,FontStyle.Bold)};
        title.SetBounds(18,14,640,36);Controls.Add(title);
        Row("Suite library    "+lib.Root,58);
        Row("GTA V Legacy    "+lib.Game,84);
        Row(MvgaSetup.ChooseProfile,122);
        profiles.SetBounds(20,149,627,32);
        foreach(var p in lib.Profiles)profiles.Items.Add(p.Value+"   ("+p.Key+")");
        profiles.SelectedIndex=lib.Profiles.FindIndex(p=>p.Key==lib.Selected);
#if VISUALV
        Row(lib.Installed?"Browse to update the shared card, or leave blank to reuse it.":MvgaSetup.SelectFile,196);
        zip.Text=MvgaSetup.Archive??(lib.Installed?"":MvgaSetup.FindArchive()??"");
#else
        Row(lib.Installed?"Setup will verify and reuse the installed files.":MvgaSetup.SelectFile,196);
        browse.Enabled=zip.Enabled=!lib.Installed;
        zip.Text=lib.Installed?"Using the existing Suite card":MvgaSetup.Archive??MvgaSetup.FindArchive()??"";
#endif
        zip.SetBounds(20,224,516,30);browse.SetBounds(542,222,105,31);
        browse.Click+=(s,e)=>{
            var file=MvgaSetup.Browse(MvgaSetup.SelectFile,MvgaSetup.Pattern);
            if(file!=null)zip.Text=file;
        };
        Row(MvgaSetup.Lighting,273);
        Row("Close GTA and GTAVXR before making changes. No OpenIV or game file edits.",299);
        status.SetBounds(20,336,635,52);
        profiles.SelectedIndexChanged+=(s,e)=>RefreshStatus();
        install.SetBounds(20,402,207,40);restore.SetBounds(238,402,197,40);
        var done=new Button{Text="Close",DialogResult=DialogResult.Cancel};
        done.SetBounds(528,402,119,40);CancelButton=done;
        install.Click+=(s,e)=>Apply("install");
        restore.Click+=(s,e)=>Apply("restore");
        Controls.AddRange(new Control[]{profiles,zip,browse,install,restore,done,status});
        RefreshStatus();
    }
    string Id {get{return profiles.SelectedIndex<0?null:library.Profiles[profiles.SelectedIndex].Key;}}
    void RefreshStatus(){
        install.Enabled=Id!=null;
        #if VISUALV
        restore.Enabled=Id!=null && library.Enabled(Id);
#else
        restore.Enabled=library.Overlay;
#endif
        status.Text=Id==null?"Choose a profile to continue.":library.Description(Id);
    }
    void Apply(string mode){
        if(mode=="install" && !library.Installed && String.IsNullOrWhiteSpace(zip.Text)){
            browse.PerformClick();if(String.IsNullOrWhiteSpace(zip.Text))return;
        }
#if VISUALV
        if(mode=="install" && library.Installed && !String.IsNullOrWhiteSpace(zip.Text) &&
           MessageBox.Show(this,"Replace the VisualV files for every profile using this card? Only the selected profile will change which mods are enabled.",
               MvgaSetup.Label,MessageBoxButtons.YesNo,MessageBoxIcon.Question)!=DialogResult.Yes)return;
#endif
        try{
            UseWaitCursor=true;status.Text="Checking the library and lighting files...";Refresh();
            string message=library.Perform(mode,Id,zip.Text.Trim().Trim('"'));
            RefreshStatus();
#if VISUALV
            if(mode=="install")zip.Clear();
#else
            if(library.Installed){zip.Enabled=browse.Enabled=false;zip.Text="Using the existing Suite card";}
#endif
            MessageBox.Show(this,message,MvgaSetup.Label,MessageBoxButtons.OK,MessageBoxIcon.Information);
        }catch(Exception ex){
            RefreshStatus();
            MessageBox.Show(this,ex.GetBaseException().Message,MvgaSetup.Label,MessageBoxButtons.OK,MessageBoxIcon.Error);
        }finally{UseWaitCursor=false;}
    }
}
