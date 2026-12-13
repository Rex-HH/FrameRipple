using System;
using System.Collections.Generic;
using System.IO;
using System.Diagnostics;
using System.Reflection;
using System.Text;
using System.Web.Script.Serialization;

// 只读写数据字段。用户主题永远不交给 XAML 解析器。
public class Metric {
    public string key,label,unit;
    public int digits,limit;
    public double demo;
    public override string ToString(){return label+"   ·   "+unit;}
}
public class Tile {
    public string key,kind;
    public int x,y,w,h;
}
public class Theme {
    public int version;
    public string palette,background;
    public List<Tile> hardware;
    public string[] game;
}
public class Settings {
    public int version,target,hz;
    public bool capture,display,archive;
    public string screen;
    public Theme theme;
}

static class Store {
    static readonly JavaScriptSerializer json=new JavaScriptSerializer{MaxJsonLength=65536,RecursionLimit=12};
    static readonly Encoding utf8=new UTF8Encoding(false,true);
    public static readonly string Host=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"FrameRipple.exe");
    public static readonly string Local=Path.Combine(Environment.GetFolderPath(
        Environment.SpecialFolder.LocalApplicationData),"FrameRipple","settings.json");
    public static Stream Resource(string id){return Assembly.GetExecutingAssembly().GetManifestResourceStream(id);}
    public static T BuiltIn<T>(string id){
        using(var reader=new StreamReader(Resource(id),utf8))return Decode<T>(reader.ReadToEnd());
    }
    public static Settings Default(){
        return new Settings{version=1,target=144,hz=4,capture=true,display=true,
            screen="",theme=BuiltIn<Theme>("studio.json")};
    }
    public static string Encode(object value){return json.Serialize(value);}
    public static T Decode<T>(string s){return json.Deserialize<T>(s);}
    public static string Read(string path){
        if(new FileInfo(path).Length>65536)throw new InvalidDataException("文件超过 64 KiB");
        return File.ReadAllText(path,utf8);
    }
    // 以原生端为校验依据，避免两个程序在画布边界或指标白名单上各自解释。
    static void Validate(string path){
        var start=new ProcessStartInfo(Host,"check-settings \""+path+"\""){
            UseShellExecute=false,CreateNoWindow=true,RedirectStandardError=true,StandardErrorEncoding=utf8};
        using(var process=Process.Start(start)){
            if(!process.WaitForExit(5000)){process.Kill();throw new TimeoutException("校验超时");}
            if(process.ExitCode!=0)throw new InvalidDataException(process.StandardError.ReadToEnd().Trim());
        }
    }
    public static Settings Load(string path){
        Validate(path);
        return Decode<Settings>(Read(path));
    }
    public static Theme Import(string path){
        var raw=Read(path);
        string file=Path.GetTempFileName();
        try{
            File.WriteAllText(file,"{\"version\":1,\"target\":144,\"hz\":4,\"screen\":\"\",\"capture\":false,\"display\":true,\"theme\":"+raw+"}",utf8);
            Validate(file);
            return Decode<Theme>(raw);
        }finally{File.Delete(file);}
    }
    // 同目录原子替换。校验或写入失败时保留上一版。
    public static void Save(string path,Settings s,bool themeOnly=false){
        Directory.CreateDirectory(Path.GetDirectoryName(path));
        var temp=path+"."+Guid.NewGuid().ToString("N")+".tmp";
        try{
            File.WriteAllText(temp,Encode(s),utf8);
            Validate(temp);
            if(themeOnly)File.WriteAllText(temp,Encode(s.theme),utf8);
            if(File.Exists(path))File.Replace(temp,path,themeOnly?null:path+".bak");
            else File.Move(temp,path);
        }finally{if(File.Exists(temp))File.Delete(temp);}
    }
}
