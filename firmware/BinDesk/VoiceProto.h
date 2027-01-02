#pragma once
// Voice assistant protocol (BINV1), customizable personas, AI settings and
// voice-controlled desk commands. Pure C++ without Arduino dependencies.
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "Face.h"
#include "Settings.h"
namespace Bin {
constexpr int personaCount=5;
constexpr const char *personaNames[personaCount]={"Ngoan hiền","Lầy lội","Trợ lý gọn","Động viên","Tùy chỉnh"};
constexpr const char *personaIds[personaCount]={"ngoan","lay","gon","dongvien","custom"};
constexpr int voiceCount=2;
constexpr const char *voiceNames[voiceCount]={"Nữ (Hoài My)","Nam (Nam Minh)"};
constexpr const char *voiceIds[voiceCount]={"female","male"};

struct AiSettings {
  uint8_t version=1;
  uint8_t persona=0;   // 0..personaCount-1
  uint8_t voice=0;     // 0..voiceCount-1
  char url[96]="";     // e.g. http://192.168.1.10:8787
  char token[64]="";   // optional Bearer token
  char custom[160]=""; // custom role / personality instructions (UTF-8)
};

inline bool validAiUrl(const char *s){
  if(!s||!*s)return true;
  if(strncmp(s,"http://",7)!=0&&strncmp(s,"https://",8)!=0)return false;
  size_t len=strlen(s);
  if(len>=sizeof(AiSettings::url))return false;
  const char *host=s+(s[4]=='s'?8:7);
  if(!*host||*host=='/'||*host==':')return false;
  for(size_t i=0;i<len;i++){
    unsigned char ch=uint8_t(s[i]);
    if(ch<=32||ch>=127)return false;
  }
  return true;
}

inline void clampAi(AiSettings &a){
  a.version=1;
  if(a.persona>=personaCount)a.persona=0;
  if(a.voice>=voiceCount)a.voice=0;
  a.url[sizeof(a.url)-1]=0;
  a.token[sizeof(a.token)-1]=0;
  a.custom[sizeof(a.custom)-1]=0;
  if(!validAiUrl(a.url))a.url[0]=0;
}

// Partial PATCH with 5 tab-separated fields: url, token, persona, voice, custom.
// Empty field = unchanged. "-" clears url, token or custom.
inline bool patchAi(char *s,AiSettings &out){
  char *f[5];auto next=out;
  if(!splitSettings(s,f,5))return false;
  if(*f[0]){
    if(!strcmp(f[0],"-"))next.url[0]=0;
    else{
      if(!validAiUrl(f[0]))return false;
      snprintf(next.url,sizeof next.url,"%s",f[0]);
      size_t n=strlen(next.url);
      while(n>0&&next.url[n-1]=='/')next.url[--n]=0;
    }
  }
  if(*f[1]){
    if(!strcmp(f[1],"-"))next.token[0]=0;
    else{
      if(strlen(f[1])>=sizeof(next.token)||strpbrk(f[1],"\r\n\t"))return false;
      snprintf(next.token,sizeof next.token,"%s",f[1]);
    }
  }
  if(!readSetting(f[2],next.persona,0,personaCount-1)||
     !readSetting(f[3],next.voice,0,voiceCount-1))return false;
  if(*f[4]){
    if(!strcmp(f[4],"-"))next.custom[0]=0;
    else{
      if(strlen(f[4])>=sizeof(next.custom)||strpbrk(f[4],"\r\n\t"))return false;
      snprintf(next.custom,sizeof next.custom,"%s",f[4]);
    }
  }
  out=next;return true;
}

// Base64 encode UTF-8 text for safe HTTP header transport (e.g. X-Bin-Prompt).
inline size_t base64Encode(const uint8_t *src,size_t len,char *dst,size_t cap){
  static const char tbl[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  size_t out=0;
  for(size_t i=0;i<len;i+=3){
    if(out+5>cap)break;
    uint32_t v=uint32_t(src[i])<<16;
    if(i+1<len)v|=uint32_t(src[i+1])<<8;
    if(i+2<len)v|=uint32_t(src[i+2]);
    dst[out++]=tbl[(v>>18)&63];
    dst[out++]=tbl[(v>>12)&63];
    dst[out++]=(i+1<len)?tbl[(v>>6)&63]:'=';
    dst[out++]=(i+2<len)?tbl[v&63]:'=';
  }
  if(out<cap)dst[out]=0;
  return out;
}

// 44-byte WAV header for 16 kHz, 16-bit mono PCM.
inline void writeWavHeader(uint8_t out[44],uint32_t pcmBytes,uint32_t rate=16000){
  auto put16=[&](int off,uint16_t v){out[off]=v&255;out[off+1]=v>>8;};
  auto put32=[&](int off,uint32_t v){
    out[off]=v&255;out[off+1]=(v>>8)&255;out[off+2]=(v>>16)&255;out[off+3]=v>>24;
  };
  memcpy(out,"RIFF",4);put32(4,36+pcmBytes);memcpy(out+8,"WAVEfmt ",8);
  put32(16,16);put16(20,1);put16(22,1);put32(24,rate);put32(28,rate*2);
  put16(32,2);put16(34,16);memcpy(out+36,"data",4);put32(40,pcmBytes);
}

// Compact BINV1 binary response header (18 bytes, little-endian).
struct VoiceHeader {
  static constexpr size_t size=18;
  static constexpr uint16_t maxUser=256, maxReply=512, maxCmd=256;
  static constexpr uint32_t maxPcm=960000; // 30s @ 16kHz 16-bit mono
  Expr expr=Expr::Neutral;
  uint8_t flags=0;
  uint16_t userLen=0, replyLen=0, cmdLen=0;
  uint32_t pcmBytes=0;
  bool parse(const uint8_t h[size]){
    if(memcmp(h,"BINV1\0",6)!=0)return false;
    auto u16=[&](int o){return uint16_t(h[o]|(uint16_t(h[o+1])<<8));};
    auto u32=[&](int o){return uint32_t(h[o])|(uint32_t(h[o+1])<<8)|(uint32_t(h[o+2])<<16)|(uint32_t(h[o+3])<<24);};
    if(h[6]>uint8_t(Expr::Sleep))return false;
    expr=Expr(h[6]);
    flags=h[7];
    userLen=u16(8);replyLen=u16(10);cmdLen=u16(12);pcmBytes=u32(14);
    if(userLen>maxUser||replyLen>maxReply||cmdLen>maxCmd||pcmBytes>maxPcm||(pcmBytes&1))return false;
    return true;
  }
};

struct VoiceAction {
  enum class Kind : uint8_t {
    None, TimerSet, TimerStop, TimerReset,
    PomoStart, PomoPause, PomoNext, PomoReset,
    AlarmOn, AlarmOff, Bright, Volume, Theme, Style,
    NightOn, NightOff, Water, Rest, WeatherRefresh
  };
  Kind kind=Kind::None;
  int a=0, b=0;
};

inline bool parseVoiceCommand(const char *line,VoiceAction &act){
  act={};
  if(!line||!*line)return false;
  auto num=[&](const char *s,int lo,int hi,int &out){
    int v=0;if(!*s)return false;
    if(!readSetting(s,v,lo,hi))return false;
    out=v;return true;
  };
  if(!strncmp(line,"timer:",6)){
    const char *v=line+6;
    if(!strcmp(v,"stop")){act.kind=VoiceAction::Kind::TimerStop;return true;}
    if(!strcmp(v,"reset")){act.kind=VoiceAction::Kind::TimerReset;return true;}
    if(num(v,60,5940,act.a)){act.kind=VoiceAction::Kind::TimerSet;return true;}
    return false;
  }
  if(!strcmp(line,"pomo:start")){act.kind=VoiceAction::Kind::PomoStart;return true;}
  if(!strcmp(line,"pomo:pause")){act.kind=VoiceAction::Kind::PomoPause;return true;}
  if(!strcmp(line,"pomo:next")){act.kind=VoiceAction::Kind::PomoNext;return true;}
  if(!strcmp(line,"pomo:reset")){act.kind=VoiceAction::Kind::PomoReset;return true;}
  if(!strcmp(line,"alarm:off")){act.kind=VoiceAction::Kind::AlarmOff;return true;}
  if(!strncmp(line,"alarm:on:",9)){
    const char *c=strchr(line+9,':');if(!c)return false;
    char hh[4]{};if(c-(line+9)<=0||c-(line+9)>2)return false;
    memcpy(hh,line+9,size_t(c-(line+9)));
    if(num(hh,0,23,act.a)&&num(c+1,0,59,act.b)){act.kind=VoiceAction::Kind::AlarmOn;return true;}
    return false;
  }
  if(!strncmp(line,"bright:",7)&&num(line+7,10,100,act.a)){act.kind=VoiceAction::Kind::Bright;return true;}
  if(!strncmp(line,"vol:",4)&&num(line+4,0,100,act.a)){act.kind=VoiceAction::Kind::Volume;return true;}
  if(!strncmp(line,"theme:",6)&&num(line+6,0,themeCount-1,act.a)){act.kind=VoiceAction::Kind::Theme;return true;}
  if(!strncmp(line,"style:",6)&&num(line+6,0,styleCount-1,act.a)){act.kind=VoiceAction::Kind::Style;return true;}
  if(!strcmp(line,"night:on")){act.kind=VoiceAction::Kind::NightOn;return true;}
  if(!strcmp(line,"night:off")){act.kind=VoiceAction::Kind::NightOff;return true;}
  if(!strncmp(line,"water:",6)&&num(line+6,0,180,act.a)){act.kind=VoiceAction::Kind::Water;return true;}
  if(!strncmp(line,"rest:",5)&&num(line+5,0,180,act.a)){act.kind=VoiceAction::Kind::Rest;return true;}
  if(!strcmp(line,"weather:refresh")){act.kind=VoiceAction::Kind::WeatherRefresh;return true;}
  return false;
}
}
