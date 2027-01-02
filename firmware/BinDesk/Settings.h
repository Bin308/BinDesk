#pragma once
#include "DeskTools.h"
#include "Theme.h"

namespace Bin {
// The display group is written as one NVS value. Older keys stay readable on rollback.
struct DisplaySettings { DevicePrefs dev{}; uint8_t light=65; };
inline bool validDisplay(const DisplaySettings &s){
  return s.light>=10&&s.light<=100&&s.dev.volume<=100&&
    s.dev.theme<themeCount&&s.dev.homeStyle<styleCount;
}
inline bool splitSettings(char *s,char **fields,unsigned count){
  bool changed=false;
  for(unsigned i=0;i<count;++i){
    fields[i]=s;
    char *sep=strchr(s,'\t');
    if((sep!=nullptr)!=(i+1<count))return false;
    if(sep)*sep=0;
    if(*s)changed=true;
    if(sep)s=sep+1;
  }
  return changed;
}
// Empty fields mean unchanged. Never narrow invalid numbers to an 8-bit value.
template<class T> inline bool readSetting(const char *s,T &value,int low,int high){
  if(!*s)return true;
  int result=0;
  for(;*s;++s){
    if(*s<'0'||*s>'9')return false;
    result=result*10+*s-'0';
    if(result>high)return false;
  }
  if(result<low)return false;
  value=T(result);return true;
}
inline bool coordinate(const char *s,float &out,int maxAbs){
  if(!*s)return true;
  char *end=nullptr;
  float v=strtof(s,&end);
  if(end==s||*end||!isfinite(v)||fabsf(v)>maxAbs)return false;
  out=v;return true;
}
inline bool patchDisplay(char *s,DisplaySettings &out){
  char *f[4];auto next=out;
  if(!splitSettings(s,f,4)||!readSetting(f[0],next.light,10,100)||
     !readSetting(f[1],next.dev.volume,0,100)||!readSetting(f[2],next.dev.theme,0,themeCount-1)||
     !readSetting(f[3],next.dev.homeStyle,0,styleCount-1))return false;
  out=next;return true;
}
inline bool patchDesk(char *s,DeskSettings &out){
  char *f[12];auto next=out;
  if(!splitSettings(s,f,12)||strlen(f[0])>=sizeof(next.city)||strpbrk(f[0],"\r\n"))return false;
  if(*f[0])snprintf(next.city,sizeof next.city,"%s",f[0]);
  if(!coordinate(f[1],next.lat,90)||!coordinate(f[2],next.lon,180)||
     !readSetting(f[3],next.alarmOn,0,1)||!readSetting(f[4],next.alarmHour,0,23)||
     !readSetting(f[5],next.alarmMin,0,59)||!readSetting(f[6],next.waterMins,0,180)||
     !readSetting(f[7],next.restMins,0,180)||!readSetting(f[8],next.nightOn,0,1)||
     !readSetting(f[9],next.nightStart,0,23)||!readSetting(f[10],next.nightEnd,0,23)||
     !readSetting(f[11],next.nightLight,5,50))return false;
  out=next;return true;
}
}
