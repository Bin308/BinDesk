#pragma once
#include "Version.h"
#include "Canvas.h"
#include "Geometry.h"
#include "Face.h"
#include "Lunar.h"
#include "DeskTools.h"
#include "Theme.h"
#include "VoiceProto.h"
#include "Memory.h"
#include <stdio.h>
#include <string.h>
namespace Bin {
enum class Page { Boot,Home,Face,Weather,Tools,Care,Style,Voice,Alert,Network,Manage,Test,Calibrate,Progress,Confirm,Notice,Install,Menu,Wash };
// Swipe carousel: Face(0) <- Home(1) -> Weather(2) -> Tools(3) -> Menu(4).
struct Span { int left,right; };
inline Span faceColumns(Page p){return p==Page::Face?Span{72,439}:p==Page::Home?Span{0,235}:Span{0,479};}
// Minute-by-minute pixel shift to prevent IPS image retention on static clock/UI elements.
inline Point shiftOffset(int s){
  constexpr int dx[5]={0,2,-2,4,-4}, dy[3]={0,3,-3};
  if(s<0)s=0;
  return {dx[s%5],dy[(s/5)%3]};
}
// Menu tiles: 3 x 2, 144 x 88, columns every 152 px from x=16, rows every 100 px.
constexpr int menuTop=70;
inline int menuTile(int x,int y){
  int c=(x-16)/152,r=(y-menuTop)/100;
  if(x<16||y<menuTop||c>2||r>1||(x-16)%152>=144||(y-menuTop)%100>=88)return -1;
  return r*3+c;
}
// Care cards: 2 x 2, 216 x 84, columns every 232 px from x=16, rows every 98 px from y=70.
inline int careTile(int x,int y){
  int c=(x-16)/232,r=(y-70)/98;
  if(x<16||y<70||c>1||r>1||(x-16)%232>=216||(y-70)%98>=84)return -1;
  return r*2+c;
}
struct Ui {
  Canvas g;
  Page page=Page::Boot;
  char ip[24]="", ap[22]="",password[18]="",pin[12]="",clock[8]="--:--",date[40]="Chưa đặt giờ",
       lunar[48]="",status[72]="Chưa kết nối",notice[112]="",details[100]="",digest[24]="",version[24]="",
       latest[20]="",alertTitle[64]="",alertSub[72]="",voiceReply[513]="",voiceUser[257]="",voiceNote[72]="",
       greeting[96]="";
  bool online=false,apOpen=false,web=false,touchOk=false,nvs=false,codec=false,flipped=false,paired=false,
       voiceDetected=false,nightActive=false,alertIsAlarm=false,weatherBusy=false,weatherFailed=false;
  int wifiCount=0,brightness=65,step=0,volume=0,flash=16,mem=0,progress=0,remain=0,qrSize=0,shift=0,toolTab=0,
      voiceMode=0,voiceLevel=0,voiceEnergy=0,voiceFloor=0,voiceSec=0,voiceTick=0;
  Pose pose;
  Expr noticeFace=Expr::Neutral, alertFace=Expr::Happy;
  DeskSettings desk{};
  DevicePrefs dev{};
  AiSettings ai{};
  AiPrefs aiPrefs{};
  WeatherData weather{};
  TimerState timer{};
  PomoState pomo{};
  AlarmState alarm{};
  Color night=themes[0].skyTop, skyBot=themes[0].skyBot, ridge0=themes[0].ridge[0],
        ridge1=themes[0].ridge[1], ridge2=themes[0].ridge[2], panel=themes[0].panel,
        lightPanel=themes[0].lightPanel, ice=themes[0].accent, glow=themes[0].glow,
        glint=themes[0].glint, pink=themes[0].blush, lavender=themes[0].sub,
        muted=themes[0].muted, deep=themes[0].deep, mouthDark=themes[0].mouthDark,
        softWhite=themes[0].text, sunGold=themes[0].sun;
  void applyTheme(){
    const auto &p=palette(dev.theme);
    night=p.skyTop;skyBot=p.skyBot;ridge0=p.ridge[0];ridge1=p.ridge[1];ridge2=p.ridge[2];
    panel=p.panel;lightPanel=p.lightPanel;ice=p.accent;glow=p.glow;glint=p.glint;
    pink=p.blush;lavender=p.sub;muted=p.muted;deep=p.deep;mouthDark=p.mouthDark;
    softWhite=p.text;sunGold=p.sun;
  }
  Color *cache=nullptr;  // optional second frame buffer holding the last background
  int cached=-1;
  bool qr[49*49]={};
  void txt(int x,int y,const char *s,const Typeface &f=font18,Color col=white,int align=0){
    g.label(x,y,s,f,col,align);
  }
  // Multi-line UTF-8 word wrap centered at x, safe for Vietnamese replies.
  void wrapTxt(int x,int y,int maxW,int maxLines,int lineH,const char *s,const Typeface &f=font18,Color col=white){
    if(!s||!*s)return;
    const char *p=s;
    for(int line=0;line<maxLines&&*p;line++){
      while(*p==' '||*p=='\n')p++;
      if(!*p)break;
      const char *start=p, *lastSpace=nullptr, *cur=p;
      int w=0;
      while(*cur&&*cur!='\n'){
        const char *prev=cur;
        uint16_t cp=nextCode(cur);
        int adv=glyph(f,cp).advance;
        if(w+adv>maxW&&prev>start){cur=lastSpace?lastSpace:prev;break;}
        w+=adv;
        if(cp==' ')lastSpace=cur;
      }
      size_t len=size_t(cur-start);
      while(len>0&&start[len-1]==' ')len--;
      char buf[140];
      if(len>=sizeof(buf)-4)len=sizeof(buf)-4;
      memcpy(buf,start,len);buf[len]=0;
      const char *rest=cur;
      while(*rest==' '||*rest=='\n')rest++;
      if(line+1==maxLines&&*rest&&len+3<sizeof(buf)){memcpy(buf+len,"...",4);}
      txt(x,y+line*lineH,buf,f,col,0);
      p=rest;
    }
  }
  void button(int x,int y,int w,const char *s,bool primary=false,int h=52){
    g.key(x,y,w,h,s,primary?ice:panel,primary?deep:white,font18);
  }
  void background(bool landscape=false){
    int key=(int(landscape)<<8)|int(dev.theme);
    if(cache&&cached==key){memcpy(g.buf,cache,480*320*sizeof(Color));return;}
    paintBackground(landscape);
    if(cache){memcpy(cache,g.buf,480*320*sizeof(Color));cached=key;}
  }
  void paintBackground(bool landscape){
    for(int y=0;y<320;y++)g.span(0,y,480,mix(night,skyBot,y,320));
    if(!landscape)return;
    for(int n=0;n<29;n++){
      int x=(n*137+13)%480,y=(n*43+11)%195;
      g.dot(x,y,n%3?0:1,n%4?lightPanel:muted);
    }
    const int ridges[3][13]={{206,198,205,218,202,190,209,217,205,197,211,203,182},
      {216,207,222,215,226,235,219,209,216,225,233,212,199},
      {232,244,234,225,231,243,228,234,245,240,222,231,225}};
    Color colors[]={ridge0,ridge1,ridge2};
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
    bool wide=e==Expr::Surprised||e==Expr::Listening;
    int w=(wide?30:26)*s,full=(wide?58:52)*s,open=e==Expr::Sad?p.open*82/100:e==Expr::Thinking?p.open*88/100:p.open;
    int h=full*open/100,bottom=cy+full/2;
    if(h<9*s){g.line(cx-12*s,bottom-4*s,cx+12*s,bottom-4*s,ice,2*s);}
    else{
      int top=bottom-h;
      for(int i=5;i>0;i--)g.box(cx-w/2-i*s,top-i*s,w+2*i*s,h+2*i*s,w/2+i*s,mix(mouthDark,glow,6-i,6));
      g.box(cx-w/2,top,w,h,w/2,ice);
      if(h>=28*s)g.box(cx-7*s+p.gx*s/5,top+6*s+p.gy*s/4,9*s,14*s,4*s,glint);
    }
    if(e==Expr::Sad){
      int ey=cy-full/2;
      g.line(cx+sign*15*s,ey-5*s,cx-sign*12*s,ey-14*s,lavender,2*s);
    }else if(e==Expr::Thinking){
      int ey=cy-full/2;
      g.line(cx-12*s,ey-10*s+(sign>0?-4*s:0),cx+12*s,ey-10*s+(sign>0?0:-4*s),lavender,2*s);
    }
  }
  void mouth(int x,int y,int s,Expr e,int talk=0){
    if(talk>10||e==Expr::Speaking){
      int h=clampInt(8+talk*22/100,8,28)*s, w=clampInt(16+talk*10/100,16,26)*s;
      g.box(x-w/2,y+19*s-h/2,w,h,larger(4*s,h/2),ice);
      if(h>=12*s)g.box(x-w/2+3*s,y+19*s-h/2+3*s,w-6*s,h-6*s,larger(2*s,(h-6*s)/2),mouthDark);
      return;
    }
    switch(e){
      case Expr::Happy:
        bowl(x,y+13*s,15*s,ice);bowl(x,y+15*s,12*s,mouthDark);g.dot(x,y+23*s,4*s,pink);break;
      case Expr::Sad:
        for(int i=-11;i<=11;i++)g.dot(x+i*s,y+(16+i*i/18)*s,2*s+1,ice);
        break;
      case Expr::Surprised:
        g.dot(x,y+22*s,9*s,ice);g.dot(x,y+22*s,6*s,mouthDark);break;
      case Expr::Listening:
        g.dot(x,y+21*s,6*s,ice);g.dot(x,y+21*s,3*s,mouthDark);break;
      case Expr::Thinking:
        g.line(x-5*s,y+22*s,x+9*s,y+20*s,ice,2*s);break;
      case Expr::Yawn:
        g.box(x-13*s,y+6*s,26*s,34*s,13*s,ice);g.box(x-10*s,y+9*s,20*s,28*s,10*s,mouthDark);break;
      case Expr::Sleep:
        g.line(x-6*s,y+21*s,x+6*s,y+21*s,ice,s+1);break;
      case Expr::Sleepy:
        for(int i=-8;i<=8;i++)g.dot(x+i*s,y+(22-i*i/15)*s,2*s+1,ice);
        break;
      default:
        for(int i=-13;i<=13;i++)g.dot(x+i*s,y+(25-i*i/15)*s,2*s+1,ice);
    }
  }
  void face(int x,int y,int s,const Pose &p){
    Expr e=p.expr;
    y+=p.bob*s;
    bool warm=e==Expr::Happy||e==Expr::Love||e==Expr::Listening;
    for(int sign:{-1,1}){
      int cx=x+sign*36*s+p.gx*s*8/10, cy=y-11*s+p.gy*s*6/10;
      eye(cx,cy,s,sign,p);
      if(e==Expr::Sad)continue;
      int bw=(warm?26:20)*s,bh=(warm?9:7)*s;
      g.box(x+sign*62*s-bw/2,y+15*s,bw,bh,4*s,e==Expr::Sleep?mix(pink,night,6,10):pink);
    }
    mouth(x+p.gx*s/4,y,s,e,p.talk);
    if(e==Expr::Thinking){
      for(int k=0;k<3;k++)g.dot(x+(52+k*9)*s,y-(36+k*6)*s,(2+k/2)*s,k==1?ice:lavender);
    }
    if(p.zz>=0)for(int k=0;k<3;k++){
      int q=(p.zz+k*10)%30;
      const Typeface &f=q<10?font15:q<20?font18:font22;
      txt(x+56*s+q,y-34*s-2*q,"z",f,q>24?muted:lavender,-1);
    }
  }
  void face(int x,int y,int s,Expr e){Pose p;p.expr=e;face(x,y,s,p);}
  void dots(int active,int total=5){
    int x0=240-(total-1)*9;
    for(int i=0;i<total;i++)g.dot(x0+18*i,305,i==active?5:4,i==active?ice:lightPanel);
  }
  void title(const char *text){
    txt(20,29,text,font22,white,-1);button(365,8,98,"Về",false,42);
  }
  void weatherArt(int x,int y,WeatherIcon icon){
    auto drawSun=[&](int sx,int sy,int r){
      for(int a=0;a<8;a++){
        float ang=a*0.785398f;
        g.line(sx+int((r+4)*cosf(ang)),sy+int((r+4)*sinf(ang)),
               sx+int((r+10)*cosf(ang)),sy+int((r+10)*sinf(ang)),sunGold,2);
      }
      g.dot(sx,sy,r,sunGold);
    };
    auto drawCloud=[&](int cx,int cy,Color c){
      g.dot(cx-16,cy+4,14,c);g.dot(cx,cy-6,18,c);g.dot(cx+18,cy+3,14,c);
      g.box(cx-24,cy+2,48,16,8,c);
    };
    switch(icon){
      case WeatherIcon::Sun: drawSun(x,y,16);break;
      case WeatherIcon::Partly: drawSun(x-12,y-12,12);drawCloud(x+4,y+6,softWhite);break;
      case WeatherIcon::Cloud: drawCloud(x,y,lavender);break;
      case WeatherIcon::Fog:
        drawCloud(x,y-8,muted);
        g.box(x-26,y+14,52,4,2,lavender);g.box(x-18,y+22,40,4,2,muted);break;
      case WeatherIcon::Rain:
        drawCloud(x,y-10,lavender);
        for(int i=-1;i<=1;i++)g.line(x+i*14,y+12,x+i*14-5,y+24,ice,2);
        break;
      case WeatherIcon::Storm:
        drawCloud(x,y-12,muted);
        g.line(x+2,y+8,x-8,y+19,sunGold,2);g.line(x-8,y+19,x+4,y+19,sunGold,2);
        g.line(x+4,y+19,x-5,y+30,sunGold,2);break;
    }
  }
  void brand(Point off={0,0}){
    int ox=off.x/2,oy=off.y/2;
    g.dot(23+ox,28+oy,5,nightActive?lavender:ice);txt(36+ox,28+oy,"Bin",font22,softWhite,-1);g.rect(79+ox,19+oy,1,18,lightPanel);
    const char *st=nightActive?"Chế độ đêm":online?"Đã kết nối":"Ngoại tuyến";
    txt(94+ox,29+oy,st,font15,nightActive?lavender:online?ice:muted,-1);
    bool aiReady=online&&aiConfigured(ai)&&!aiPrefs.micMute;
    g.box(274+ox,9+oy,71,39,15,aiReady?ice:panel);
    txt(309+ox,29+oy,aiPrefs.micMute?"Mic tắt":"Nói",font15,aiReady?deep:aiPrefs.micMute?muted:softWhite);
    char b[32];snprintf(b,sizeof b,"Sáng %d%%",brightness);
    g.box(353+ox,9+oy,111,39,15,panel);txt(408+ox,29+oy,b,font15,softWhite);
  }
  void draw(){
    applyTheme();
    bool scape=(page==Page::Home&&dev.homeStyle!=2)||page==Page::Face||page==Page::Boot||
               page==Page::Menu||page==Page::Weather||page==Page::Tools||page==Page::Style||page==Page::Voice;
    background(scape);
    char b[92];
    switch(page){
      case Page::Boot:
        face(240,115,1,pose);txt(240,195,"Bin Desk",font22);txt(240,224,"v" BIN_VERSION,font15,ice);break;
      case Page::Home: {
        Point off=shiftOffset(shift);
        brand(off);
        if(dev.homeStyle==1){
          // Clock-focused centered layout
          txt(240+off.x,108+off.y,clock,font56,softWhite);
          txt(240+off.x,156+off.y,date,font22,lavender);
          if(lunar[0])txt(240+off.x,186+off.y,lunar,font18,ice);
          if(!touchOk)txt(240+off.x,216+off.y,"Lỗi cảm ứng",font15,pink);
          else if(latest[0]){snprintf(b,sizeof b,"Có bản mới %s",latest);txt(240+off.x,216+off.y,b,font15,pink);}
          else if(weather.valid&&!weatherFailed){
            snprintf(b,sizeof b,"%s · %d C · %s · Độ ẩm %d%%",desk.city,weather.temp,weather.desc,weather.humidity);
            txt(240+off.x,216+off.y,b,font15,softWhite);
          }else txt(240+off.x,216+off.y,status,font15,muted);
        }else{
          face(112+off.x,158+off.y,1,pose);
          txt(338+off.x,98+off.y,clock,font56,softWhite);
          txt(338+off.x,145+off.y,date,font18,lavender);
          if(lunar[0])txt(338+off.x,171+off.y,lunar,font15,ice);
          if(dev.homeStyle==0){
            if(!touchOk)txt(338+off.x,197+off.y,"Lỗi cảm ứng",font15,pink);
            else if(latest[0]){snprintf(b,sizeof b,"Có bản mới %s",latest);txt(338+off.x,197+off.y,b,font15,pink);}
            else if(weather.valid&&!weatherFailed){
              snprintf(b,sizeof b,"%s · %d C · %s",desk.city,weather.temp,weather.desc);
              txt(338+off.x,197+off.y,b,font15,softWhite);
            }else txt(338+off.x,197+off.y,status,font15,muted);
          }
        }
        if(pomo.running){
          char mm[10];formatMmSs(pomo.remainSec,mm,sizeof mm);
          snprintf(b,sizeof b,"%s · %s",pomo.label(),mm);
          txt(240+off.x,272+off.y,b,font15,ice);
        }else if(timer.running){
          char mm[10];formatMmSs(timer.remainSec,mm,sizeof mm);
          snprintf(b,sizeof b,"Hẹn giờ · %s",mm);
          txt(240+off.x,272+off.y,b,font15,ice);
        }else if(greeting[0]){
          txt(240+off.x,272+off.y,greeting,font15,ice);
        }else if(desk.alarmOn){
          snprintf(b,sizeof b,"Báo thức %02d:%02d  ·  Vuốt ngang để mở tiện ích",desk.alarmHour,desk.alarmMin);
          txt(240+off.x,272+off.y,b,font15,muted);
        }else if(dev.homeStyle!=2){
          txt(240+off.x,272+off.y,"Vuốt ngang: Mặt · Thời tiết · Tiện ích · Cài đặt",font15,muted);
        }
        dots(1);
        break;
      }
      case Page::Face: {
        Point off=shiftOffset(shift);
        face(240+off.x,138+off.y,2,pose);txt(240+off.x,260+off.y,clock,font36,softWhite);dots(0);
        break;
      }
      case Page::Weather: {
        txt(20,29,desk.city,font22,white,-1);
        button(350,8,114,weatherBusy?"Đang tải":"Làm mới",false,42);
        g.box(16,62,448,136,18,panel);
        if(weather.valid){
          weatherArt(86,128,weather.icon);
          snprintf(b,sizeof b,"%d",weather.temp);
          int tw=textWidth(b,font56);
          txt(196,128,b,font56,softWhite,0);
          int dx=196+tw/2+9,dy=104;
          g.dot(dx,dy,5,ice);g.dot(dx,dy,2,panel);
          txt(dx+8,112,"C",font22,ice,-1);
          txt(272,96,weather.desc,font22,white,-1);
          snprintf(b,sizeof b,"Thấp %d / Cao %d C",weather.lo,weather.hi);txt(272,132,b,font15,lavender,-1);
          snprintf(b,sizeof b,weatherFailed?"%d%% · Dữ liệu cũ":"Độ ẩm  %d%%",weather.humidity);txt(272,160,b,font15,ice,-1);
        }else{
          txt(240,118,weatherBusy?"Đang tải thời tiết...":weatherFailed?"Chưa tải được thời tiết":"Chưa có dữ liệu thời tiết",font22,lavender);
          if(!weatherBusy)txt(240,154,online?"Chạm Làm mới để thử lại":"Kết nối Wi-Fi để xem thời tiết",font15,muted);
        }
        g.box(16,210,448,74,18,panel);
        txt(240,234,date,font18,softWhite);
        txt(240,262,lunar[0]?lunar:"Đang đồng bộ lịch âm dương",font18,ice);
        dots(2);break;
      }
      case Page::Tools: {
        const char *tabs[]={"Pomodoro","Hẹn giờ","Báo thức"};
        for(int i=0;i<3;i++)button(16+i*152,10,144,tabs[i],toolTab==i,42);
        if(toolTab==0){
          snprintf(b,sizeof b,"%s  ·  Đã xong %d phiên",pomo.label(),pomo.completed);
          txt(240,84,b,font18,lavender);
          formatMmSs(pomo.remainSec,b,sizeof b);
          txt(240,146,b,font56,pomo.phase==PomoState::Phase::Focus?softWhite:ice);
          txt(240,196,pomo.running?"Đang chạy":"25p tập trung · 5p nghỉ ngắn · 15p nghỉ dài",font15,muted);
          button(16,232,172,pomo.running?"Tạm dừng":"Bắt đầu",true,50);
          button(198,232,134,"Đổi phiên",false,50);
          button(342,232,122,"Đặt lại",false,50);
        }else if(toolTab==1){
          txt(240,80,timer.running?"Đang đếm ngược":"Đặt thời gian hẹn giờ",font18,lavender);
          formatMmSs(timer.remainSec,b,sizeof b);
          txt(240,136,b,font56,softWhite);
          const char *adj[]={"-5p","-1p","+1p","+5p"};
          for(int i=0;i<4;i++)button(40+i*102,178,94,adj[i],false,38);
          button(16,232,290,timer.running?"Tạm dừng":"Bắt đầu",true,50);
          button(318,232,146,"Đặt lại",false,50);
        }else{
          const char *st=alarm.snoozeAt!=0?"Đang báo lại sau ít phút":desk.alarmOn?"Báo thức hằng ngày đang bật":"Báo thức đang tắt";
          txt(240,80,st,font18,desk.alarmOn?ice:lavender);
          snprintf(b,sizeof b,"%02d:%02d",desk.alarmHour,desk.alarmMin);
          txt(240,136,b,font56,desk.alarmOn?softWhite:muted);
          const char *adj[]={"Giờ -","Giờ +","-1 phút","+1 phút"};
          for(int i=0;i<4;i++)button(40+i*102,178,94,adj[i],false,38);
          button(16,232,448,desk.alarmOn?"Tắt báo thức":"Bật báo thức",!desk.alarmOn,50);
        }
        dots(3);break;
      }
      case Page::Care: {
        title("Nhắc nhở & Ban đêm");
        char wSub[24],rSub[24],nSub[24],lSub[16];
        if(desk.waterMins)snprintf(wSub,sizeof wSub,"Mỗi %d phút",desk.waterMins);else snprintf(wSub,sizeof wSub,"Đang tắt");
        if(desk.restMins)snprintf(rSub,sizeof rSub,"Mỗi %d phút",desk.restMins);else snprintf(rSub,sizeof rSub,"Đang tắt");
        if(desk.nightOn)snprintf(nSub,sizeof nSub,"%02d:00 - %02d:00",desk.nightStart,desk.nightEnd);else snprintf(nSub,sizeof nSub,"Đang tắt");
        snprintf(lSub,sizeof lSub,"%d%%",desk.nightLight);
        const char *titles[]={"Uống nước","Nghỉ mắt","Chế độ đêm","Sáng ban đêm"};
        const char *subs[]={wSub,rSub,nSub,lSub};
        bool on[]={desk.waterMins>0,desk.restMins>0,desk.nightOn,desk.nightOn};
        for(int i=0;i<4;i++){
          int x=16+(i%2)*232,y=70+(i/2)*98;
          g.box(x,y,216,84,16,panel);g.dot(x+22,y+28,5,on[i]?ice:muted);
          txt(x+36,y+28,titles[i],font18,white,-1);txt(x+18,y+60,subs[i],font18,on[i]?lavender:muted,-1);
        }
        txt(240,282,"Chạm từng ô để đổi · Chỉnh chi tiết trên điện thoại",font15,muted);
        break;
      }
      case Page::Alert:
        face(240,92,1,alertFace);
        txt(240,166,alertTitle,font22,white);
        txt(240,202,alertSub,font18,ice);
        if(alertIsAlarm){button(16,249,212,"Báo lại 5p");button(242,249,222,"Tắt",true);}
        else button(100,249,280,"Đã hiểu",true);
        break;
      case Page::Voice: {
        button(16,8,166,personaNames[ai.persona%personaCount],false,42);
        button(365,8,98,"Về",false,42);
        face(240,108,1,pose);
        if(voiceMode>=1&&voiceMode<=4){
          bool isLive=!strcmp(ai.url,"gemini-live"), isXz=isXiaozhiUrl(ai.url);
          const char *st=isXz?(voiceMode==1?"Xiaozhi · Mic bật":"Xiaozhi · Mic tắt"):
                         isLive?(voiceMode==1?"Live · Mic bật":"Live · Mic tắt"):
                         (voiceMode==1?"Micro bật":"Micro tắt");
          txt(273,29,st,font15,voiceMode==1?ice:muted);
        }
        if(voiceMode==1){
          if(!voiceDetected&&voiceReply[0]){
            wrapTxt(240,165,438,voiceNote[0]?1:2,21,voiceReply,font18,softWhite);
            if(voiceNote[0])wrapTxt(240,188,440,1,18,voiceNote,font15,pink);
          }else{
            // Listening: live microphone sound-wave equalizer
            int base=clampInt(voiceLevel,8,100);
            const int wts[7]={35,60,85,100,85,60,35};
            for(int i=0;i<7;i++){
              int h=clampInt(8+base*wts[i]/280+((voiceTick+i*3)%5)*2,8,38);
              g.box(164+i*24,186-h/2,12,h,6,i==3?pink:ice);
            }
          }
          if(voiceDetected){
            snprintf(b,sizeof b,"Đang nghe... %d / 12 giây",voiceSec);
            txt(240,224,b,font18,ice);
          }else{
            snprintf(b,sizeof b,"Mời nói (%ds) · Âm %d / Nền %d",voiceSec,voiceEnergy,voiceFloor);
            txt(240,224,b,font15,ice);
          }
          button(16,252,212,"Kết thúc");
          button(242,252,222,voiceDetected?"Gửi ngay":"Thu ngay",true);
        }else if(voiceMode==2){
          const char *th=isXiaozhiUrl(ai.url)?"Đang kết nối Xiaozhi...":
                         !strcmp(ai.url,"gemini-live")?"Gemini Live đang xử lý...":"Bin đang suy nghĩ...";
          txt(240,182,th,font22,lavender);
          for(int i=0;i<3;i++)g.dot(216+i*24,218,(voiceTick%3==i)?7:4,(voiceTick%3==i)?ice:lightPanel);
          button(120,252,240,"Kết thúc");
        }else if(voiceMode==3){
          wrapTxt(240,174,444,3,23,voiceReply[0]?voiceReply:"Bin đang trả lời...",font18,softWhite);
          button(16,252,212,"Kết thúc");button(242,252,222,"Dừng nói",true);
        }else if(voiceMode==5){
          bool isAct=voiceReply[0]&&strstr(voiceReply,"Mã kích hoạt")!=nullptr;
          wrapTxt(240,178,444,2,24,voiceReply[0]?voiceReply:"Không kết nối được AI",font18,isAct?ice:pink);
          txt(240,228,isXiaozhiUrl(ai.url)?"Nhập mã tại xiaozhi.me rồi bấm Thử lại":"Cài đặt > Wi-Fi > Trợ lý AI để nhập khóa Gemini",font15,muted);
          button(16,252,290,aiConfigured(ai)?"Thử lại":"Mở cài đặt AI",true);button(318,252,146,"Về");
        }else if(voiceMode==4){
          wrapTxt(240,165,438,2,21,voiceReply,font18,softWhite);
          txt(240,224,"Sắp nghe tiếp...",font18,ice);
          button(120,252,240,"Kết thúc");
        }else{
          txt(240,182,aiConfigured(ai)?"Chạm Nói chuyện để trò chuyện":"Chưa nhập khóa Gemini API",font18,lavender);
          snprintf(b,sizeof b,"Vai trò: %s · %s",personaNames[ai.persona%personaCount],voiceNames[ai.voice%voiceCount]);
          txt(240,214,b,font15,muted);
          button(16,252,290,aiConfigured(ai)?"Nói chuyện":"Mở cài đặt AI",true);button(318,252,146,"Về");
        }
        break;
      }
      case Page::Style: {
        title("Giao diện & Âm thanh");
        char vSub[20],bSub[16];
        if(dev.volume==0)snprintf(vSub,sizeof vSub,"Đang tắt");else snprintf(vSub,sizeof vSub,"%d%%",dev.volume);
        snprintf(bSub,sizeof bSub,"%d%%",brightness);
        const char *titles[]={"Bảng màu","Bố cục","Âm lượng","Độ sáng"};
        const char *subs[]={palette(dev.theme).name,styleNames[dev.homeStyle%styleCount],vSub,bSub};
        for(int i=0;i<4;i++){
          int x=16+(i%2)*232,y=70+(i/2)*98;
          g.box(x,y,216,84,16,panel);
          g.dot(x+22,y+28,5,i==2&&dev.volume==0?muted:ice);
          txt(x+36,y+28,titles[i],font18,white,-1);txt(x+18,y+60,subs[i],font18,lavender,-1);
          if(i==0){
            for(int t=0;t<themeCount;t++){
              int sx=x+128+t*16;
              g.dot(sx,y+60,t==dev.theme?6:4,themes[t].accent);
            }
          }
        }
        txt(240,282,"Chạm từng ô để đổi · Chỉnh chi tiết trên điện thoại",font15,muted);
        break;
      }
      case Page::Menu: {
        title("Cài đặt");
        const char *names[]={"Wi-Fi","Cập nhật","Nhắc nhở","Giao diện","Kiểm tra","Xoay 180"};
        char updSub[28];
        if(latest[0])snprintf(updSub,sizeof updSub,"Có %s",latest);
        else snprintf(updSub,sizeof updSub,"%s",online?"Từ GitHub":"Cần Wi-Fi");
        const char *subs[]={"Khóa AI · Mô tả",updSub,"Nước · Nghỉ · Đêm",
                            palette(dev.theme).name,"Loa · Mic · Xả ảnh",flipped?"Đã xoay":"Mặc định"};
        for(int i=0;i<6;i++){
          int x=16+(i%3)*152,y=menuTop+(i/3)*100;
          g.box(x,y,144,88,16,panel);g.dot(x+22,y+27,5,(i==0&&!online)||(i==1&&latest[0])?pink:ice);
          txt(x+36,y+27,names[i],font18,white,-1);txt(x+16,y+62,subs[i],font15,lavender,-1);
        }
        dots(4);break;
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
        if(apOpen){
          if(wifiCount>=0)snprintf(b,sizeof b,"%d mạng Wi-Fi",wifiCount);
          else snprintf(b,sizeof b,"%s",wifiCount==-1?"Đang dò...":"Lỗi dò Wi-Fi");
          txt(464,222,b,font15,wifiCount<-1?pink:ice,1);
          button(16,249,448,"Để sau");
        }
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
        if(progress<0){
          txt(240,127,notice,font22,ice);
          txt(240,177,"Điểm phát của Bin sắp mở",font18,lavender);break;
        }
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
