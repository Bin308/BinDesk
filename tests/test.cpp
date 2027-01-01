#include "../firmware/BinDesk/Screen.h"
#include "../firmware/BinDesk/Package.h"
#include <cassert>
#include <vector>
using namespace Bin;
// Independently model the panel as observed on the 1.0.0 setup page.
// With MX clear, native X=0 appears on the top edge, and native Y=0 on the left.
static Point glass(int col,int row,uint8_t madctl){
  assert((madctl&0xA0)==0 && (madctl&0x08));
  return {row,(madctl&0x40)?319-col:col};
}
int main(){
  assert(axisMask(255,255)==0);
  for(bool flipped:{false,true}){
    for(int row=0;row<480;++row)for(int col=0;col<320;++col){
      auto src=logical(col,row,flipped);
      auto old=glass(col,row,0x08),fixed=glass(col,row,displayMadctl);
      int x=flipped?479-src.x:src.x, y=flipped?319-src.y:src.y;
      assert(old.x==x && old.y==319-y);
      assert(fixed.x==x && fixed.y==y);
    }
  }
  for(bool flip:{false,true})for(int m=0;m<4;m++){
    assert(axisMask(255,m^1)==m);
    assert(axisMask(m,m)==m);
    Point raw[4];
    for(int i=0;i<4;i++){
      Point t=targets[i],p=native(t.x,t.y,flip);
      raw[i]={m&1?319-p.x:p.x,m&2?479-p.y:p.y};
    }
    assert(detect(raw,flip)==m);
    raw[0]=raw[1];assert(detect(raw,flip)==-1);
    for(int y=0;y<320;y++)for(int x=0;x<480;x++){
      Point p=native(x,y,flip),q=touch(m&1?319-p.x:p.x,m&2?479-p.y:p.y,flip,m);
      assert(x==q.x&&y==q.y);
    }
  }
  Package::Header h;
  static_assert(sizeof h==224);
  assert(!h.valid(1248,2000));
  memcpy(h.h,"BINDESK-S3P1",12);uint32_t version=BIN_RELEASE;
  memcpy(h.h+12,&version,4);h.h[17]=4;h.h[143]=72;
  assert(h.valid(1248,1024));assert(!h.valid(1249,1024));assert(!h.valid(1248,1023));
  h.h[0]=0xe9;assert(!h.valid(1248,1024));
  Ui ui;
  std::vector<Color> frame(480*320+2,0x7bde);ui.g.buf=&frame[1];
  auto run=[&](Page p,const char *file){
    ui.page=p;ui.draw();assert(frame.front()==0x7bde&&frame.back()==0x7bde);
    if(!file)return;
    FILE *out=fopen(file,"wb");assert(out);fprintf(out,"P6\n480 320\n255\n");
    for(int i=0;i<480*320;i++){
      Color c=ui.g.buf[i];fputc((c>>11)*255/31,out);fputc(((c>>5)&63)*255/63,out);fputc((c&31)*255/31,out);
    } fclose(out);
  };
  run(Page::Boot,"boot.ppm");run(Page::Home,"offline.ppm");
  ui.online=ui.web=ui.touchOk=ui.nvs=ui.codec=true;ui.volume=65;ui.mem=8;
  strcpy(ui.clock,"09:41");strcpy(ui.date,"Thứ bảy, 02/01/2027");strcpy(ui.status,"Giờ Việt Nam");
  run(Page::Home,"home.ppm");run(Page::Face,"face.ppm");run(Page::Test,"test.ppm");
  strcpy(ui.ip,"192.168.100.200");strcpy(ui.pin,"123456");ui.remain=600;
  run(Page::Manage,"manage.ppm");ui.apOpen=true;strcpy(ui.ap,"Bin-9F65");strcpy(ui.password,"TEST123456");
  run(Page::Network,"wifi.ppm");run(Page::Calibrate,nullptr);run(Page::Progress,nullptr);
  strcpy(ui.digest,"DB9F6A33C454A6555234");strcpy(ui.version,"Bin v" BIN_VERSION);run(Page::Confirm,"confirm.ppm");
  run(Page::Notice,nullptr);run(Page::Install,nullptr);
  puts("UI bounds, 1,228,800 transformed touch points, calibration and OTA header checks passed.");
}
