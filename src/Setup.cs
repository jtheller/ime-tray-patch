using System;
using System.Globalization;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Windows.Forms;
using Microsoft.Win32;

[assembly: AssemblyVersion("1.1.0.0")]
[assembly: AssemblyFileVersion("1.1.0.0")]
[assembly: AssemblyProduct("Compact IME Indicator")]

// Only this small controller uses the .NET Framework bundled with Windows 10.
// The desk band loaded by Explorer is native, and has no runtime dependency
// beyond Windows itself.
[ComImport, Guid("6D67E846-5B9C-4DB8-9CBC-DDE12F4254F1"),
 InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface ITrayDeskBand {
    [PreserveSig] int ShowDeskBand(ref Guid clsid);
    [PreserveSig] int HideDeskBand(ref Guid clsid);
    [PreserveSig] int IsDeskBandShown(ref Guid clsid);
    [PreserveSig] int DeskBandRegistrationChanged();
}

static class Setup {
    static readonly AppText windowsText=AppText.For(CultureInfo.CurrentUICulture.Name);
    static AppText ui=windowsText;
    const string ClassKey = @"Software\Classes\CLSID\{18B2E5A8-7754-461E-A411-44BD26586B50}";
    const string Category = @"Implemented Categories\{00021492-0000-0000-C000-000000000046}";
    static Guid id = new Guid("18B2E5A8-7754-461E-A411-44BD26586B50");
    static readonly Guid trayId = new Guid("E6442437-6C68-4F52-94DD-2CFED267EFB9");
    static readonly string folder = Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "JTWorks", "ImeTrayPatch");
    static readonly Lazy<string> payloadHash=new Lazy<string>(delegate {return Hash(Payload());});
    static string BundledDll {get {return Path.Combine(folder,"ImeTrayBand-"+payloadHash.Value.Substring(0,16)+".dll");}}

    [DllImport("user32.dll", CharSet=CharSet.Unicode)]
    static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string cls, string title);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)]
    static extern IntPtr GetProp(IntPtr h, string key);

    static string Registration() {
        using (RegistryKey k=Registry.CurrentUser.OpenSubKey(ClassKey + @"\InprocServer32"))
            return k == null ? null : k.GetValue(null) as string;
    }
    static bool Attached() {
        IntPtr t=FindWindowEx(IntPtr.Zero,IntPtr.Zero,"Shell_TrayWnd",null);
        if (t==IntPtr.Zero) return false;
        IntPtr n=FindWindowEx(t,IntPtr.Zero,"TrayNotifyWnd",null);
        if(n==IntPtr.Zero) return false;
        IntPtr b=FindWindowEx(n,IntPtr.Zero,"TrayInputIndicatorWClass",null);
        return b!=IntPtr.Zero && GetProp(b,"JTWorks.ImeTrayPatch.Attached.1")!=IntPtr.Zero;
    }
    static void CheckBuild() {
        int n=Environment.OSVersion.Version.Build;
        if(!Environment.Is64BitProcess || n<19041 || n>19045)
            throw new InvalidOperationException(ui["unsupported"]);
    }
    static void Refreshed(int hr) {
        if(hr<0) throw new COMException(ui.F("refreshError",Marshal.GetExceptionForHR(hr).Message),hr);
    }
    static ITrayDeskBand Tray() {
        return (ITrayDeskBand)Activator.CreateInstance(Type.GetTypeFromCLSID(trayId,true));
    }
    static void RequireUnchecked(ITrayDeskBand shell) {
        if(Attached() || shell.IsDeskBandShown(ref id)==0)
            throw new InvalidOperationException(ui.F("uncheck",RegisteredName(Registration())));
    }
    static string RegisteredName(string dll) {
        using(RegistryKey key=Registry.CurrentUser.OpenSubKey(ClassKey))
            return BandNames.Display(key,OurPath(dll)?dll:null,windowsText["name"]);
    }
    static string TargetName() {
        string current=Registration();
        return current!=null && String.Equals(current,BundledDll,StringComparison.OrdinalIgnoreCase)
            ? RegisteredName(current) : windowsText["name"];
    }
    static byte[] Payload() {
        using(Stream s=Assembly.GetExecutingAssembly().GetManifestResourceStream("ImeTrayBand.dll"))
        using(MemoryStream buf=new MemoryStream()) { s.CopyTo(buf); return buf.ToArray(); }
    }
    static string Hash(byte[] b) {
        using(SHA256 sha=SHA256.Create()) return BitConverter.ToString(sha.ComputeHash(b)).Replace("-","").ToLowerInvariant();
    }
    static bool OurPath(string path) {
        if (String.IsNullOrEmpty(path)) return false;
        string file=Path.GetFileName(path);
        return String.Equals(Path.GetDirectoryName(Path.GetFullPath(path)),folder,StringComparison.OrdinalIgnoreCase)
            && System.Text.RegularExpressions.Regex.IsMatch(file,@"^ImeTrayBand-[0-9a-f]{16}\.dll$");
    }
    static void CheckOwnership() {
        using(RegistryKey key=Registry.CurrentUser.OpenSubKey(ClassKey)) {
            if(key!=null && !OurPath(Registration()))
                throw new InvalidOperationException(ui["ownership"]);
        }
    }
    static void Register(string dll,BandNames previousNames=null) {
        using(RegistryKey key=Registry.CurrentUser.CreateSubKey(ClassKey)) {
            if(previousNames!=null) previousNames.Restore(key);
            else BandNames.Write(key,dll,windowsText["name"]);
            using(RegistryKey lib=key.CreateSubKey("InprocServer32")) {
                lib.SetValue(null,dll); lib.SetValue("ThreadingModel","Apartment");
            }
            using(RegistryKey category=key.CreateSubKey(Category)) {}
        }
    }
    static bool Clean(string keep) {
        if(!Directory.Exists(folder)) return true;
        bool clean=true;
        foreach(string dll in Directory.GetFiles(folder,"ImeTrayBand-*.dll")) {
            if(!OurPath(dll) || String.Equals(dll,keep,StringComparison.OrdinalIgnoreCase)) continue;
            try { File.Delete(dll); } catch(IOException) { clean=false; } catch(UnauthorizedAccessException) { clean=false; }
        }
        try { if(Directory.GetFileSystemEntries(folder).Length==0) Directory.Delete(folder,false); }
        catch(IOException) {} catch(UnauthorizedAccessException) {}
        return clean;
    }
    static string Install() {
        CheckBuild(); CheckOwnership();
        byte[] data=Payload();
        string hash=payloadHash.Value;
        string dll=BundledDll;
        string prev=Registration();
        BandNames previousNames=null;
        if(prev!=null) using(RegistryKey key=Registry.CurrentUser.OpenSubKey(ClassKey)) previousNames=new BandNames(key);
        ITrayDeskBand shell=Tray();
        try {
            if(prev!=null && !String.Equals(prev,dll,StringComparison.OrdinalIgnoreCase)) RequireUnchecked(shell);
            Directory.CreateDirectory(folder);
            if(!File.Exists(dll)) {
                string tmp=Path.Combine(folder,Guid.NewGuid().ToString("N")+".tmp");
                try { File.WriteAllBytes(tmp,data); File.Move(tmp,dll); }
                finally { if(File.Exists(tmp)) File.Delete(tmp); }
            } else if(Hash(File.ReadAllBytes(dll))!=hash) {
                throw new IOException(ui["checksum"]);
            }
            try {
                Register(dll);
                Refreshed(shell.DeskBandRegistrationChanged());
            } catch {
                if(prev==null) Registry.CurrentUser.DeleteSubKeyTree(ClassKey,false); else Register(prev,previousNames);
                shell.DeskBandRegistrationChanged();
                Clean(prev);
                throw;
            }
            Clean(dll);
            return Attached()?ui["enabled"]:ui.F("ready",RegisteredName(dll));
        } finally { Marshal.FinalReleaseComObject(shell); }
    }
    static string Uninstall() {
        CheckOwnership();
        if(Registration()!=null) {
            ITrayDeskBand shell=Tray();
            try {
                RequireUnchecked(shell);
                Registry.CurrentUser.DeleteSubKeyTree(ClassKey,false);
                Refreshed(shell.DeskBandRegistrationChanged());
            } finally { Marshal.FinalReleaseComObject(shell); }
        }
        return Clean(null)?ui["removed"]:ui["inUse"];
    }
    static string Status() {
        string current=Registration();
        if(current!=null && OurPath(current) && !String.Equals(current,BundledDll,StringComparison.OrdinalIgnoreCase))
            return ui.F("upgrade",RegisteredName(current));
        return ui[Attached()?"enabled":current!=null?"registered":"absent"];
    }
    static void OpenPanel() {
        Application.EnableVisualStyles();
        using(Form f=SetupPanel.Create(ui,TargetName(),Status,
                    delegate(bool install){return install?Install():Uninstall();})) Application.Run(f);
    }
    [STAThread] static int Main(string[] args) {
        try {
            int i=0;
            if(args.Length>=2 && args[0]=="--lang") {ui=AppText.For(args[1]);i=2;}
            if(args.Length==i) {OpenPanel();return 0;}
            var utf8=new System.Text.UTF8Encoding(false);
            Console.SetOut(new StreamWriter(Console.OpenStandardOutput(),utf8){AutoFlush=true});
            Console.SetError(new StreamWriter(Console.OpenStandardError(),utf8){AutoFlush=true});
            if(args.Length!=i+1) return 2;
            switch(args[i]) {
                case "--install": Console.WriteLine(Install()); break;
                case "--uninstall": Console.WriteLine(Uninstall()); break;
                case "--status": Console.WriteLine(Status()); break;
                default: return 2;
            }
            return 0;
        } catch(Exception e) { Console.Error.WriteLine(e.Message+" (0x"+e.HResult.ToString("X8")+")"); return 1; }
    }
}
