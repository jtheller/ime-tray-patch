using System;
using System.Diagnostics;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Windows.Forms;
using System.Xml;
using Microsoft.Win32;

static class LocaleTests {
    [DllImport("user32.dll")] static extern IntPtr GetThreadDesktop(uint id);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern bool GetUserObjectInformation(IntPtr h,int index,StringBuilder buffer,uint length,out uint needed);
    [DllImport("kernel32.dll")] static extern uint GetCurrentThreadId();
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode,ExactSpelling=true)]
    static extern bool SetThreadPreferredUILanguages(uint flags,string names,out uint count);
    static void Check(bool ok,string why) {if(!ok) throw new Exception(why);}
    static void Preferred(string tag) {
        uint count;Check(SetThreadPreferredUILanguages(8,tag+"\0\0",out count) && count>0,"thread UI language "+tag);
    }
    static void Cli(string exe,string tag,AppText wanted) {
        var start=new ProcessStartInfo(exe,(tag==null?"":"--lang "+tag+" ")+"--status") {
            UseShellExecute=false,CreateNoWindow=true,RedirectStandardOutput=true,RedirectStandardError=true,
            StandardOutputEncoding=Encoding.UTF8,StandardErrorEncoding=Encoding.UTF8};
        using(Process p=Process.Start(start)) {
            Check(p.WaitForExit(8000),"CLI timed out");
            string s=p.StandardOutput.ReadToEnd().TrimEnd('\r','\n');
            Check(p.ExitCode==0,"CLI failed: "+p.StandardError.ReadToEnd());
            string[] upgrade=wanted["upgrade"].Split(new[]{"{0}"},StringSplitOptions.None);
            Check(s==wanted["enabled"] || s==wanted["registered"] || s==wanted["absent"] ||
                (s.StartsWith(upgrade[0],StringComparison.Ordinal) && s.EndsWith(upgrade[1],StringComparison.Ordinal)),
                "wrong packaged CLI language "+tag+": "+s);
        }
    }
    static void Panel(AppText text,bool enlarge) {
        using(Form f=SetupPanel.Create(text,text["name"],delegate{return text.F("upgrade","IME 单格状态");},delegate{return "";}))
        using(Font large=new Font(f.Font.FontFamily,f.Font.Size*1.5f)) {
            if(enlarge) f.Font=large;
            f.ShowInTaskbar=false;f.Show();Application.DoEvents();
            Rectangle client=f.RectangleToScreen(f.ClientRectangle);
            foreach(string name in new[]{"Purpose","Guide","Status","Install","Uninstall","Close"}) {
                Control c=f.Controls.Find(name,true)[0];
                Rectangle b=c.RectangleToScreen(c.ClientRectangle);
                Check(b.Width>0 && b.Height>0 && client.Contains(b),text.Tag+" clipped/outside form: "+name);
                Size needed=c.GetPreferredSize(c is Label ? new Size(c.Width,0):Size.Empty);
                Check(c.Height>=needed.Height && (c is Label || c.Width>=needed.Width),text.Tag+" text clipped: "+name);
            }
            Rectangle first=f.Controls.Find("Install",true)[0].RectangleToScreen(f.Controls.Find("Install",true)[0].ClientRectangle);
            Rectangle last=f.Controls.Find("Close",true)[0].RectangleToScreen(f.Controls.Find("Close",true)[0].ClientRectangle);
            Check(!first.IntersectsWith(last),text.Tag+" overlapping buttons");
            Check(f.RightToLeftLayout==text.Rtl && (first.Y!=last.Y || (text.Rtl ? first.X>last.X : first.X<last.X)),
                  text.Tag+" incorrect reading order");
            ((Button)f.Controls.Find("Close",true)[0]).PerformClick();
            Check(!f.Visible,text.Tag+" Close button");
        }
    }
    [STAThread] static int Main(string[] args) {
        string exe=Path.GetFullPath(args[0]), dll=Path.GetFullPath(args[1]);
        string userLocale=CultureInfo.CurrentUICulture.Name;
        var app=Assembly.Load(File.ReadAllBytes(exe));
        var doc=new XmlDocument {XmlResolver=null};
        using(Stream s=app.GetManifestResourceStream("locales.xml")) doc.Load(s);
        using(Stream s=app.GetManifestResourceStream("ImeTrayBand.dll"))
        using(var sha=System.Security.Cryptography.SHA256.Create())
        using(var file=File.OpenRead(dll))
            Check(Convert.ToBase64String(sha.ComputeHash(s))==Convert.ToBase64String(sha.ComputeHash(file)),"wrong native payload");

        // No active toolbars, Windows display preferences or real CLSID registrations are changed.
        string testKey=@"Software\JTWorks\ImeLocaleTest-"+Guid.NewGuid().ToString("N");
        var desk=new StringBuilder(128);uint needed;
        Check(GetUserObjectInformation(GetThreadDesktop(GetCurrentThreadId()),2,desk,(uint)desk.Capacity*2,out needed) &&
              desk.ToString().StartsWith("JTWorks-IME-Test-",StringComparison.Ordinal),"use the private desktop launcher for WinForms checks");
        try {
            Application.EnableVisualStyles();
            Cli(exe,null,AppText.For(userLocale));
            using(RegistryKey key=Registry.CurrentUser.CreateSubKey(testKey)) {
                key.SetValue("","IME 单格状态");
                var legacy=new BandNames(key);
                Check(BandNames.Display(key,dll,"unrelated")=="IME 单格状态","legacy registration name");
                BandNames.Write(key,dll,"literal fallback (not a translation)");
                Check((string)key.GetValue("MenuTextPUI")==("@"+dll+",-101") &&
                      (string)key.GetValue("LocalizedString")==(string)key.GetValue("MenuTextPUI"),"shell menu registration");
                foreach(XmlElement e in doc.SelectNodes("/locales/locale")) {
                    string tag=e.GetAttribute("tag"), expected=e["name"].InnerText;
                    var t=AppText.For(tag);
                    Check(t.Tag==tag && t["name"]==expected,"catalog mismatch: "+tag);
                    Cli(exe,tag,t); Panel(t,false);
                    Preferred(CultureInfo.GetCultureInfo(Convert.ToInt32(e.GetAttribute("langids").Split(' ')[0],16)).Name);
                    Check(BandNames.Display(key,dll,"unrelated")==expected,"native shell string: "+tag);
                }
                string[,] variants={{"zh-HK","zh-Hant"},{"zh-MO","zh-Hant"},{"zh-TW","zh-Hant"},
                    {"zh-SG","zh-Hans"},{"en-GB","en"},{"de-AT","de"},{"fr-CA","fr"},{"pt-BR","pt"},
                    {"es-MX","es"},{"ko-KR","ko"},{"ja-JP","ja"},{"ar-EG","ar"},{"pl-PL","en"}};
                for(int i=0;i<variants.GetLength(0);i++) {
                    string tag=variants[i,0], want=variants[i,1];
                    var t=AppText.For(tag);Check(t.Tag==want,"region fallback: "+tag);Cli(exe,tag,t);
                    // Set an explicit ultimate fallback so this test is independent of the account's other UI languages.
                    Preferred(tag+"\0en-US");
                    Check(BandNames.Display(key,dll,"unrelated")==t["name"],"shell region fallback: "+tag);
                }
                Check(AppText.For("zh-Hans-HK").Tag=="zh-Hans" && AppText.For("zh-Hant-CN").Tag=="zh-Hant" &&
                      AppText.For("zh-CHT").Tag=="zh-Hant" && AppText.For("").Tag=="en","script priority/legacy aliases");
                Panel(AppText.For("de"),true);Panel(AppText.For("ar"),true);
                legacy.Restore(key);
                Check((string)key.GetValue("")=="IME 单格状态" && key.GetValue("MenuTextPUI")==null &&
                      key.GetValue("LocalizedString")==null,"upgrade rollback must restore legacy values");
            }
            Console.WriteLine("PASS: 12 packaged UIs, regional/script fallbacks, Win32 indirect menu strings, LTR/RTL forms, large text and legacy registration rollback.");
            return 0;
        } catch(Exception e) {Console.Error.WriteLine(e);return 1;}
        finally {
            Registry.CurrentUser.DeleteSubKeyTree(testKey,false);
        }
    }
}
