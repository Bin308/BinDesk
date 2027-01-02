#pragma once
// Desk utilities pure logic: settings, night mode, alarm, timer, Pomodoro,
// water/rest reminders and Open-Meteo weather JSON parser.
// No Arduino dependencies so everything is unit-tested on desktop.
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
namespace Bin {
struct DeskSettings {
  uint8_t version=1;
  bool alarmOn=false;
  uint8_t alarmHour=7, alarmMin=0;
  uint8_t waterMins=60;   // 0 = off
  uint8_t restMins=60;    // 0 = off
  bool nightOn=true;
  uint8_t nightStart=22, nightEnd=6, nightLight=12;
  float lat=21.0285f, lon=105.8542f;
  char city[32]="Hà Nội";
};
inline void clampSettings(DeskSettings &s){
  s.version=1;
  if(s.alarmHour>23)s.alarmHour=7;
  if(s.alarmMin>59)s.alarmMin=0;
  if(s.waterMins>180)s.waterMins=60;
  if(s.restMins>180)s.restMins=60;
  if(s.nightStart>23)s.nightStart=22;
  if(s.nightEnd>23)s.nightEnd=6;
  if(s.nightLight<5)s.nightLight=5;
  if(s.nightLight>50)s.nightLight=50;
  if(!isfinite(s.lat)||s.lat<-90||s.lat>90)s.lat=21.0285f;
  if(!isfinite(s.lon)||s.lon<-180||s.lon>180)s.lon=105.8542f;
  s.city[sizeof(s.city)-1]=0;
  if(!s.city[0])snprintf(s.city,sizeof s.city,"Hà Nội");
}
inline bool isNightHour(int hour,const DeskSettings &s){
  if(!s.nightOn||hour<0||hour>23||s.nightStart==s.nightEnd)return false;
  if(s.nightStart>s.nightEnd)return hour>=s.nightStart||hour<s.nightEnd;
  return hour>=s.nightStart&&hour<s.nightEnd;
}
// All durations use monotonic milliseconds, independent of NTP and frame rate.
struct Countdown {
  int remainSec;
  bool running=false, ringing=false;
  uint64_t due=0,pausedMs=0;
  explicit Countdown(int sec):remainSec(sec){}
  void setDuration(int sec){
    remainSec=sec;running=ringing=false;due=pausedMs=0;
  }
  bool expired(uint64_t now){
    if(!running)return false;
    if(now<due){remainSec=int((due-now+999)/1000);return false;}
    running=false;remainSec=0;due=0;return true;
  }
  void toggle(uint64_t now){
    if(ringing)return;
    if(running){
      if(now>=due)return;  // expiration is handled by the event loop
      pausedMs=due-now;remainSec=int((pausedMs+999)/1000);running=false;
    }else{
      due=now+(pausedMs?pausedMs:uint64_t(remainSec)*1000);
      pausedMs=0;running=true;
    }
  }
};
struct TimerState : Countdown {
  int presetSec=300;
  TimerState():Countdown(300){}
  void adjust(int deltaSec){
    if(running||ringing)return;
    presetSec+=deltaSec;
    if(presetSec<60)presetSec=60;
    if(presetSec>99*60)presetSec=99*60;
    reset();
  }
  void toggle(uint64_t now){
    if(!running&&!ringing&&remainSec<=0)reset();
    Countdown::toggle(now);
  }
  void reset(){setDuration(presetSec);}
  bool tick(uint64_t now){
    if(!expired(now))return false;
    ringing=true;return true;
  }
};
struct PomoState : Countdown {
  enum class Phase : uint8_t { Focus, ShortBreak, LongBreak };
  static constexpr int focusSec=25*60, shortSec=5*60, longSec=15*60;
  Phase phase=Phase::Focus;
  int completed=0;
  PomoState():Countdown(focusSec){}
  static int durationFor(Phase p){
    return p==Phase::Focus?focusSec:p==Phase::ShortBreak?shortSec:longSec;
  }
  const char *label()const{
    return phase==Phase::Focus?"Tập trung":phase==Phase::ShortBreak?"Nghỉ ngắn":"Nghỉ dài";
  }
  void reset(){phase=Phase::Focus;completed=0;setDuration(focusSec);}
  void nextPhase(bool countComplete){
    if(phase==Phase::Focus){
      if(countComplete)completed++;
      phase=(countComplete&&completed%4==0)?Phase::LongBreak:Phase::ShortBreak;
    }else phase=Phase::Focus;
    setDuration(durationFor(phase));
  }
  bool tick(uint64_t now){
    if(!expired(now))return false;
    nextPhase(true);ringing=true;return true;
  }
};
struct AlarmState {
  int lastDay=-1;
  uint64_t snoozeAt=0;
  bool ringing=false;
  bool check(int day,int hour,int minute,const DeskSettings &s,uint64_t now){
    if(!s.alarmOn){stop();return false;}
    if(snoozeAt&&now>=snoozeAt){snoozeAt=0;ringing=true;return true;}
    if(day>=0&&hour==s.alarmHour&&minute==s.alarmMin&&lastDay!=day){
      lastDay=day;snoozeAt=0;ringing=true;return true;
    }
    return false;
  }
  void snooze(uint64_t now){ringing=false;snoozeAt=now+300000;}
  void stop(){ringing=false;snoozeAt=0;}
};
// Each source keeps its own pending flag until that particular alert is dismissed.
enum class AlertKind : uint8_t {None,Alarm,Timer,Pomo,Water,Rest};
inline AlertKind pendingAlert(const AlarmState &a,const TimerState &t,const PomoState &p){
  return a.ringing?AlertKind::Alarm:t.ringing?AlertKind::Timer:p.ringing?AlertKind::Pomo:AlertKind::None;
}
inline void dismiss(AlertKind kind,AlarmState &a,TimerState &t,PomoState &p,bool snooze,uint64_t now){
  if(kind==AlertKind::Alarm){if(snooze)a.snooze(now);else a.stop();}
  if(kind==AlertKind::Timer)t.ringing=false;
  if(kind==AlertKind::Pomo)p.ringing=false;
}
enum class RemindKind : uint8_t { None, Water, Rest };
struct ReminderState {
  int waterSec=0, restSec=0;
  RemindKind tick(const DeskSettings &s,bool night,bool suppressed){
    if(night||suppressed)return RemindKind::None;
    if(s.waterMins>0&&++waterSec>=int(s.waterMins)*60){waterSec=0;return RemindKind::Water;}
    if(s.restMins>0&&++restSec>=int(s.restMins)*60){restSec=0;return RemindKind::Rest;}
    return RemindKind::None;
  }
  void reset(){waterSec=0;restSec=0;}
};
enum class WeatherIcon : uint8_t { Sun, Partly, Cloud, Fog, Rain, Storm };
struct WeatherData {
  bool valid=false;
  int temp=0, hi=0, lo=0, humidity=0, code=0;
  WeatherIcon icon=WeatherIcon::Sun;
  char desc[28]="Chưa có dữ liệu";
};
inline WeatherIcon weatherIcon(int code){
  if(code==0)return WeatherIcon::Sun;
  if(code<=2)return WeatherIcon::Partly;
  if(code==3)return WeatherIcon::Cloud;
  if(code==45||code==48)return WeatherIcon::Fog;
  if(code>=95)return WeatherIcon::Storm;
  return WeatherIcon::Rain;
}
inline const char *weatherDesc(int code){
  if(code==0)return "Trời quang";
  if(code==1)return "Nắng nhẹ";
  if(code==2)return "Ít mây";
  if(code==3)return "Nhiều mây";
  if(code==45||code==48)return "Sương mù";
  if(code>=51&&code<=57)return "Mưa phùn";
  if(code==61||code==80)return "Mưa nhẹ";
  if(code==63||code==81)return "Mưa vừa";
  if(code==65||code==82)return "Mưa lớn";
  if(code>=66&&code<=77)return "Mưa lạnh";
  if(code>=95)return "Giông bão";
  return "Có mây";
}
inline bool findNumber(const char *scope,const char *key,double &out){
  const char *p=strstr(scope,key);
  if(!p)return false;
  p+=strlen(key);
  while(*p==' '||*p=='\t'||*p=='['||*p==':')p++;
  char *end=nullptr;
  double v=strtod(p,&end);
  if(end==p||!isfinite(v))return false;
  out=v;return true;
}
inline bool parseOpenMeteo(const char *json,WeatherData &out){
  if(!json)return false;
  const char *cur=strstr(json,"\"current\":{");
  if(!cur)return false;
  double t=0,rh=0,wc=0;
  if(!findNumber(cur,"\"temperature_2m\":",t)||
     !findNumber(cur,"\"relative_humidity_2m\":",rh)||
     !findNumber(cur,"\"weather_code\":",wc))return false;
  double hi=t,lo=t;
  const char *daily=strstr(json,"\"daily\":{");
  if(daily){
    findNumber(daily,"\"temperature_2m_max\":",hi);
    findNumber(daily,"\"temperature_2m_min\":",lo);
  }
  out.valid=true;
  out.temp=int(lround(t));
  out.hi=int(lround(hi));
  out.lo=int(lround(lo));
  out.humidity=int(lround(rh));
  if(out.humidity<0)out.humidity=0;
  if(out.humidity>100)out.humidity=100;
  out.code=int(lround(wc));
  out.icon=weatherIcon(out.code);
  snprintf(out.desc,sizeof out.desc,"%s",weatherDesc(out.code));
  return true;
}
inline void formatMmSs(int sec,char *out,size_t n){
  if(sec<0)sec=0;
  if(sec>5999)sec=5999;
  snprintf(out,n,"%02d:%02d",sec/60,sec%60);
}
}
