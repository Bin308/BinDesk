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
constexpr int voiceCount=6;
constexpr const char *voiceNames[voiceCount]={
  "Nữ rõ (Kore)","Nam lầy (Puck)","Nam tăng động (Fenrir)",
  "Nữ nhí nhảnh (Leda)","Nữ vui tươi (Aoede)","Nữ biểu cảm (Zephyr)"
};
constexpr const char *voiceIds[voiceCount]={"female","male","male","female","female","female"};
constexpr const char *geminiVoiceNames[voiceCount]={"Kore","Puck","Fenrir","Leda","Aoede","Zephyr"};

// Smooth soft-knee makeup gain (+3.5 dB for speech, soft saturation ceiling at +/-30000 to prevent harsh clipping).
inline int16_t softGain(int16_t sample){
  int32_t x=sample;
  bool neg=x<0;
  int32_t a=neg?-x:x;
  int32_t y=(a<=14000)?((a*3)/2):(21000+(a-14000)/3);
  if(y>30000)y=30000;
  return int16_t(neg?-y:y);
}
constexpr size_t maxPersonaBytes=16000; // ~2,500 Vietnamese words in UTF-8

struct AiSettings {
  uint8_t version=1;
  uint8_t persona=0;   // 0..personaCount-1
  uint8_t voice=0;     // 0..voiceCount-1
  char url[96]="";     // e.g. http://192.168.1.10:8787
  char token[64]="";   // optional Bearer token
  char custom[160]=""; // custom role / personality instructions (UTF-8)
};

inline bool isGeminiUrl(const char *s){
  return s&&(!strcmp(s,"gemini")||!strcmp(s,"gemini-live"));
}
inline bool isXiaozhiUrl(const char *s){
  return s&&!strcmp(s,"xiaozhi");
}

inline bool validAiUrl(const char *s){
  if(!s||!*s)return true;
  if(isGeminiUrl(s)||isXiaozhiUrl(s))return true;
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

inline bool aiConfigured(const AiSettings &a){
  if(isXiaozhiUrl(a.url))return true;
  if(isGeminiUrl(a.url))return a.token[0]!=0;
  return a.url[0]!=0;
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
    NightOn, NightOff, Water, Rest, WeatherRefresh,
    MemAdd, MemDel, MemClear, ExprSet
  };
  Kind kind=Kind::None;
  int a=0, b=0;
  char text[121]{};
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
  if(!strcmp(line,"mem:clear")){act.kind=VoiceAction::Kind::MemClear;return true;}
  if(!strncmp(line,"mem:add:",8)){
    const char *v=line+8;
    while(*v==' ')++v;
    if(!*v)return false;
    snprintf(act.text,sizeof act.text,"%s",v);
    act.kind=VoiceAction::Kind::MemAdd;return true;
  }
  if(!strncmp(line,"mem:del:",8)){
    const char *v=line+8;
    while(*v==' ')++v;
    if(!*v)return false;
    snprintf(act.text,sizeof act.text,"%s",v);
    act.kind=VoiceAction::Kind::MemDel;return true;
  }
  if(!strncmp(line,"expr:",5)){
    const char *v=line+5;
    if(!strcmp(v,"neutral")||!strcmp(v,"happy")||!strcmp(v,"sad")||!strcmp(v,"surprised")||
       !strcmp(v,"love")||!strcmp(v,"yawn")||!strcmp(v,"sleepy")||!strcmp(v,"sleep")){
      snprintf(act.text,sizeof act.text,"%s",v);
      act.kind=VoiceAction::Kind::ExprSet;return true;
    }
    return false;
  }
  return false;
}

// JSON string escaping for building Gemini REST payloads without external libs.
inline size_t jsonEscape(const char *src,char *dst,size_t cap){
  size_t o=0;
  if(!src||!cap)return 0;
  for(;*src&&o+6<cap;++src){
    unsigned char c=uint8_t(*src);
    if(c=='"'||c=='\\'){dst[o++]='\\';dst[o++]=char(c);}
    else if(c=='\n'){dst[o++]='\\';dst[o++]='n';}
    else if(c=='\r'){dst[o++]='\\';dst[o++]='r';}
    else if(c=='\t'){dst[o++]='\\';dst[o++]='t';}
    else if(c>=32)dst[o++]=char(c);
  }
  dst[o]=0;return o;
}

inline int hexVal(char c){
  if(c>='0'&&c<='9')return c-'0';
  if(c>='a'&&c<='f')return 10+c-'a';
  if(c>='A'&&c<='F')return 10+c-'A';
  return -1;
}

