using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Reflection;
using System.Xml;

sealed class AppText {
    static readonly Dictionary<string,AppText> all=ReadCatalog();
    readonly XmlElement text;
    internal readonly string Tag;
    internal readonly bool Rtl;
    AppText(XmlElement e) {
        text=e; Tag=e.GetAttribute("tag");
        Rtl=CultureInfo.GetCultureInfo(Tag).TextInfo.IsRightToLeft;
    }
    static Dictionary<string,AppText> ReadCatalog() {
        XmlDocument doc=new XmlDocument {XmlResolver=null};
        using(Stream s=Assembly.GetExecutingAssembly().GetManifestResourceStream("locales.xml")) doc.Load(s);
        var result=new Dictionary<string,AppText>(StringComparer.OrdinalIgnoreCase);
        foreach(XmlElement e in doc.SelectNodes("/locales/locale")) {
            var entry=new AppText(e);
            result.Add(entry.Tag,entry);
        }
        return result;
    }
    internal static AppText For(string tag) {
        string[] parts=(tag??"").Replace('_','-').Split('-');
        string primary=parts[0].ToLowerInvariant();
        if(primary=="zh") {
            // Script takes precedence over region (e.g. zh-Hans-HK). The
            // older CHS/CHT spellings also occur on the .NET Framework.
            foreach(string part in parts) {
                if(Eq(part,"Hant") || Eq(part,"CHT")) return all["zh-Hant"];
                if(Eq(part,"Hans") || Eq(part,"CHS")) return all["zh-Hans"];
            }
            foreach(string part in parts)
                if(Eq(part,"TW") || Eq(part,"HK") || Eq(part,"MO")) return all["zh-Hant"];
            return all["zh-Hans"];
        }
        AppText found;
        return all.TryGetValue(primary,out found)?found:all["en"];
    }
    static bool Eq(string a,string b) {return String.Equals(a,b,StringComparison.OrdinalIgnoreCase);}
    internal string this[string key] { get {return text[key].InnerText;} }
    internal string F(string key,string value) {return String.Format(CultureInfo.InvariantCulture,this[key],value);}
}
