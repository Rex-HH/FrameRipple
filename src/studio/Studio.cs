using System;
using System.IO;
using System.Text.RegularExpressions;
using System.Collections.Generic;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Markup;
using System.Windows.Input;
using Microsoft.Win32;

partial class Studio {
    readonly Window window;
    readonly Canvas board;
    readonly Settings cfg;
    readonly List<Metric> catalog=Store.BuiltIn<List<Metric>>("metrics.json");
    readonly List<string> screens=new List<string>{""};
    readonly List<string> undo=new List<string>();
    readonly string[] palettes={"ocean","iris","ember","ice"};
    readonly string[] kinds={"number","line","bar"};
    bool game,updating;
    int selected;
    T Find<T>(string name) where T:FrameworkElement{return (T)window.FindName(name);}
    ComboBox Combo(string id){return Find<ComboBox>(id);}
    TextBox Box(string id){return Find<TextBox>(id);}
    Button Btn(string id){return Find<Button>(id);}
    CheckBox Flag(string id){return Find<CheckBox>(id);}
    void Status(string message,bool error=false){
        var text=Find<TextBlock>("Status");
        text.Foreground=Paint(error?"#AB3933":"#126A61");
        text.Text=message;
    }
    void Guard(Action action){try{action();}catch(Exception ex){Status(ex.Message,true);}}
    void Bind(string id,Action action){Btn(id).Click+=delegate{Guard(action);};}