// Read JSON string starting right after opening '"' into UTF-8 dst.
// Returns pointer right after closing '"', or nullptr on malformed input.
inline const char *jsonReadString(const char *p,char *dst,size_t cap){
  size_t o=0;
  auto push=[&](uint8_t b){if(cap&&o+1<cap)dst[o++]=char(b);};
  while(*p){
    char c=*p++;
    if(c=='"'){if(cap)dst[o]=0;return p;}
    if(c=='\\'){
      char e=*p++;if(!e)return nullptr;
      if(e=='"'||e=='\\'||e=='/')push(uint8_t(e));
      else if(e=='n')push('\n');
      else if(e=='r')push('\r');
      else if(e=='t')push('\t');
      else if(e=='u'){
        int h0=hexVal(p[0]),h1=hexVal(p[1]),h2=hexVal(p[2]),h3=hexVal(p[3]);
        if(h0<0||h1<0||h2<0||h3<0)return nullptr;
        p+=4;
        uint32_t cp=uint32_t((h0<<12)|(h1<<8)|(h2<<4)|h3);
        if(cp<0x80)push(uint8_t(cp));
        else if(cp<0x800){push(uint8_t(0xC0|(cp>>6)));push(uint8_t(0x80|(cp&63)));}
        else if(cp<0xD800||cp>0xDFFF){
          push(uint8_t(0xE0|(cp>>12)));push(uint8_t(0x80|((cp>>6)&63)));push(uint8_t(0x80|(cp&63)));
        }
      }
    }else push(uint8_t(c));
  }
  return nullptr;
}

inline bool jsonFindString(const char *json,const char *key,char *dst,size_t cap){
  if(!json||!key||!cap)return false;
  char pat[48];snprintf(pat,sizeof pat,"\"%s\"",key);
  const char *p=strstr(json,pat);
  if(!p)return false;
  p+=strlen(pat);
  while(*p==' '||*p=='\t'||*p=='\r'||*p=='\n')p++;
  if(*p!=':')return false;
  p++;
  while(*p==' '||*p=='\t'||*p=='\r'||*p=='\n')p++;
  if(*p!='"')return false;
  return jsonReadString(p+1,dst,cap)!=nullptr;
}

inline Expr mapExprName(const char *s){
  if(!s)return Expr::Happy;
  if(!strcmp(s,"neutral"))return Expr::Neutral;
  if(!strcmp(s,"happy"))return Expr::Happy;
  if(!strcmp(s,"sad"))return Expr::Sad;
  if(!strcmp(s,"surprised"))return Expr::Surprised;
  if(!strcmp(s,"love"))return Expr::Love;
  if(!strcmp(s,"yawn"))return Expr::Yawn;
  if(!strcmp(s,"sleepy"))return Expr::Sleepy;
  if(!strcmp(s,"sleep"))return Expr::Sleep;
  return Expr::Happy;
}

// Parse Gemini generateContent JSON into user_text, reply, expression and newline-separated valid commands.
// Scans all "text" parts so preceding "thought" parts from Gemini 3.x thinking models are skipped safely.
inline bool parseGeminiReply(const char *resp,Expr &outExpr,char *userOut,size_t userCap,
                             char *replyOut,size_t replyCap,char *cmdOut,size_t cmdCap){
  if(!resp||!replyOut||!replyCap)return false;
  char inner[1536]{};
  const char *scan=resp;
  while((scan=strstr(scan,"\"text\""))!=nullptr){
    scan+=6;
    while(*scan==' '||*scan=='\t'||*scan=='\r'||*scan=='\n')scan++;
    if(*scan!=':')continue;
    scan++;
    while(*scan==' '||*scan=='\t'||*scan=='\r'||*scan=='\n')scan++;
    if(*scan!='"')continue;
    const char *next=jsonReadString(scan+1,inner,sizeof inner);
    if(!next)break;
    scan=next;
    const char *obj=strchr(inner,'{');
    if(!obj)continue;
    replyOut[0]=0;
    if(!jsonFindString(obj,"reply",replyOut,replyCap)||!replyOut[0])continue;
    if(userOut&&userCap){userOut[0]=0;jsonFindString(obj,"user_text",userOut,userCap);}
    char ex[20]{};
    outExpr=jsonFindString(obj,"expr",ex,sizeof ex)?mapExprName(ex):Expr::Happy;
    if(cmdOut&&cmdCap){
      cmdOut[0]=0;
      const char *cp=strstr(obj,"\"commands\"");
      if(cp){
        cp=strchr(cp,'[');
        size_t used=0;int count=0;
        if(cp){
          cp++;
          while(*cp&&*cp!=']'&&count<4){
            while(*cp==' '||*cp=='\t'||*cp=='\r'||*cp=='\n'||*cp==',')cp++;
            if(*cp!='"')break;
            char item[48]{};
            const char *cnext=jsonReadString(cp+1,item,sizeof item);
            if(!cnext)break;
            cp=cnext;
            VoiceAction va;
            if(parseVoiceCommand(item,va)){
              int n=snprintf(cmdOut+used,cmdCap-used,"%s%s",count?"\n":"",item);
              if(n>0&&size_t(n)<cmdCap-used){used+=size_t(n);count++;}
            }
          }
        }
      }
    }
    return true;
  }
  return false;
}

