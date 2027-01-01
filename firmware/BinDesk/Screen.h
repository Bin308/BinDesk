#pragma once
#include "Version.h"
#include "Canvas.h"
#include "Geometry.h"
#include "Face.h"
#include <stdio.h>
#include <string.h>
namespace Bin {
enum class Page { Boot,Home,Face,Network,Manage,Test,Calibrate,Progress,Confirm,Notice,Install,Menu,Wash };
// Swipe carousel: Face <- Home -> Menu. Columns that change when only the face moves.
struct Span { int left,right; };
inline Span faceColumns(Page p){return p==Page::Face?Span{72,439}:p==Page::Home?Span{0,235}:Span{0,479};}
// Minute-by-minute pixel shift to prevent IPS image retention on static clock/UI elements.
inline Point shiftOffset(int s){
  constexpr int dx[5]={0,2,-2,4,-4}, dy[3]={0,3,-3};
  if(s<0)s=0;
  return {dx[s%5],dy[(s/5)%3]};
}
constexpr Color night=hex(0x0c1025), lavender=hex(0xcecff8), ice=hex(0x82f5d8), pink=hex(0xfc99b7),
                panel=hex(0x292d4f), lightPanel=hex(0x3c4066),muted=hex(0xa1acd9),deep=hex(0x0f2531),
                mouthDark=hex(0x1a1e38),glint=hex(0xdffff4),softWhite=hex(0xdde6ff);
// Menu tiles: 3 x 2, 144 x 88, columns every 152 px from x=16, rows every 100 px.
constexpr int menuTop=70;
inline int menuTile(int x,int y){
  int c=(x-16)/152,r=(y-menuTop)/100;
  if(x<16||y<menuTop||c>2||r>1||(x-16)%152>=144||(y-menuTop)%100>=88)return -1;
  return r*3+c;
}
struct Ui {
  Canvas g;
  Page page=Page::Boot;
  char ip[24]="", ap[22]="",password[18]="",pin[12]="",clock[8]="--:--",date[40]="Chưa đặt giờ",
       status[72]="Chưa kết nối",notice[112]="",details[100]="",digest[24]="",version[24]="",latest[20]="";
  bool online=false,apOpen=false,web=false,touchOk=false,nvs=false,codec=false,flipped=false,paired=false;
  int brightness=65, step=0,volume=0,flash=16,mem=0,progress=0,remain=0,qrSize=0,shift=0;
  Pose pose;
  Expr noticeFace=Expr::Neutral;
  Color *cache=nullptr;  // optional second frame buffer holding the last background
  int cached=-1;
  bool qr[49*49]={};
  void txt(int x,int y,const char *s,const Typeface &f=font18,Color col=white,int align=0){
    g.label(x,y,s,f,col,align);
  }
  void button(int x,int y,int w,const char *s,bool primary=false,int h=52){
    g.key(x,y,w,h,s,primary?ice:panel,primary?deep:white,font18);
  }
  void background(bool landscape=false){
    if(cache&&cached==int(landscape)){memcpy(g.buf,cache,480*320*sizeof(Color));return;}
    paintBackground(landscape);
    if(cache){memcpy(cache,g.buf,480*320*sizeof(Color));cached=landscape;}
  }
  void paintBackground(bool landscape){
    for(int y=0;y<320;y++)g.span(0,y,480,mix(night,hex(0x28264a),y,320));
    if(!landscape)return;
    for(int n=0;n<29;n++){
      int x=(n*137+13)%480,y=(n*43+11)%195;
      g.dot(x,y,n%3?0:1,n%4?lightPanel:muted);
    }
    const int ridges[3][13]={{206,198,205,218,202,190,209,217,205,197,211,203,182},
      {216,207,222,215,226,235,219,209,216,225,233,212,199},
      {232,244,234,225,231,243,228,234,245,240,222,231,225}};
    Color colors[]={hex(0x49457a),hex(0x34335e),hex(0x191c39)};
    for(int i=0;i<3;i++)for(int x=0;x<480;x++){
      int k=x/40,y=(ridges[i][k]*(40-x%40)+ridges[i][k+1]*(x%40))/40;
      for(int z=y;z<320;z++)g.buf[z*480+x]=colors[i];
    }
  }
  // Lower half of a disc, flat edge on top.
  void bowl(int x,int y,int r,Color c){
    for(int j=0;j<=r;j++){int n=int(sqrtf(float(r*r-j*j))+0.35f);g.span(x-n,y+j,2*n+1,c);}
  }
  void heart(int x,int y,int r,Color c){
    g.dot(x-r,y,r,c);g.dot(x+r,y,r,c);
    int h=r*22/10;
    for(int j=0;j<=h;j++){int n=2*r*(h-j)/h;g.span(x-n,y+j,2*n+1,c);}
    g.dot(x-r,y-r/3,larger(1,r/4),hex(0xffd0df));
  }
  void arc(int cx,int cy,int s,int dir,Color c){
    for(int i=-13;i<=13;i++)g.dot(cx+i*s,cy+dir*(i*i/19-3)*s,3*s,c);
  }
  void eye(int cx,int cy,int s,int sign,const Pose &p){
    Expr e=p.expr;
    switch(e){
      case Expr::Happy: arc(cx,cy,s,1,ice);return;
      case Expr::Sleep: arc(cx,cy+6*s,s,-1,ice);return;
      case Expr::Yawn:  // squeezed > <
        g.line(cx+sign*10*s,cy-9*s,cx-sign*8*s,cy,ice,2*s);g.line(cx-sign*8*s,cy,cx+sign*10*s,cy+9*s,ice,2*s);return;
      case Expr::Love: heart(cx,cy-4*s,9*s,pink);return;
      default: break;
    }
    bool wide=e==Expr::Surprised;
    int w=(wide?30:26)*s,full=(wide?58:52)*s,open=e==Expr::Sad?p.open*82/100:p.open;
    int h=full*open/100,bottom=cy+full/2;
    if(h<9*s){g.line(cx-12*s,bottom-4*s,cx+12*s,bottom-4*s,ice,2*s);}
    else{
      int top=bottom-h;
      for(int i=5;i>0;i--)g.box(cx-w/2-i*s,top-i*s,w+2*i*s,h+2*i*s,w/2+i*s,mix(mouthDark,hex(0x226564),6-i,6));
      g.box(cx-w/2,top,w,h,w/2,ice);
      if(h>=28*s)g.box(cx-7*s+p.gx*s/5,top+6*s+p.gy*s/4,9*s,14*s,4*s,glint);
    }
    if(e==Expr::Sad){
      int ey=cy-full/2;
      g.line(cx+sign*15*s,ey-5*s,cx-sign*12*s,ey-14*s,lavender,2*s);
    }
  }
  void mouth(int x,int y,int s,Expr e){
    switch(e){
      case Expr::Happy:
        bowl(x,y+13*s,15*s,ice);bowl(x,y+15*s,12*s,mouthDark);g.dot(x,y+23*s,4*s,pink);break;
      case Expr::Sad:
        for(int i=-11;i<=11;i++)g.dot(x+i*s,y+(16+i*i/18)*s,2*s+1,ice);break;
      case Expr::Surprised:
        g.dot(x,y+22*s,9*s,ice);g.dot(x,y+22*s,6*s,mouthDark);break;
      case Expr::Yawn:
        g.box(x-13*s,y+6*s,26*s,34*s,13*s,ice);g.box(x-10*s,y+9*s,20*s,28*s,10*s,mouthDark);break;
      case Expr::Sleep:
        g.line(x-6*s,y+21*s,x+6*s,y+21*s,ice,s+1);break;
      case Expr::Sleepy:
        for(int i=-8;i<=8;i++)g.dot(x+i*s,y+(22-i*i/15)*s,2*s+1,ice);break;
      default:
        for(int i=-13;i<=13;i++)g.dot(x+i*s,y+(25-i*i/15)*s,2*s+1,ice);
    }
  }
  void face(int x,int y,int s,const Pose &p){
    Expr e=p.expr;
    y+=p.bob*s;
    bool warm=e==Expr::Happy||e==Expr::Love;
    for(int sign:{-1,1}){
      int cx=x+sign*36*s+p.gx*s*8/10, cy=y-11*s+p.gy*s*6/10;
      eye(cx,cy,s,sign,p);
      if(e==Expr::Sad)continue;
      int bw=(warm?26:20)*s,bh=(warm?9:7)*s;
      g.box(x+sign*62*s-bw/2,y+15*s,bw,bh,4*s,e==Expr::Sleep?mix(pink,night,6,10):pink);
    }
    mouth(x+p.gx*s/4,y,s,e);
    if(p.zz>=0)for(int k=0;k<3;k++){
      int q=(p.zz+k*10)%30;
      const Typeface &f=q<10?font15:q<20?font18:font22;
      txt(x+56*s+q,y-34*s-2*q,"z",f,q>24?muted:lavender,-1);
    }
  }
  void face(int x,int y,int s,Expr e){Pose p;p.expr=e;face(x,y,s,p);}
  void dots(int active){
    for(int i=0;i<3;i++)g.dot(222+18*i,303,i==active?5:4,i==active?ice:lightPanel);
  }
  void title(const char *text){
    txt(20,29,text,font22,white,-1);button(365,8,98,"Về",false,42);
  }
  void brand(Point off={0,0}){
    int ox=off.x/2,oy=off.y/2;
    g.dot(23+ox,28+oy,5,ice);txt(36+ox,28+oy,"Bin",font22,softWhite,-1);g.rect(79+ox,19+oy,1,18,lightPanel);
    txt(94+ox,29+oy,online?"Đã kết nối":"Ngoại tuyến",font15,online?ice:lavender,-1);
    char b[32];snprintf(b,sizeof b,"Sáng %d%%",brightness);
    g.box(353+ox,9+oy,111,39,15,panel);txt(408+ox,29+oy,b,font15,softWhite);
  }
  void draw(){
    background(page==Page::Home||page==Page::Face||page==Page::Boot||page==Page::Menu);
    char b[92];
    switch(page){
      case Page::Boot:
        face(240,115,1,pose);txt(240,195,"Bin Desk",font22);txt(240,224,"v" BIN_VERSION,font15,ice);break;
      case Page::Home: {
        Point off=shiftOffset(shift);
        brand(off);face(112+off.x,158+off.y,1,pose);
        txt(338+off.x,112+off.y,clock,font56,softWhite);txt(338+off.x,160+off.y,date,font18,lavender);
        txt(338+off.x,189+off.y,touchOk?status:"Lỗi cảm ứng",font15,touchOk?ice:pink);
        txt(240+off.x,274+off.y,"Vuốt ngang để xem khuôn mặt và cài đặt",font15,muted);dots(1);
        break;
      }
      case Page::Face: {
        Point off=shiftOffset(shift);
        face(240+off.x,138+off.y,2,pose);txt(240+off.x,262+off.y,clock,font36,softWhite);dots(0);
        break;
      }
      case Page::Menu: {
        title("Cài đặt");
        const char *names[]={"Wi-Fi","Cập nhật","Kiểm tra","Độ sáng","Xoay 180","Cảm ứng"};
        char light[16],updSub[28];snprintf(light,sizeof light,"%d%%",brightness);
        if(latest[0])snprintf(updSub,sizeof updSub,"Có %s",latest);
        else snprintf(updSub,sizeof updSub,"%s",online?"Từ GitHub":"Cần Wi-Fi");
        const char *subs[]={online?"Đã kết nối":"Chưa kết nối",updSub,"Loa và micro",light,
                            flipped?"Đã xoay":"Mặc định","Căn 4 góc"};
        for(int i=0;i<6;i++){
          int x=16+(i%3)*152,y=menuTop+(i/3)*100;
          g.box(x,y,144,88,16,panel);g.dot(x+22,y+27,5,(i==0&&!online)||(i==1&&latest[0])?pink:ice);
          txt(x+36,y+27,names[i],font18,white,-1);txt(x+16,y+62,subs[i],font15,lavender,-1);
        }
        dots(2);break;
      }
      case Page::Network: case Page::Manage: {
        title(apOpen?"Kết nối với Bin":"Quản lý Bin");
        if(!web){
          txt(240,130,"Chưa mở được trang quản lý",font22,pink);
          txt(240,170,"Kiểm tra Wi-Fi và thử lại.",font18,lavender);
          button(16,249,448,"Mở Wi-Fi của Bin",true);break;
        }
        if(qrSize){
          int scale=174/(qrSize+8),s=(qrSize+8)*scale,x0=106-s/2,y0=148-s/2;
          g.box(x0-3,y0-3,s+6,s+6,7,white);
          for(int y=0;y<qrSize;y++)for(int x=0;x<qrSize;x++)if(qr[y*qrSize+x])
            g.rect(x0+(x+4)*scale,y0+(y+4)*scale,scale,scale,night);
        }
        int x=206;
        if(apOpen){
          txt(x,74,ap,font22,ice,-1);
          snprintf(b,sizeof b,"Mật khẩu   %s",password);txt(x,106,b,font18,white,-1);
          txt(x,136,"Mở trình duyệt tới",font15,lavender,-1);
        }else{
          txt(x,78,"Quét mã để mở",font18,ice,-1);
          txt(x,106,"trên cùng mạng Wi-Fi",font18,lavender,-1);
          txt(x,136,"bin.local hoặc",font15,lavender,-1);
        }
        snprintf(b,sizeof b,"http://%s",ip);txt(x,161,b,font18,white,-1);
        snprintf(b,sizeof b,"PIN   %s",pin);txt(x,195,b,font22,ice,-1);
        snprintf(b,sizeof b,"Còn %d:%02d",remain/60,remain%60);txt(x,222,b,font15,lavender,-1);
        if(apOpen)button(16,249,448,"Để sau");
        else {button(16,249,216,"Đổi Wi-Fi");button(244,249,220,"Đóng",true);}
        break;
      }
      case Page::Test:
        title("Kiểm tra phần cứng");
        for(int i=0;i<5;i++){
          Color c[]={0xf800,0x07e0,0x001f,0xffff,0};
          g.box(18+90*i,68,84,21,6,c[i]);
        }
        snprintf(b,sizeof b,"Flash %d MB    ·    PSRAM %d MB",flash,mem);txt(20,112,b,font18,lavender,-1);
        txt(20,144,touchOk?"Cảm ứng   OK":"Cảm ứng   Lỗi",font18,touchOk?ice:pink,-1);
        txt(240,144,nvs?"Lưu trữ   OK":"Lưu trữ   Lỗi",font18,nvs?ice:pink,-1);
        txt(20,178,codec?"Micro":"ES8311 chưa sẵn sàng",font18,codec?white:pink,-1);
        if(codec){
          g.box(96,171,360,15,7,lightPanel);
          if(volume>0)g.box(96,171,volume*360/100,15,7,ice);
        }
        txt(240,217,"Bin Desk  v" BIN_VERSION "   ·   ES3C40P",font15,muted);
        button(16,249,142,"Thử loa",true);button(168,249,144,"Cảm ứng");button(322,249,142,"Xả ảnh");
        break;
      case Page::Wash:
        txt(240,150,"Đang xả lưu ảnh",font22);txt(240,185,"Chạm màn hình để dừng",font15,lavender);
        break;
      case Page::Calibrate: {
        txt(240,123,"Chạm lần lượt vào dấu tròn",font22);
        snprintf(b,sizeof b,"%d / 4",step+1);txt(240,160,b,font22,ice);
        txt(240,195,"Tự thoát sau 30 giây",font15,lavender);
        for(int i=0;i<4;i++){
          auto t=targets[i];g.dot(t.x,t.y,22,i==step?ice:panel);
          g.dot(t.x,t.y,14,night);g.dot(t.x,t.y,6,i==step?white:lightPanel);
        }break;
      }
      case Page::Progress:
        txt(240,104,notice,font22);g.box(50,153,380,15,7,lightPanel);
        if(progress>0)g.box(50,153,progress*380/100,15,7,ice);
        snprintf(b,sizeof b,"%d%%",progress);txt(240,200,b,font22,ice);
        txt(240,246,"Giữ nguồn điện ổn định",font18,lavender);break;
      case Page::Confirm:
        txt(240,37,"Xác nhận cập nhật",font22);txt(240,82,version,font22,ice);
        txt(240,125,"Đối chiếu với CONFIRM.txt",font18,lavender);
        txt(240,157,digest,font22);
        txt(240,199,paired?"Đã xác minh khóa đã lưu":"Khóa mới. Chỉ tin khi mã khớp.",font18,paired?ice:pink);
        button(16,249,212,"Hủy");button(242,249,222,paired?"Cài đặt":"Tin và cài",true);break;
      case Page::Notice: case Page::Install:
        face(240,90,1,page==Page::Install?Expr::Happy:noticeFace);txt(240,163,notice,font22);
        txt(240,200,details,font18,lavender);
        if(page==Page::Notice)button(120,249,240,"Đã hiểu",true);
        break;
    }
  }
};
}
