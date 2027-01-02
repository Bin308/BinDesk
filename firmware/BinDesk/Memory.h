#pragma once
// Long-term user memory store (persisted in SPIFFS /memory.txt), AI privacy/mic
// preferences, time-of-day proactive greetings, and contextual expression inference.
// Pure C++ without Arduino dependencies; unit-tested on desktop.
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "Face.h"
#include "Settings.h"
#include "VoiceProto.h"

namespace Bin {

struct AiPrefs {
  uint8_t version=1;
  uint8_t memoryOn=1; // 1 = allow AI to save long-term memories when permitted
  uint8_t micSens=1;  // 0 = low (noisy room), 1 = medium (default), 2 = high (soft/far voice)
  uint8_t micMute=0;  // 1 = privacy mute (never opens microphone)
  uint8_t greetOn=1;  // 1 = proactive greeting by time of day on Home
};

inline void clampAiPrefs(AiPrefs &p){
  p.version=1;
  p.memoryOn=p.memoryOn?1:0;
  if(p.micSens>2)p.micSens=1;
  p.micMute=p.micMute?1:0;
  p.greetOn=p.greetOn?1:0;
}

// Partial PATCH with 4 tab-separated fields: memoryOn, micSens, micMute, greetOn.
inline bool patchAiPrefs(char *s,AiPrefs &out){
  char *f[4];auto next=out;
  if(!splitSettings(s,f,4))return false;
  if(!readSetting(f[0],next.memoryOn,0,1)||
     !readSetting(f[1],next.micSens,0,2)||
     !readSetting(f[2],next.micMute,0,1)||
     !readSetting(f[3],next.greetOn,0,1))return false;
  out=next;
  return true;
}

struct MemoryStore {
  static constexpr int maxItems=32;
  static constexpr size_t maxItemBytes=120;
  static constexpr size_t maxTotalBytes=4096;
  char items[maxItems][maxItemBytes+1]{};
  int count=0;

  void clear(){
    memset(items,0,sizeof items);
    count=0;
  }

  static size_t cleanLine(const char *src,char *dst,size_t cap){
    if(!dst||!cap)return 0;
    dst[0]=0;
    if(!src)return 0;
    while(*src==' '||*src=='\t'||*src=='-'||*src=='*')++src;
    char tmp[maxItemBytes+1]{};
    size_t n=sanitizePersona(src,tmp,sizeof tmp);
    for(size_t i=0;i<n;i++)if(tmp[i]=='\n'||tmp[i]=='\t')tmp[i]=' ';
    while(n>0&&tmp[n-1]==' ')tmp[--n]=0;
    if(!n)return 0;
    size_t take=n<cap-1?n:cap-1;
    memcpy(dst,tmp,take);dst[take]=0;
    // Trim incomplete trailing UTF-8 sequence if truncated.
    if(take>0&&(uint8_t(dst[take-1])&0x80)){
      size_t start=take-1;
      while(start>0&&(uint8_t(dst[start])&0xC0)==0x80)start--;
      unsigned char lead=uint8_t(dst[start]);
      size_t need=(lead&0xE0)==0xC0?2:(lead&0xF0)==0xE0?3:(lead&0xF8)==0xF0?4:1;
      if((lead&0xC0)==0x80||take-start<need){take=start;dst[take]=0;}
    }
    return take;
  }

  static bool ciContains(const char *hay,const char *needle){
    if(!hay||!needle||!*needle)return false;
    auto low=[](unsigned char c)->unsigned char{return (c>='A'&&c<='Z')?unsigned char(c+32):c;};
    size_t nlen=strlen(needle);
    for(const char *p=hay;*p;++p){
      size_t i=0;
      while(i<nlen&&p[i]&&low(uint8_t(p[i]))==low(uint8_t(needle[i])))i++;
      if(i==nlen)return true;
    }
    return false;
  }

  bool add(const char *raw){
    char line[maxItemBytes+1]{};
    if(!cleanLine(raw,line,sizeof line))return false;
    for(int i=0;i<count;i++){
      if(!strcmp(items[i],line))return false;
    }
    if(count==maxItems){
      memmove(items,items+1,(maxItems-1)*sizeof(items[0]));
      --count;
    }
    memcpy(items[count++],line,sizeof line);
    return true;
  }

  bool removeIndex(int idx){
    if(idx<0||idx>=count)return false;
    for(int i=idx;i+1<count;i++)memcpy(items[i],items[i+1],sizeof items[0]);
    memset(items[--count],0,sizeof items[0]);
    return true;
  }

  int removeMatching(const char *keyword){
    char key[maxItemBytes+1]{};
    if(!cleanLine(keyword,key,sizeof key))return 0;
    int removed=0;
    for(int i=0;i<count;){
      if(ciContains(items[i],key)){removeIndex(i);++removed;}
      else ++i;
    }
    return removed;
  }