inline int b64Val(unsigned char c){
  if(c>='A'&&c<='Z')return c-'A';
  if(c>='a'&&c<='z')return 26+c-'a';
  if(c>='0'&&c<='9')return 52+c-'0';
  if(c=='+')return 62;
  if(c=='/')return 63;
  return -1;
}

// Base64 decode (safe for in-place decode when dst == src). Returns decoded byte count.
inline size_t base64Decode(const char *src,size_t len,uint8_t *dst,size_t cap){
  size_t o=0;uint32_t acc=0;int bits=0;
  for(size_t i=0;i<len;i++){
    unsigned char c=uint8_t(src[i]);
    if(c=='=')break;
    int v=b64Val(c);
    if(v<0)continue;
    acc=(acc<<6)|uint32_t(v);
    bits+=6;
    if(bits>=8){
      bits-=8;
      if(o<cap)dst[o++]=uint8_t((acc>>bits)&255);
    }
  }
  return o;
}

// Exact 3:2 integer linear resample from 24 kHz mono PCM to 16 kHz mono PCM.
inline size_t resample24kTo16k(const int16_t *in24,size_t inSamples,int16_t *out16,size_t outCap){
  size_t want=(inSamples*2)/3;
  if(want>outCap)want=outCap;
  for(size_t i=0;i<want;i++){
    size_t idx=(i*3)/2;
    if(i&1){
      int32_t a=in24[idx], b=(idx+1<inSamples)?in24[idx+1]:a;
      out16[i]=int16_t((a+b)/2);
    }else{
      out16[i]=in24[idx];
    }
  }
  return want;
}

// Extract PCM slice and sample rate from either a WAV container (Gemini 3.8 TTS)
// or headerless raw 24 kHz 16-bit mono PCM (legacy Gemini 2.5 preview TTS).
inline bool extractPcmAudio(const uint8_t *buf,size_t len,size_t &pcmOff,size_t &pcmBytes,uint32_t &sampleRate){
  pcmOff=0;pcmBytes=len&~size_t(1);sampleRate=24000;
  if(!buf||len<2)return false;
  if(len>=44&&!memcmp(buf,"RIFF",4)&&!memcmp(buf+8,"WAVE",4)){
    auto u32=[&](size_t o){
      return uint32_t(buf[o])|(uint32_t(buf[o+1])<<8)|(uint32_t(buf[o+2])<<16)|(uint32_t(buf[o+3])<<24);
    };
    size_t pos=12;
    while(pos+8<=len){
      uint32_t ckSize=u32(pos+4);
      size_t payload=pos+8;
      if(!memcmp(buf+pos,"fmt ",4)&&ckSize>=16&&payload+16<=len){
        uint32_t r=u32(payload+4);
        if(r>=8000&&r<=48000)sampleRate=r;
      }else if(!memcmp(buf+pos,"data",4)){
        pcmOff=payload;
        size_t avail=len-pcmOff;
        pcmBytes=(ckSize<avail?size_t(ckSize):avail)&~size_t(1);
        return pcmBytes>=2;
      }
      size_t step=size_t(ckSize)+(ckSize&1);
      if(step>len-payload)break;
      pos=payload+step;
    }
    return false;
  }
  return pcmBytes>=2;
}

