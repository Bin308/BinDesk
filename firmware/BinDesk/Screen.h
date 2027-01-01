#pragma once
#include "Version.h"
#include "Canvas.h"
#include "Geometry.h"
#include <stdio.h>
#include <string.h>
namespace Bin {
enum class Page { Boot,Home,Face,Network,Manage,Test,Calibrate,Progress,Confirm,Notice,Install };
constexpr Color night=hex(0x0c1025), lavender=hex(0xcecff8), ice=hex(0x82f5d8), pink=hex(0xfc99b7),
                panel=hex(0x292d4f), lightPanel=hex(0x3c4066),muted=hex(0xa1acd9),deep=hex(0x0f2531);
struct Ui {
  Canvas g;
  Page page=Page::Boot;
  char ip[24]="", ap[22]="",password[18]="",pin[12]="",clock[8]="--:--",date[40]="Chưa đặt giờ",
       status[72]="Chưa kết nối",notice[112]="",details[100]="",digest[24]="",version[24]="";
  bool online=false,apOpen=false,web=false,touchOk=false,nvs=false,codec=false,flipped=false,paired=false;
  int brightness=65, step=0,volume=0,flash=16,mem=0,progress=0,remain=0,qrSize=0, mood=0;
  bool qr[49*49]={};
  void txt(int x,int y,const char *s,const Typeface &f=font18,Color col=white,int align=0){
    g.label(x,y,s,f,col,align);
  }
  void button(int x,int y,int w,const char *s,bool primary=false,int h=52){
    g.key(x,y,w,h,s,primary?ice:panel,primary?deep:white,font18);
  }
  void background(bool landscape=false){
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
  void face(int x,int y,int size,int expression){
    int d=36*size;
    for(int sign:{-1,1}){
      int cx=x+sign*d, cy=y-11*size;
      if(expression==1||expression==2){
        for(int i=-13;i<=13;i++)g.dot(cx+i*size,cy+(expression==2?-1:1)*(i*i/19-3)*size,3*size,ice);
      }else{
        for(int i=5;i>0;i--)g.box(cx-(13+i)*size,cy-(26+i)*size,(26+2*i)*size,(52+2*i)*size,(13+i)*size,mix(hex(0x1a1e38),hex(0x226564),6-i,6));
        g.box(cx-13*size,cy-26*size,26*size,52*size,13*size,ice);
        g.box(cx-7*size,cy-20*size,9*size,14*size,4*size,hex(0xdffff4));
      }
      g.box(x+sign*62*size-10*size,y+15*size,20*size,7*size,4*size,pink);
    }
    for(int i=-13;i<=13;i++)g.dot(x+i*size,y+(25-i*i/15)*size,2*size+1,ice);
  }
  void title(const char *text){
    txt(20,29,text,font22,white,-1);button(365,8,98,"Về",false,42);
  }
  void brand(){
    g.dot(23,28,5,ice);txt(36,28,"Bin",font22,white,-1);g.rect(79,19,1,18,lightPanel);
    txt(94,29,online?"Đã kết nối":"Ngoại tuyến",font15,online?ice:lavender,-1);
    char b[32];snprintf(b,sizeof b,"Sáng %d%%",brightness);
    g.box(353,9,111,39,15,panel);txt(408,29,b,font15);
  }
  void draw(){
    background(page==Page::Home||page==Page::Face||page==Page::Boot);
    char b[92];
    switch(page){
      case Page::Boot:
        face(240,115,1,0);txt(240,195,"Bin Desk",font22);txt(240,224,"v" BIN_VERSION,font15,ice);break;
      case Page::Home:
        brand();face(110,135,1,mood);
        txt(325,105,clock,font56);txt(325,152,date,font18,lavender);
        txt(325,180,touchOk?status:"Lỗi cảm ứng",font15,touchOk?ice:pink);
        button(16,251,142,"Wi-Fi",!online);button(168,251,144,"Kiểm tra");button(322,251,142,"Cập nhật",online);
        break;
      case Page::Face:
        face(240,145,2,mood);txt(240,261,clock,font36);break;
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
        button(16,249,142,"Thử loa",true);button(168,249,144,"Cảm ứng");button(322,249,142,"Xoay 180");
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
        face(240,90,1,page==Page::Install?1:0);txt(240,163,notice,font22);
        txt(240,200,details,font18,lavender);
        if(page==Page::Notice)button(120,249,240,"Đã hiểu",true);
        break;
    }
  }
};
}
