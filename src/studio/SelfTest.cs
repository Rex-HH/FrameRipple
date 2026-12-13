using System;
using System.IO;
using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Controls;

partial class Studio {
    // 离屏运行完整预览与配置往返，不接触用户目录、不启动采集。
    static void Check(bool ok){if(!ok)throw new InvalidOperationException("设置自检未通过");}
    void Snapshot(string path){
        var root=(FrameworkElement)window.Content;
        root.Measure(new Size(1220,784));
        root.Arrange(new Rect(0,0,1220,784));
        root.UpdateLayout();
        var bitmap=new RenderTargetBitmap(1220,784,96,96,PixelFormats.Pbgra32);
        bitmap.Render(root);
        var png=new PngBitmapEncoder();
        png.Frames.Add(BitmapFrame.Create(bitmap));
        using(var stream=File.Create(path))png.Save(stream);
    }
    void Test(string dir){
        Snapshot(Path.Combine(dir,"hardware.png"));
        var before=Store.Encode(cfg.theme);
        AddTile();
        Check(cfg.theme.hardware.Count==10);
        ChangeRect(-16,1240,363,252);
        var t=cfg.theme.hardware[selected];
        Check(t.x==0 && t.y==948);
        Undo();Undo();
        Check(Store.Encode(cfg.theme)==before);
        ShowPage(true);
        Pick("ram.pressure");
        Check(cfg.theme.game[0]=="ram.pressure");
        Snapshot(Path.Combine(dir,"game.png"));
        var path=Path.Combine(dir,"settings.json");
        Check(!cfg.archive);cfg.archive=true;
        cfg.capture=false;
        Store.Save(path,cfg);
        cfg.theme.palette="iris";
        cfg.theme.background="#171330";
        Store.Save(path,cfg);
        Check(Store.Load(path).archive);
        Check(Store.Load(path).theme.background=="#171330");
        Check(Store.Load(path+".bak").theme.palette=="ocean");
        var theme=Path.Combine(dir,"export.json");
        Store.Save(theme,cfg,true);
        Check(Store.Import(theme).game[0]=="ram.pressure");
        Check(!Store.Read(theme).Contains("capture"));
        Btn("Diagnostic").RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
        Check(game && cfg.theme.game[2]=="ram.pressure");
        ShowPage(false);
        Snapshot(Path.Combine(dir,"diagnostic.png"));
        Store.Save(Path.Combine(dir,"diagnostic-settings.json"),cfg);
        cfg.theme.hardware[0].key="bad";
        bool invalid=false;
        try{Store.Save(path,cfg);}catch(InvalidDataException){invalid=true;}
        Check(invalid && Store.Load(path).theme.hardware[0].key=="gpu.busy");
    }
}
