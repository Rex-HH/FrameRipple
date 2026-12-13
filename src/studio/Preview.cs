using System;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Input;
using System.Windows.Shapes;

partial class Studio {
    Brush ink,muted,accent,surface,grid;
    static Brush Paint(string hex){
        var brush=new SolidColorBrush((Color)ColorConverter.ConvertFromString(hex));
        brush.Freeze();return brush;
    }
    static void Put(Canvas area,UIElement item,double x,double y){
        Canvas.SetLeft(item,x);Canvas.SetTop(item,y);area.Children.Add(item);
    }
    static Canvas PanelAt(Canvas area,double x,double y,double w,double h,Brush fill){
        var item=new Canvas{Width=w,Height=h,Background=fill,ClipToBounds=true};
        Put(area,item,x,y);return item;
    }
    static void Label(Canvas area,string value,double x,double y,double size,Brush color,bool bold=false){
        Put(area,new TextBlock{Text=value,FontSize=size,Foreground=color,
            FontWeight=bold?FontWeights.SemiBold:FontWeights.Normal},x,y);
    }
    void Graph(Canvas area,int w,int h,int pad,int top,bool frames){
        int bottom=h-pad,span=w-2*pad;
        for(int i=0;i<3;i++)PanelAt(area,pad,top+i*(bottom-top)/2,span,3,grid);
        var line=new Polyline{Stroke=accent,StrokeThickness=6,StrokeLineJoin=PenLineJoin.Round};
        for(int i=0;i<60;i++){
            double v=frames ? .21+.05*Math.Sin(i*4.6):.61+.14*Math.Sin(i*.27)+.08*Math.Cos(i*.82)+.04*Math.Sin(i*5.1);
            if(frames && i==42)v=.98;
            line.Points.Add(new Point(pad+i*span/59,bottom-(bottom-top)*v));
        }
        Put(area,line,0,0);
    }
    void Draw(){
        var theme=cfg.theme;
        string colors=theme.palette=="ice"?"#E5EEEF #FAFDFE #142D37 #48616C #007665 #CCDDDF":
            theme.palette=="iris"?"#110F20 #201D34 #F3F1FF #BFBAD9 #BDA3FF #37334B":
            theme.palette=="ember"?"#181514 #292422 #FFF7EC #D4C2B5 #FFB875 #473B33":
            "#08141B #10232C #F2F8FA #ACC4CE #60E3CE #29434E";
        var p=colors.Split(' ');
        surface=Paint(p[1]);ink=Paint(p[2]);muted=Paint(p[3]);accent=Paint(p[4]);grid=Paint(p[5]);
        board.Children.Clear();
        board.Background=Paint(string.IsNullOrEmpty(theme.background)?p[0]:theme.background);
        for(int i=0;i<5;i++){
            int h=22+(2-Math.Abs(i-2))*17;
            PanelAt(board,50+15*i,68-h/2,8,h,accent);
        }
        Label(board,"微澜",146,32,44,ink,true);Label(board,"FRAME RIPPLE",270,44,32,muted,true);
        Label(board,game?"三角洲行动":"实时硬件",1620,36,38,accent,true);
        if(game){
            var fps=PanelAt(board,48,128,574,474,surface);
            Label(fps,Flag("Display").IsChecked==true?"显示帧率":"提交帧率",46,40,45,muted);
            Label(fps,"141",46,100,184,accent,true);Label(fps,"FPS",420,232,49,muted);
            Label(fps,"目标 "+cfg.target+"   /   "+(1000.0/cfg.target).ToString("F2")+" ms",46,364,36,muted);
            var curve=PanelAt(board,646,128,1226,474,surface);
            Label(curve,"帧间隔   /   ms",50,40,42,ink,true);
            Graph(curve,1226,430,50,144,true);
            Label(curve,"−30 s",50,395,30,muted);Label(curve,"最新",1090,395,30,muted);
            for(int i=0;i<3;i++){
                var card=PanelAt(board,new[]{48,646,1271}[i],626,i==0?574:601,251,surface);
                Label(card,new[]{"1% Low","最长帧","长帧事件"}[i],34,26,39,muted);
                Label(card,new[]{"106.3","32.4","1"}[i],32,75,82,ink,true);
                Label(card,new[]{"FPS","ms","次"}[i],38,188,31,muted);
            }
            for(int i=0;i<4;i++)DrawTile(new Tile{x=48+462*i,y=901,w=438,h=251,key=theme.game[i],kind="number"},i);
        }else for(int i=0;i<theme.hardware.Count;i++)DrawTile(theme.hardware[i],i);
    }
    void DrawTile(Tile t,int index){
        var m=Descriptor(t.key);
        int w=t.w,h=t.h,pad=Math.Min(36,Math.Min(w/12,h/8)),width=w-2*pad;
        int label=Math.Min(42,Math.Min(h/6,width/(m.label.Length+1)));
        var area=PanelAt(board,t.x,t.y,w,h,surface);
        var value=m.demo.ToString("F"+m.digits);
        Label(area,m.label,pad,pad*2/3,label,muted);
        if(t.kind=="line"){
            var legend=value+" "+m.unit;
            if(width>=m.label.Length*label+legend.Length*24+24)Label(area,legend,w-pad-legend.Length*24,pad*2/3,34,accent,true);
            Graph(area,w,h,pad,pad+label*3/2,false);
        }else{
            int unit=Clamp(h/8,24,38);
            Label(area,value,pad,h*.265,Math.Min(186,Math.Min(h*.395,width*1.43/value.Length)),h>350?accent:ink,true);
            Label(area,m.unit,pad,h-pad/2-unit*1.5,unit,muted);
            if(t.kind=="bar"){
                var bar=PanelAt(area,pad+unit*2,h-pad-unit/2,width-unit*2,10,grid);
                PanelAt(bar,0,0,bar.Width*m.demo/100,10,accent);
            }
        }
        if(index==selected){
            Put(area,new Rectangle{Width=w,Height=h,Stroke=accent,StrokeThickness=7},0,0);
            if(!game)PanelAt(area,w-30,h-30,30,30,accent);
        }
        area.Cursor=game?Cursors.Hand:Cursors.SizeAll;
        area.MouseMove+=delegate(object sender,MouseEventArgs e){
            if(game)return;
            var pt=e.GetPosition(area);
            area.Cursor=pt.X>=w-36 && pt.Y>=h-36?Cursors.SizeNWSE:Cursors.SizeAll;
        };
        area.MouseLeftButtonDown+=delegate(object sender,MouseButtonEventArgs e){
            var p=e.GetPosition(area);
            var origin=e.GetPosition(board);
            selected=index;Sync();
            if(!game)BeginDrag(t,origin,p.X>=w-36 && p.Y>=h-36);
            e.Handled=true;
        };
    }
    // 拖动只绘制轮廓，松开时一次提交到撤销栈。丢失鼠标捕获则放弃。
    void BeginDrag(Tile t,Point start,bool resize){
        var outline=new Rectangle{Width=t.w,Height=t.h,Stroke=accent,StrokeThickness=6,
            Fill=accent,Opacity=.48,IsHitTestVisible=false};
        Put(board,outline,t.x,t.y);
        int x=t.x,y=t.y,w=t.w,h=t.h;
        MouseEventHandler move=null,abort=null;
        MouseButtonEventHandler end=null;
        move=delegate(object sender,MouseEventArgs e){
            var delta=e.GetPosition(board)-start;
            int dx=8*(int)Math.Round(delta.X/8),dy=8*(int)Math.Round(delta.Y/8);
            if(resize){
                w=Clamp(t.w+dx,320,1920-x);h=Clamp(t.h+dy,180,1200-y);
                outline.Width=w;outline.Height=h;
            }else{
                x=Clamp(t.x+dx,0,1920-w);y=Clamp(t.y+dy,120,1200-h);
                Canvas.SetLeft(outline,x);Canvas.SetTop(outline,y);
            }
        };
        abort=delegate{
            board.MouseMove-=move;board.MouseLeftButtonUp-=end;board.LostMouseCapture-=abort;
            board.Children.Remove(outline);
        };
        end=delegate{board.ReleaseMouseCapture();ChangeRect(x,y,w,h);};
        board.MouseMove+=move;board.MouseLeftButtonUp+=end;board.LostMouseCapture+=abort;
        if(!board.CaptureMouse())abort(null,null);
    }
}
