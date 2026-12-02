using System;
using System.Runtime.InteropServices;
using System.Text;
using Microsoft.Win32;

// Windows uses MenuTextPUI for the classic Toolbars submenu. Keep a literal
// default for older consumers and a LocalizedString for the COM display name.
sealed class BandNames {
    const int StringId=101; // Also used by the native STRINGTABLE generator.
    static readonly string[] names={"","MenuTextPUI","LocalizedString"};
    readonly object[] old=new object[names.Length];
    readonly RegistryValueKind[] kinds=new RegistryValueKind[names.Length];

    internal BandNames(RegistryKey key) {
        for(int i=0;i<names.Length;i++) {
            old[i]=key.GetValue(names[i],null,RegistryValueOptions.DoNotExpandEnvironmentNames);
            if(old[i]!=null) kinds[i]=key.GetValueKind(names[i]);
        }
    }
    internal void Restore(RegistryKey key) {
        for(int i=0;i<names.Length;i++) {
            if(old[i]==null) key.DeleteValue(names[i],false);
            else key.SetValue(names[i],old[i],kinds[i]);
        }
    }
    static string Reference(string dll) {return "@"+dll+",-"+StringId;}
    internal static void Write(RegistryKey key,string dll,string fallback) {
        key.SetValue("",fallback,RegistryValueKind.String);
        key.SetValue("MenuTextPUI",Reference(dll),RegistryValueKind.String);
        key.SetValue("LocalizedString",Reference(dll),RegistryValueKind.String);
    }
    [DllImport("shlwapi.dll",CharSet=CharSet.Unicode,ExactSpelling=true)]
    static extern int SHLoadIndirectString(string source,StringBuilder output,uint count,IntPtr reserved);
    internal static string Display(RegistryKey key,string ownedDll,string fallback) {
        if(key==null) return fallback;
        string resource=key.GetValue("MenuTextPUI") as string;
        if(ownedDll!=null && String.Equals(resource,Reference(ownedDll),StringComparison.OrdinalIgnoreCase)) {
            var buf=new StringBuilder(300);
            if(SHLoadIndirectString(resource,buf,(uint)buf.Capacity,IntPtr.Zero)==0 && buf.Length>0)
                return buf.ToString();
        }
        // This is also the correct label for version 1, even on English Windows.
        string literal=key.GetValue("") as string;
        return String.IsNullOrEmpty(literal)?fallback:literal;
    }
}