  void load(const char *text){
    clear();
    if(!text||!*text)return;
    const char *p=text;
    while(*p&&count<maxItems){
      const char *nl=strchr(p,'\n');
      size_t len=nl?size_t(nl-p):strlen(p);
      char buf[maxItemBytes+1]{};
      size_t take=len<maxItemBytes?len:maxItemBytes;
      memcpy(buf,p,take);buf[take]=0;
      add(buf);
      if(!nl)break;
      p=nl+1;
    }
  }

  size_t serialize(char *dst,size_t cap) const {
    if(!dst||!cap)return 0;
    size_t pos=0;
    for(int i=0;i<count;i++){
      size_t n=strlen(items[i]);
      if(pos+n+(i?1:0)+1>cap)break;
      if(i)dst[pos++]='\n';
      memcpy(dst+pos,items[i],n);
      pos+=n;
    }
    dst[pos]=0;
    return pos;
  }

  size_t formatPrompt(char *dst,size_t cap) const {
    if(!dst||!cap)return 0;
    size_t pos=0;
    for(int i=0;i<count;i++){
      int n=snprintf(dst+pos,cap-pos,"- %s\n",items[i]);
      if(n<=0||size_t(n)>=cap-pos)break;
      pos+=size_t(n);
    }
    dst[pos]=0;
    return pos;
  }
};

// Returns 0..4 time slot: Morning (5-10), Noon (11-13), Afternoon (14-17), Evening (18-21), Night (22-4).
inline int greetingSlot(int hour){
  if(hour<0||hour>23)return -1;
  if(hour>=5&&hour<=10)return 0;
  if(hour<=13)return 1;
  if(hour<=17)return 2;
  if(hour<=21)return 3;
  return 4;
}

inline Expr greetingFor(int hour,uint8_t persona,char *out,size_t cap){
  if(!out||!cap)return Expr::Neutral;
  out[0]=0;
  int slot=greetingSlot(hour);
  if(slot<0)return Expr::Neutral;
  static const char *ngoan[5]={
    "Chào buổi sáng! Chúc bạn ngày mới vui vẻ",
    "Trưa rồi, nhớ ăn uống nghỉ ngơi nhé!",
    "Buổi chiều làm việc thật hiệu quả nhé!",
    "Chào buổi tối! Hôm nay của bạn thế nào?",
    "Khuya rồi, bạn nhớ đi ngủ sớm nhé!"
  };
  static const char *lay[5]={
    "Sáng rồi sếp ơi, dậy cày hay ngủ nướng đây?",
    "Trưa rồi sếp, nạp năng lượng kẻo tụt pin!",
    "Chiều rồi, tỉnh táo lên sếp đừng ngủ gật nhé!",
    "Tối rồi sếp, chill thôi đừng ôm việc nữa!",
    "Khuya rồi đấy sếp, đi ngủ đi kẻo mắt gấu trúc!"
  };
  static const char *gon[5]={
    "Chào buổi sáng. Sẵn sàng cho lịch hôm nay.",
    "Đã đến giờ nghỉ trưa.",
    "Chào buổi chiều. Chúc bạn tập trung tốt.",
    "Chào buổi tối. Nhớ tổng kết việc trong ngày.",
    "Đã khuya. Nên nghỉ ngơi để giữ sức khỏe."
  };
  static const char *dongvien[5]={
    "Chào buổi sáng! Hôm nay chắc chắn sẽ thật tuyệt!",
    "Nghỉ trưa nạp năng lượng cho buổi chiều bứt phá!",
    "Buổi chiều tràn đầy năng lượng, cố lên bạn nhé!",
    "Bạn đã cố gắng cả ngày rồi, tối nay thư giãn nhé!",
    "Nghỉ ngơi thật ngon để mai tiếp tục tỏa sáng nhé!"
  };
  const char *const *tbl=(persona==1)?lay:(persona==2)?gon:(persona==3)?dongvien:ngoan;
  snprintf(out,cap,"%s",tbl[slot]);
  return slot==4?Expr::Sleepy:(slot==0||slot==3)?Expr::Happy:Expr::Love;
}

// Infer a lively Bin expression from Vietnamese reply text (used during live streaming subtitles).
inline Expr inferExpr(const char *reply,Expr fallback=Expr::Happy){
  if(!reply||!*reply)return fallback;
  auto has=[&](const char *k){return MemoryStore::ciContains(reply,k);};
  if(has("xin lỗi")||has("buồn")||has("tiếc quá")||has("rất tiếc")||has("đáng tiếc")||has("mệt mỏi"))
    return Expr::Sad;
  if(has("ngủ ngon")||has("đi ngủ")||has("buồn ngủ")||has("khuya rồi"))
    return Expr::Sleepy;
  if(has("trời ơi")||has("bất ngờ")||has("thật luôn")||has("wao")||has("wow"))
    return Expr::Surprised;
  if(has("yêu")||has("thương")||has("cảm ơn")||has("dễ thương")||has("tuyệt vời")||has("nhớ bạn"))
    return Expr::Love;
  if(has("haha")||has("hihi")||has("hehe")||has("xong rồi")||has("ok luôn")||has("chào"))
    return Expr::Happy;
  return fallback;
}

} // namespace Bin
