#pragma once
#include "VoiceProto.h"

namespace Bin {
// 16 kHz mono PCM. Keep a short look-back window until the user actually
// speaks. The 30 s idle budget is wall time, independent of the 8 s WAV cap.
struct VoiceGate {
  static constexpr unsigned frame=320, maxSamples=16000*12, timeoutMs=30000;
  static constexpr unsigned onsetMs=60, endMs=1200;
  unsigned used=0, loudMs=0, quietMs=0, resumeMs=0, frames=0;
  bool heard=false, manual=false;
  uint8_t sens=1; // 0 = low (noisy room), 1 = medium (default), 2 = high (soft/far voice)
  int floor=12, peak=0, maxPeak=0, lastEnergy=0, speechEnergy=0, low=32768, high=0;

  bool expired(uint32_t elapsedMs) const { return !heard && elapsedMs>=timeoutMs; }
  void forceStart(){ heard=true; manual=true; quietMs=0; resumeMs=0; }
  // Accept one complete stereo DMA block. Return true when the WAV is ready.
  bool push(const int16_t *raw,int16_t *pcm){
    if(used>=maxSamples)return true;
    if(!heard&&used>=frame*20){
      used=frame*14;
      memmove(pcm,pcm+frame*6,used*sizeof(*pcm));
    }
    int sum=0;
    for(unsigned i=0;i<frame;i++){
      int l=raw[2*i],r=raw[2*i+1];
      int s=abs(l)>=abs(r)?l:r;
      pcm[used+i]=int16_t(s);
      sum+=s;
    }
    int mean=sum/int(frame),energy=0;
    peak=0;
    for(unsigned i=0;i<frame;i++){
      int a=abs(int(pcm[used+i])-mean);
      energy+=a;
      if(a>peak)peak=a;
    }
    if(peak>maxPeak)maxPeak=peak;
    used+=frame;
    ++frames;
    energy/=int(frame);
    lastEnergy=energy;
    // Calibrated for quiet/noisy rooms with user-selectable mic sensitivity (0/1/2).
    // Once speech starts, hold threshold adapts to the user's own voice level
    // above room noise, and single 20 ms noise spikes cannot reset end-of-speech.
    int pOn=sens==0?(floor*3+75):sens==2?(floor*3/2+30):(floor*2+45);
    int eOn=sens==0?(floor*2+20):sens==2?(floor+floor/3+8):(floor+floor/2+12);
    int pMin=sens==0?95:sens==2?45:65;
    int eMin=sens==0?30:sens==2?14:20;
    int eBase=sens==0?(floor*2+24):(floor+floor*3/5+16);
    int eRel=floor+(speechEnergy>floor?(speechEnergy-floor)/3:0);
    int eHold=eBase>eRel?eBase:eRel;
    int pHold=sens==0?(floor*3+65):(floor*2+45);
    int needPeak=heard?(pHold>pMin?pHold:pMin):(pOn>pMin?pOn:pMin);
    int needEnergy=heard?(eHold>eMin+2?eHold:eMin+2):(eOn>eMin?eOn:eMin);
    bool loud=peak>=needPeak && energy>=needEnergy;
    if(loud){
      if(!heard){
        quietMs=0;
        loudMs+=20;
        if(energy<low)low=energy;
        if(energy>high)high=energy;
        bool modulated=high*100>=low*103;
        bool veryLoud=peak>=3000 && energy>=floor*5+250;
        if(loudMs>=onsetMs && (modulated||veryLoud)){
          heard=true;
          speechEnergy=high;
        }
        if(!heard&&loudMs>=360){
          floor=(floor+energy)/2;
          if(floor>1800)floor=1800;
          loudMs=0;low=32768;high=0;
        }
      }else{
        if(speechEnergy==0)speechEnergy=energy;
        else if(energy>speechEnergy)speechEnergy=(speechEnergy*3+energy)/4;
        else speechEnergy=(speechEnergy*31+energy)/32;
        if(quietMs<160){
          quietMs=0;resumeMs=0;
        }else{
          resumeMs+=20;
          if(resumeMs>=40){quietMs=0;resumeMs=0;}
          else quietMs+=20; // ignore isolated 20 ms room noise pops
        }
      }
    }else if(heard){
      resumeMs=0;
      quietMs+=20;
    }else{
      loudMs=0;low=32768;high=0;
      int w=frames<=20?7:15;
      floor=(floor*w+energy)/(w+1);
      if(floor<4)floor=4;
      if(floor>1800)floor=1800;
    }
    if(manual&&used<16000*2)return false;
    return used==maxSamples || quietMs>=endMs;
  }
  unsigned uploadSamples() const {
    if(!heard)return 0;
    // Preserve the tail of the last syllable, skip most of the waiting period.
    return used-(quietMs>160?(quietMs-160)*16:0);
  }
};

inline bool endConversation(const char *text){
  if(!text)return false;
  while(*text==' ')++text;
  size_t n=strlen(text);
  while(n&&strchr(" .!?\r\n",text[n-1]))--n;
  const char *phrases[]={
    "dừng trò chuyện","Dừng trò chuyện",
    "kết thúc trò chuyện","Kết thúc trò chuyện",
    "tạm biệt Bin","Tạm biệt Bin","tạm biệt bin","Tạm biệt bin",
    "tạm biệt","Tạm biệt","thôi nghỉ đi","Thôi nghỉ đi",
    "nghỉ đi","Nghỉ đi","thôi nhé","Thôi nhé","bye","Bye"
  };
  for(auto phrase:phrases)if(n==strlen(phrase)&&!memcmp(text,phrase,n))return true;
  return false;
}

// Owned by the UI only. A worker gets a serialized snapshot, never a pointer
// back into this object. No recordings, commands or persistent storage here.
struct VoiceSession {
  static constexpr unsigned limit=4;
  static constexpr size_t historyCap=limit*(2*(256+512)+128)+1;
  struct Turn { char question[257],answer[513]; };
  Turn turns[limit]{};
  unsigned count=0;
  bool running=false;
  uint64_t nextAt=0;
  void close(){
    memset(turns,0,sizeof turns);
    count=0;running=false;nextAt=0;
  }
  void open(){close();running=true;}
  void complete(uint64_t now,const char *question,const char *answer){
    if(!running||nextAt)return;
    nextAt=now+350; // after amplifier mute, before rearming the microphone
    if(!question[0]||!answer[0])return;
    if(count==limit){
      memmove(turns,turns+1,(limit-1)*sizeof(Turn));
      --count;
    }
    auto &t=turns[count++];
    sanitizePersona(question,t.question,sizeof t.question);
    sanitizePersona(answer,t.answer,sizeof t.answer);
  }
  bool takeNext(uint64_t now){
    if(!running||!nextAt||now<nextAt)return false;
    nextAt=0;
    return true;
  }
  // Prefix for Gemini contents. Each text is escaped as data in its own role.
  bool serialize(char *dst,size_t cap) const {
    size_t pos=0;
    auto put=[&](const char *s){
      size_t n=strlen(s);
      if(pos+n>=cap)return false;
      memcpy(dst+pos,s,n);pos+=n;
      return true;
    };
    auto part=[&](const char *role,const char *value){
      if(!put("{\"role\":\"")||!put(role)||!put("\",\"parts\":[{\"text\":\""))return false;
      if(cap-pos<strlen(value)*2+8)return false;
      pos+=jsonEscape(value,dst+pos,cap-pos);
      return put("\"}]},");
    };
    if(!dst||!cap)return false;
    for(unsigned i=0;i<count;i++){
      if(!part("user",turns[i].question)||!part("model",turns[i].answer))return false;
    }
    dst[pos]=0;return true;
  }
};
}
