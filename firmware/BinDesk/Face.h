#pragma once
// Bin's face: expression state machine, idle behaviour and touch reactions.
// Pure logic without Arduino dependencies so it can be tested on a desktop.
#include <stdint.h>
#include <math.h>
namespace Bin {
enum class Expr : uint8_t { Neutral, Happy, Sad, Surprised, Love, Yawn, Sleepy, Sleep, Listening, Thinking, Speaking };
// One rendered frame. Integer fields so the app redraws only when a pixel changes.
struct Pose {
  Expr expr=Expr::Neutral;
  int open=100;   // eyelid opening in percent
  int gx=0,gy=0;  // gaze, -10..10 horizontally, -6..6 vertically
  int bob=0;      // breathing offset, -2..2 per size unit
  int zz=-1;      // sleep bubble phase 0..29, -1 hidden
  int talk=0;     // animated mouth level 0..100 while speaking
  bool operator==(const Pose &o) const {
    return expr==o.expr&&open==o.open&&gx==o.gx&&gy==o.gy&&bob==o.bob&&zz==o.zz&&talk==o.talk;
  }
  bool operator!=(const Pose &o) const {return !(*this==o);}
};
inline float clampf(float v,float lo,float hi){return v<lo?lo:v>hi?hi:v;}
struct Engine {
  static constexpr uint64_t minute=60000;
  uint32_t seed=0x2545F491;
  uint64_t last=0,lastTouch=0,lastTap=0,nextBlink=0,blinkAt=0,nextLook=0,moodEnd=0,nextYawn=0,nextSad=0;
  Expr mood=Expr::Neutral;
  bool asleep=false;
  int taps=0;
  float gx=0,gy=0,tx=0,ty=0;
  uint32_t rnd(){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;}
  int range(int lo,int hi){return lo+int(rnd()%uint32_t(hi-lo+1));}
  void start(uint64_t now,uint32_t s=0){
    if(s)seed=s;
    last=lastTouch=now;nextBlink=now+1400;nextLook=now+2500;
    nextYawn=now+range(15000,30000);nextSad=now+30000;
  }
  void show(Expr e,uint64_t now,int ms){mood=e;moodEnd=now+ms;}
  bool busy(uint64_t now) const {return now<moodEnd;}
  // Any touch counts as activity. A sleeping Bin wakes up surprised.
  void wake(uint64_t now){
    lastTouch=now;
    if(asleep){asleep=false;tx=ty=0;show(Expr::Surprised,now,800);nextYawn=now+range(15000,30000);}
  }
  void tap(uint64_t now){
    bool was=asleep;wake(now);
    if(was)return;
    taps=now-lastTap<700?taps+1:1;lastTap=now;
    if(taps>=4){show(Expr::Surprised,now,1400);taps=0;}
    else show(Expr::Happy,now,1100);
  }
  // Long press on the face, like stroking a pet.
  void pet(uint64_t now){wake(now);show(Expr::Love,now,2600);tx=ty=0;}
  void upset(uint64_t now,int ms=3500){wake(now);show(Expr::Sad,now,ms);}
  // Look towards a point, coordinates relative to the face centre in face units (-1..1).
  void lookAt(float x,float y,uint64_t now){tx=clampf(x,-1,1);ty=clampf(y,-0.6f,0.6f);nextLook=now+1600;}
  static bool blinks(Expr e){return e==Expr::Neutral||e==Expr::Sad||e==Expr::Surprised||e==Expr::Sleepy;}
  // The same configured night window drives expressions and the backlight.
  Pose update(uint64_t now,bool night,bool online,bool configured){
    float dt=float(now-last);last=now;if(dt>200)dt=200;
    uint64_t idle=now-lastTouch;
    if(!asleep&&!busy(now)&&idle>(night?5:20)*minute){asleep=true;tx=ty=0;}
    Expr base=asleep?Expr::Sleep:idle>(night?1:3)*minute?Expr::Sleepy:Expr::Neutral;
    if(!busy(now)){
      if(base==Expr::Neutral&&!online&&configured&&now>=nextSad){show(Expr::Sad,now,3000);nextSad=now+range(40000,75000);}
      else if(base==Expr::Sleepy&&now>=nextYawn){show(Expr::Yawn,now,2200);nextYawn=now+range(18000,35000);}
    }
    Expr e=busy(now)?mood:base;
    Pose p;p.expr=e;
    bool still=e==Expr::Sleep||e==Expr::Yawn||e==Expr::Love;
    if(now>=nextLook){
      if(still||rnd()%3==0)tx=ty=0;
      else {tx=range(-10,10)/10.f;ty=range(-6,6)/10.f;}
      nextLook=now+range(1200,4500);
    }
    if(still)tx=ty=0;
    float k=dt/110.f;if(k>1)k=1;
    gx+=(tx-gx)*k;gy+=(ty-gy)*k;
    p.gx=int(lroundf(gx*10));p.gy=int(lroundf(gy*10));
    int open=e==Expr::Sleepy?45:100;
    if(blinks(e)&&now>=nextBlink){
      blinkAt=now;
      nextBlink=now+(rnd()%5==0?330:range(2400,6000));  // sometimes a double blink
    }
    uint64_t b=now-blinkAt;
    if(blinkAt&&b<180){int t=int(b),shut=t<90?t*100/90:(180-t)*100/90;open=open*(100-shut)/100;}
    p.open=open;
    int period=e==Expr::Sleep?5200:3600;
    p.bob=int(lroundf(2*sinf(float(now%period)*6.2831853f/period)));
    if(e==Expr::Sleep)p.zz=int(now/110%30);
    return p;
  }
};
}