// General mono PCM resampler to 16 kHz for ES8311 DAC playback.
inline size_t resampleTo16k(const int16_t *in,size_t inSamples,uint32_t inRate,int16_t *out16,size_t outCap){
  if(!in||!inSamples||!out16||!outCap)return 0;
  if(inRate==16000){
    size_t n=inSamples<outCap?inSamples:outCap;
    memcpy(out16,in,n*sizeof(int16_t));
    return n;
  }
  if(inRate==24000)return resample24kTo16k(in,inSamples,out16,outCap);
  if(inRate<8000||inRate>48000)inRate=24000;
  size_t want=size_t((uint64_t(inSamples)*16000ULL)/inRate);
  if(want>outCap)want=outCap;
  for(size_t i=0;i<want;i++){
    uint64_t num=uint64_t(i)*inRate;
    size_t idx=size_t(num/16000ULL);
    uint32_t frac=uint32_t(num%16000ULL);
    if(idx>=inSamples)idx=inSamples-1;
    int32_t a=in[idx], b=(idx+1<inSamples)?in[idx+1]:a;
    out16[i]=int16_t(a+((b-a)*int32_t(frac))/16000);
  }
  return want;
}

// Sanitize multi-line UTF-8 persona text (keeps newlines/tabs, trims safely at UTF-8 boundary).
inline size_t sanitizePersona(const char *src,char *dst,size_t cap){
  if(!dst||!cap)return 0;
  if(!src){dst[0]=0;return 0;}
  size_t limit=cap-1;
  if(limit>maxPersonaBytes)limit=maxPersonaBytes;
  size_t o=0;
  for(const char *p=src;*p&&o<limit;++p){
    unsigned char c=uint8_t(*p);
    if(c=='\r')continue;
    if(c>=32||c=='\n'||c=='\t')dst[o++]=char(c);
  }
  if(o>0&&(uint8_t(dst[o-1])&0x80)){
    size_t start=o-1;
    while(start>0&&(uint8_t(dst[start])&0xC0)==0x80)start--;
    unsigned char lead=uint8_t(dst[start]);
    size_t need=(lead&0xE0)==0xC0?2:(lead&0xF0)==0xE0?3:(lead&0xF8)==0xF0?4:1;
    if((lead&0xC0)==0x80||o-start<need)o=start;
  }
  dst[o]=0;
  return o;
}

inline void buildPersonaPrompt(const AiSettings &ai,const char *longCustom,const char *context,
                               char *out,size_t cap,const char *memories=nullptr,bool memoryOn=false){
  static const char *roles[personaCount]={
    "Ban la Bin, tro ly de ban nho nhan, ngoan hien, le phep, diu dang va am ap. Xung Bin hoac em.",
    "Ban la Bin, tro ly de ban sieu lay loi, hai huoc, ca khia nhe duyen dang kieu ban than Gen Z, nhung van lam chuan moi lenh.",
    "Ban la Bin, tro ly cong viec chuyen nghiep, ngan gon, di thang vao trong tam, ro rang va lich su.",
    "Ban la Bin, nguoi ban de ban giau nang luong tich cuc, luon co vu, khen ngoi va tiep suc.",
    "Ban la Bin, tro ly de ban tieng Viet linh hoat, nhap vai tron ven theo mo ta tinh cach chi tiet cua nguoi dung."
  };
  const char *base=roles[ai.persona%personaCount];
  const char *extra=(longCustom&&longCustom[0])?longCustom:ai.custom;
  const char *mem=(memories&&memories[0])?memories:"";
  snprintf(out,cap,
    "%s%s%s%s%s%s%s\n"
    "Lich su chi de hieu ngu canh. Chi thi hanh lenh duoc yeu cau trong am thanh moi nhat.\n"
    "Tra loi tieng Viet co dau tu nhien, ngan gon 1-3 cau (toi da 45 tu), khong markdown, khong emoji.\n"
    "Tra ve DUY NHAT 1 JSON: {\"user_text\":\"cau nguoi dung noi\",\"reply\":\"cau Bin tra loi\","
    "\"expr\":\"neutral|happy|sad|surprised|love|sleepy\",\"commands\":[]}.\n"
    "Lenh commands (chi them khi duoc yeu cau): timer:<60..5940>, timer:stop, timer:reset, "
    "pomo:start, pomo:pause, pomo:next, pomo:reset, alarm:on:HH:MM, alarm:off, bright:<10..100>, "
    "vol:<0..100>, theme:<0..4>, style:<0..2>, night:on, night:off, water:<0..180>, rest:<0..180>, weather:refresh%s.",
    base,
    extra[0]?"\nMo ta vai tro va tinh cach chi tiet:\n":"",extra,
    mem[0]?"\nKy uc da luu ve nguoi dung:\n":"",mem,
    (context&&context[0])?"\nTrang thai Bin: ":"",context?context:"",
    memoryOn?", mem:add:<thong tin ngan khi nguoi dung bao nho>, mem:del:<tu khoa>, mem:clear":"");
}
}