    Studio(bool test){
        using(var input=Store.Resource("Studio.xaml"))window=(Window)XamlReader.Load(input);
        window.Title="微澜 0.4 · 布局与设置";
        board=Find<Canvas>("Board");
        window.MaxHeight=SystemParameters.WorkArea.Height;
        window.MaxWidth=SystemParameters.WorkArea.Width;
        cfg=Store.Default();
        Status("选择一张卡片开始编辑。保存后可关闭设置窗口。");
        if(!test && File.Exists(Store.Local)){
            try{cfg=Store.Load(Store.Local);}
            catch(Exception){
                try{cfg=Store.Load(Store.Local+".bak");Status("配置损坏，已读入上次备份。请确认后保存。",true);}
                catch(Exception){Status("配置不可用，已打开默认布局。请确认后保存。",true);}
            }
        }
        for(int i=0;i<Math.Min(256,Environment.ProcessorCount);i++)ThreadMetric(i);
        Combo("Palette").ItemsSource=new[]{"深海青","鸢尾紫","琥珀橙","冰川白"};
        Combo("Screen").Items.Add("窗口预览");
        foreach(var screen in System.Windows.Forms.Screen.AllScreens){
            var b=screen.Bounds;
            if(screen.Primary || b.Width*5!=b.Height*8)continue;
            screens.Add(screen.DeviceName);
            Combo("Screen").Items.Add("副屏 "+screen.DeviceName.Substring(4)+"  ·  "+b.Width+" × "+b.Height);
        }
        if(screens.Count==1)Combo("Screen").ToolTip="未检测到横向 16:10 扩展副屏。接好后重新打开设置。";
        Combo("Screen").SelectedIndex=Math.Max(0,screens.IndexOf(cfg.screen));
        if(!screens.Contains(cfg.screen))Status("未检测到已保存的副屏。保存时将改为窗口预览。",true);
        Box("Target").Text=cfg.target.ToString();
        Box("Hz").Text=cfg.hz.ToString();
        Flag("Archive").IsChecked=cfg.archive;
        Flag("Capture").IsChecked=cfg.capture;Flag("Display").IsChecked=cfg.display;
        Flag("Display").Click+=delegate{Draw();};
        Combo("Metric").SelectionChanged+=delegate{
            var m=Combo("Metric").SelectedItem as Metric;
            if(!updating && m!=null)Pick(m.key);
        };
        Combo("Kind").SelectionChanged+=delegate{
            int kind=Combo("Kind").SelectedIndex;
            if(updating || game || kind<0)return;
            Remember();Current.kind=kinds[kind];Draw();
        };
        Combo("Palette").SelectionChanged+=delegate{
            if(updating)return;
            Remember();cfg.theme.palette=palettes[Combo("Palette").SelectedIndex];Draw();
        };
        foreach(string id in new[]{"X","Y","W","H","Bg","Target","Hz"}){
            Box(id).LostKeyboardFocus+=delegate{Guard(CommitFields);};
            Box(id).KeyDown+=delegate(object sender,KeyEventArgs e){
                if(e.Key==Key.Enter){Guard(CommitFields);e.Handled=true;}
            };
        }
        Bind("Hardware",delegate{ShowPage(false);});
        Bind("Game",delegate{ShowPage(true);});
        Bind("Add",AddTile);
        Bind("Remove",delegate{Remember();cfg.theme.hardware.RemoveAt(selected);selected=Math.Max(0,selected-1);Sync();});
        Bind("Next",delegate{selected=(selected+1)%(game?4:cfg.theme.hardware.Count);Sync();});
        Bind("Back",Undo);
        Bind("Reports",delegate{
            var folder=Path.Combine(Path.GetDirectoryName(Store.Local),"Matches");
            Directory.CreateDirectory(folder);
            Process.Start(new ProcessStartInfo(folder){UseShellExecute=true});
        });
        Bind("Diagnostic",delegate{SetTheme(Store.BuiltIn<Theme>("diagnostic.json"));ShowPage(true);});
        Bind("Reset",delegate{SetTheme(Store.Default().theme);});
        Bind("Import",Import);Bind("Export",Export);Bind("Apply",Apply);
        ShowPage(false);
    }
    void ThreadMetric(int index){
        catalog.Add(new Metric{key="cpu.thread."+index,label="逻辑处理器 "+index,unit="%",limit=100,demo=63});
    }
    Metric Descriptor(string key){
        var item=catalog.Find(m=>m.key==key);
        // 跨机器导入可保留本机不存在的逻辑处理器，采集端按缺失值呈现。
        if(item==null && key.StartsWith("cpu.thread.")){
            ThreadMetric(int.Parse(key.Substring(11)));item=catalog[catalog.Count-1];
        }
        if(item==null)throw new InvalidDataException("未知指标");
        return item;
    }
    Tile Current{get{return cfg.theme.hardware[selected];}}
    void Remember(){
        undo.Add(Store.Encode(cfg.theme));
        if(undo.Count>50)undo.RemoveAt(0);
        Btn("Back").IsEnabled=true;
        Status("主题已修改，保存并应用后生效。");
    }
    void Undo(){
        if(undo.Count==0)return;
        cfg.theme=Store.Decode<Theme>(undo[undo.Count-1]);undo.RemoveAt(undo.Count-1);
        if(!game)selected=Math.Min(selected,cfg.theme.hardware.Count-1);
        Sync();Status("已撤销上一步主题修改。");
    }
    void SetTheme(Theme theme){Remember();cfg.theme=theme;selected=0;Sync();}
    void ShowPage(bool value){game=value;selected=0;Sync();}
    void Sync(){
        updating=true;
        try{
            var metric=Descriptor(game?cfg.theme.game[selected]:Current.key);
            Find<TextBlock>("Title").Text=(game?"游戏栏  /  ":"硬件卡片  /  ")+(selected+1).ToString("00");
            Find<Grid>("Geometry").Visibility=game?Visibility.Collapsed:Visibility.Visible;
            Combo("Metric").ItemsSource=catalog;
            Combo("Metric").SelectedItem=metric;
            if(!game){
                Combo("Kind").ItemsSource=metric.limit>0?new[]{"大号数值","趋势折线","数值与进度条"}:new[]{"大号数值","趋势折线"};
                Combo("Kind").SelectedIndex=Array.IndexOf(kinds,Current.kind);
                Fields(Current);
            }
            Btn("Back").IsEnabled=undo.Count>0;
            Btn("Remove").IsEnabled=cfg.theme.hardware.Count>1;
            Btn("Add").IsEnabled=cfg.theme.hardware.Count<24;
            Combo("Palette").SelectedIndex=Array.IndexOf(palettes,cfg.theme.palette);
            Box("Bg").Text=cfg.theme.background;
            foreach(var id in new[]{"Hardware","Game"}){
                bool active=game==(id=="Game");
                Btn(id).Background=Paint(active?"#193F49":"#FFFFFF");
                Btn(id).Foreground=Paint(active?"#FFFFFF":"#284754");
            }
            Find<TextBlock>("Hint").Text=game?"点击底部四张卡片更换指标，帧诊断区域固定。":"拖动卡片移动，拖右下角缩放。重叠时点「下一张」选取。";
        }finally{updating=false;}
        Draw();
    }
    void Pick(string key){
        Remember();
        if(game)cfg.theme.game[selected]=key;
        else{
            Current.key=key;
            if(Current.kind=="bar" && Descriptor(key).limit==0)Current.kind="number";
        }
        Sync();
    }
    void AddTile(){
        if(game || cfg.theme.hardware.Count>=24)return;
        Remember();selected=cfg.theme.hardware.Count;
        cfg.theme.hardware.Add(new Tile{key="ram.pressure",kind="bar",x=80+selected*24,y=160+selected*24,w=448,h=256});
        Sync();
    }
    void Fields(Tile t){
        Box("X").Text=t.x.ToString();Box("Y").Text=t.y.ToString();
        Box("W").Text=t.w.ToString();Box("H").Text=t.h.ToString();
    }
    int Number(string id,int min,int max){
        int n;
        if(!int.TryParse(Box(id).Text,out n) || n<min || n>max)
            throw new InvalidDataException(Box(id).Text+"   请填写 "+min+" 到 "+max+" 之间的整数");
        return n;
    }
    static int Clamp(int n,int min,int max){return Math.Max(min,Math.Min(max,n));}
    void ChangeRect(int x,int y,int w,int h){
        var t=Current;
        w=Clamp(w,320,1920);h=Clamp(h,180,1080);
        x=Clamp(x,0,1920-w);y=Clamp(y,120,1200-h);
        if(t.x!=x || t.y!=y || t.w!=w || t.h!=h){
            Remember();t.x=x;t.y=y;t.w=w;t.h=h;Draw();
        }
        Fields(t);
    }
    void CommitFields(){
        if(updating)return;
        var bg=Box("Bg").Text.Trim();
        if(bg!="" && !Regex.IsMatch(bg,"^#[0-9a-fA-F]{6}$"))throw new InvalidDataException("背景色请填 #RRGGBB，或留空跟随配色");
        if(bg!=cfg.theme.background){Remember();cfg.theme.background=bg;Draw();}
        if(!game)ChangeRect(Number("X",0,1920),Number("Y",120,1200),Number("W",320,1920),Number("H",180,1080));
        cfg.hz=Number("Hz",1,10);
        int target=Number("Target",1,1000);
        if(target!=cfg.target){cfg.target=target;Draw();}
    }
    void Import(){
        var dialog=new OpenFileDialog{Filter="微澜主题|*.json"};
        if(dialog.ShowDialog(window)==true)SetTheme(Store.Import(dialog.FileName));
    }
    void Export(){
        CommitFields();
        var dialog=new SaveFileDialog{Filter="微澜主题|*.json",FileName="微澜主题.json"};
        if(dialog.ShowDialog(window)!=true)return;
        if(string.Equals(dialog.FileName,Store.Local,StringComparison.OrdinalIgnoreCase))throw new IOException("请选择其他文件名");
        Store.Save(dialog.FileName,cfg,true);
        Status("主题已导出，未包含本机显示器和采集设置。");
    }
    [DllImport("user32.dll",CharSet=CharSet.Unicode)]static extern IntPtr FindWindow(string name,string title);
    [DllImport("user32.dll")]static extern bool PostMessage(IntPtr hwnd,int message,IntPtr w,IntPtr l);
    [DllImport("user32.dll")]static extern bool IsIconic(IntPtr hwnd);
    [DllImport("user32.dll")]static extern bool ShowWindow(IntPtr hwnd,int cmd);
    [DllImport("user32.dll")]static extern bool SetForegroundWindow(IntPtr hwnd);
    void Apply(){
        CommitFields();
        cfg.archive=Flag("Archive").IsChecked==true;
        cfg.capture=Flag("Capture").IsChecked==true;cfg.display=Flag("Display").IsChecked==true;
        cfg.screen=screens[Combo("Screen").SelectedIndex];
        Store.Save(Store.Local,cfg);
        var handle=FindWindow("FrameRippleMonitor4",null);
        if(handle==IntPtr.Zero)Process.Start(Store.Host);
        else if(!PostMessage(handle,0x8000+303,IntPtr.Zero,IntPtr.Zero)){
            Status("已保存，请重启监控窗口以应用设置。",true);return;
        }
        Status("已保存并通知监控窗口。现在可以关闭设置。");
    }
    [STAThread] static int Main(string[] args){
        bool test=args.Length==2 && args[0]=="--selftest";
        try{
            if(test)Directory.CreateDirectory(args[1]);
            if(!test){
                var open=FindWindow(null,"微澜 0.4 · 布局与设置");
                if(open!=IntPtr.Zero){
                    if(IsIconic(open))ShowWindow(open,9);
                    SetForegroundWindow(open);return 0;
                }
            }
            var app=new Application();
            var studio=new Studio(test);
            if(test){studio.Test(args[1]);return 0;}
            return app.Run(studio.window);
        }catch(Exception ex){
            if(test)File.WriteAllText(Path.Combine(args[1],"error.log"),ex.ToString());
            else MessageBox.Show(ex.Message,"微澜");
            return 1;
        }
    }
}
