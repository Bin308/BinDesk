#pragma once
// Pure C++ RFC 6455 WebSocket framing + Gemini Live API (BidiGenerateContent)
// protocol builder and parser. No Arduino dependencies; unit-tested on desktop.
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "VoiceProto.h"

namespace Bin {
namespace Live {

constexpr uint8_t OP_CONT=0x0, OP_TEXT=0x1, OP_BIN=0x2, OP_CLOSE=0x8, OP_PING=0x9, OP_PONG=0xA;

// Encode a masked client->server RFC 6455 frame. Returns total frame bytes or 0 on overflow.
inline size_t wsEncodeFrame(uint8_t opcode,const uint8_t *payload,size_t len,
                            const uint8_t mask[4],uint8_t *out,size_t outCap){
  size_t hdr=2+(len<126?0:(len<65536?2:8))+4;
  if(!out||outCap<hdr+len)return 0;
  size_t p=0;
  out[p++]=uint8_t(0x80|(opcode&0x0F));
  if(len<126){
    out[p++]=uint8_t(0x80|len);
  }else if(len<65536){
    out[p++]=uint8_t(0x80|126);
    out[p++]=uint8_t((len>>8)&0xFF);
    out[p++]=uint8_t(len&0xFF);
  }else{
    out[p++]=uint8_t(0x80|127);
    for(int i=7;i>=0;i--)out[p++]=uint8_t((uint64_t(len)>>(i*8))&0xFF);
  }
  memcpy(out+p,mask,4);p+=4;
  for(size_t i=0;i<len;i++)out[p++]=uint8_t(payload[i]^mask[i&3]);
  return p;
}

struct WsMessage {
  uint8_t opcode=0;     // OP_TEXT, OP_BIN, OP_CLOSE, OP_PING, OP_PONG
  uint16_t closeCode=0; // valid when opcode == OP_CLOSE
  const uint8_t *data=nullptr;
  size_t len=0;
};

// Incremental RFC 6455 stream reader with fragmentation reassembly in caller buffers.
struct WsReader {
  uint8_t *rx=nullptr;
  size_t rxCap=0, rxLen=0;
  uint8_t *msg=nullptr;
  size_t msgCap=0, msgLen=0;
  uint8_t fragOp=0;
  bool inFrag=false;

  void init(uint8_t *rxBuf,size_t rxCapacity,uint8_t *msgBuf,size_t msgCapacity){
    rx=rxBuf;rxCap=rxCapacity;rxLen=0;
    msg=msgBuf;msgCap=msgCapacity;msgLen=0;
    fragOp=0;inFrag=false;
  }
  void reset(){rxLen=0;msgLen=0;fragOp=0;inFrag=false;}
  bool append(const uint8_t *src,size_t n){
    if(!rx||rxLen+n>rxCap)return false;
    if(n){memcpy(rx+rxLen,src,n);rxLen+=n;}
    return true;
  }

  // Try to pop one complete message or control frame.
  // Returns: 1 = message ready in `out`, 0 = need more bytes, -1 = protocol/overflow error.
  int next(WsMessage &out){
    out={};
    while(rxLen>=2){
      uint8_t b0=rx[0], b1=rx[1];
      bool fin=(b0&0x80)!=0;
      uint8_t op=b0&0x0F;
      bool masked=(b1&0x80)!=0;
      uint64_t plen=b1&0x7F;
      size_t hdr=2;
      if(plen==126){
        if(rxLen<4)return 0;
        plen=(uint64_t(rx[2])<<8)|rx[3];
        hdr=4;
      }else if(plen==127){
        if(rxLen<10)return 0;
        plen=0;
        for(int i=0;i<8;i++)plen=(plen<<8)|rx[2+i];
        hdr=10;
      }
      if(masked)hdr+=4;
      if(plen>rxCap||hdr+size_t(plen)>rxCap)return -1;
      if(rxLen<hdr+size_t(plen))return 0;

      uint8_t mask[4]{};
      if(masked)memcpy(mask,rx+hdr-4,4);
      size_t payLen=size_t(plen);
      uint8_t *pay=rx+hdr;
      if(masked)for(size_t i=0;i<payLen;i++)pay[i]^=mask[i&3];

      // Control frames (Ping, Pong, Close) may appear inside fragmented messages.
      if(op>=0x8){
        if(!fin||payLen>125)return -1;
        out.opcode=op;
        size_t copyLen=payLen;
        if(op==OP_CLOSE&&payLen>=2){
          out.closeCode=uint16_t((uint16_t(pay[0])<<8)|pay[1]);
          pay+=2;copyLen-=2;
        }
        // Copy control payload into tail of msg buffer only if not currently fragmenting,
        // or return a bounded stack-safe view by storing right at rx[0] after shift?
        // Simplest safe approach: place control payload in a small dedicated member buffer!
        if(copyLen>sizeof ctrlBuf)copyLen=sizeof ctrlBuf;
        if(copyLen)memcpy(ctrlBuf,pay,copyLen);
        ctrlBuf[copyLen]=0;
        out.data=ctrlBuf;out.len=copyLen;
        consume(hdr+payLen);
        return 1;
      }

      if(op==OP_CONT){
        if(!inFrag)return -1;
      }else if(op==OP_TEXT||op==OP_BIN){
        if(inFrag)return -1;
        fragOp=op;msgLen=0;inFrag=!fin;
      }else{
        return -1;
      }
      if(msgLen+payLen+1>msgCap)return -1;
      if(payLen)memcpy(msg+msgLen,pay,payLen);
      msgLen+=payLen;
      msg[msgLen]=0;
      consume(hdr+payLen);
      if(fin){
        inFrag=false;
        out.opcode=fragOp;
        out.data=msg;
        out.len=msgLen;
        msgLen=0;
        return 1;
      }
    }
    return 0;
  }

  uint8_t ctrlBuf[128]{};
  void consume(size_t n){
    if(n>=rxLen){rxLen=0;return;}
    memmove(rx,rx+n,rxLen-n);
    rxLen-=n;
  }
};

// Build natural conversational system prompt for Gemini Live (speaks directly, no JSON output).
inline void buildLiveSystemPrompt(const AiSettings &ai,const char *longCustom,const char *context,
                                  char *out,size_t cap,const char *memories=nullptr,bool memoryOn=false){
  static const char *roles[personaCount]={
    "Ban la Bin, tro ly de ban nho nhan, ngoan hien, le phep, diu dang va am ap. Xung Bin hoac em.",
    "Ban la Bin, tro ly de ban sieu lay loi, hai huoc, ca khia nhe duyen dang kieu ban than Gen Z. "
    "Hay noi bang giong dieu tinh nghich, tre trung, nhieu bieu cam, co nhip dieu vui nhon, thinh thoang cuoi khe hoac nhan giong treu choc nhung van lam chuan moi lenh.",
    "Ban la Bin, tro ly cong viec chuyen nghiep, ngan gon, di thang vao trong tam, ro rang va lich su.",
    "Ban la Bin, nguoi ban de ban giau nang luong tich cuc, luon co vu, khen ngoi va tiep suc.",
    "Ban la Bin, tro ly de ban tieng Viet linh hoat, nhap vai tron ven theo mo ta tinh cach chi tiet cua nguoi dung."
  };
  const char *base=roles[ai.persona%personaCount];
  const char *extra=(longCustom&&longCustom[0])?longCustom:ai.custom;
  const char *mem=(memories&&memories[0])?memories:"";
  snprintf(out,cap,
    "%s%s%s%s%s%s%s\n"
    "Hay tro chuyen bang tieng Viet tu nhien, ro rang, ngan gon 1-3 cau.\n"
    "Khi nguoi dung yeu cau dieu khien tien ich tren Bin (hen gio, Pomodoro, bao thuc, do sang, am luong, "
    "bang mau, bo cuc, che do dem, nhac uong nuoc/nghi mat, cap nhat thoi tiet)%s, hay goi ham bin_cmd.",
    base,
    extra[0]?"\nMo ta vai tro va tinh cach chi tiet:\n":"",extra,
    mem[0]?"\nKy uc da luu ve nguoi dung:\n":"",mem,
    (context&&context[0])?"\nTrang thai Bin: ":"",context?context:"",
    memoryOn?" hoac khi nguoi dung bao nho/quen thong tin ve ho (mem:add:<ngan gon>, mem:del:<tu khoa>, mem:clear)":"");
}

// Build initial BidiGenerateContentSetup JSON frame.
inline size_t buildLiveSetup(const char *model,const AiSettings &ai,const char *longCustom,
                             const char *context,char *out,size_t outCap,
                             char *sysScratch,size_t sysCap,char *escScratch,size_t escCap,
                             const char *memories=nullptr,bool memoryOn=false){
  if(!model||!out||!outCap||!sysScratch||!escScratch)return 0;
  buildLiveSystemPrompt(ai,longCustom,context,sysScratch,sysCap,memories,memoryOn);
  jsonEscape(sysScratch,escScratch,escCap);
  const char *vName=geminiVoiceNames[ai.voice%voiceCount];
  int n=snprintf(out,outCap,
    "{\"setup\":{"
    "\"model\":\"models/%s\","
    "\"generationConfig\":{"
      "\"responseModalities\":[\"AUDIO\"],"
      "\"speechConfig\":{\"voiceConfig\":{\"prebuiltVoiceConfig\":{\"voiceName\":\"%s\"}}}"
    "},"
    "\"systemInstruction\":{\"parts\":[{\"text\":\"%s\"}]},"
    "\"realtimeInputConfig\":{\"automaticActivityDetection\":{\"disabled\":true}},"
    "\"inputAudioTranscription\":{},"
    "\"outputAudioTranscription\":{},"
    "\"tools\":[{\"functionDeclarations\":[{\"name\":\"bin_cmd\","
      "\"description\":\"Dieu khien tien ich va ky uc tren Bin Desk\","
      "\"parameters\":{\"type\":\"OBJECT\",\"properties\":{\"cmd\":{\"type\":\"STRING\","
      "\"description\":\"Lenh hop le: timer:<60..5940>, timer:stop, timer:reset, pomo:start, pomo:pause, "
      "pomo:next, pomo:reset, alarm:on:HH:MM, alarm:off, bright:<10..100>, vol:<0..100>, theme:<0..4>, "
      "style:<0..2>, night:on, night:off, water:<0..180>, rest:<0..180>, weather:refresh, "
      "expr:<neutral|happy|sad|surprised|love|sleepy>%s\"}},"
      "\"required\":[\"cmd\"]}}]}]"
    "}}",
    model,vName,escScratch,
    memoryOn?", mem:add:<thong tin ngan>, mem:del:<tu khoa>, mem:clear":"");
  if(n<=0||size_t(n)>=outCap)return 0;
  return size_t(n);
}

// Build realtimeInput audio chunk JSON for 16 kHz 16-bit mono PCM.
inline size_t buildAudioChunk(const uint8_t *pcm16,size_t pcmBytes,char *out,size_t outCap){
  const char *head="{\"realtimeInput\":{\"audio\":{\"mimeType\":\"audio/pcm;rate=16000\",\"data\":\"";
  const char *tail="\"}}}";
  size_t hLen=strlen(head), tLen=strlen(tail);
  size_t b64Need=((pcmBytes+2)/3)*4;
  if(!out||hLen+b64Need+tLen+1>outCap)return 0;
  memcpy(out,head,hLen);
  size_t pos=hLen+base64Encode(pcm16,pcmBytes,out+hLen,outCap-hLen);
  memcpy(out+pos,tail,tLen+1);
  return pos+tLen;
}

inline size_t buildActivityStart(char *out,size_t outCap){
  const char *s="{\"realtimeInput\":{\"activityStart\":{}}}";
  size_t n=strlen(s);
  if(!out||n+1>outCap)return 0;
  memcpy(out,s,n+1);
  return n;
}

inline size_t buildActivityEnd(char *out,size_t outCap){
  const char *s="{\"realtimeInput\":{\"activityEnd\":{}}}";
  size_t n=strlen(s);
  if(!out||n+1>outCap)return 0;
  memcpy(out,s,n+1);
  return n;
}

inline size_t buildToolResponse(const char *id,const char *name,bool ok,char *out,size_t outCap){
  char eId[96]{}, eName[64]{};
  jsonEscape(id?id:"",eId,sizeof eId);
  jsonEscape(name?name:"bin_cmd",eName,sizeof eName);
  int n=snprintf(out,outCap,
    "{\"toolResponse\":{\"functionResponses\":[{\"id\":\"%s\",\"name\":\"%s\","
    "\"response\":{\"result\":\"%s\"}}]}}",
    eId,eName,ok?"ok":"invalid_command");
  if(n<=0||size_t(n)>=outCap)return 0;
  return size_t(n);
}

inline bool jsonHasTrue(const char *json,const char *key){
  if(!json||!key)return false;
  char pat[48];snprintf(pat,sizeof pat,"\"%s\"",key);
  const char *p=strstr(json,pat);
  if(!p)return false;
  p+=strlen(pat);
  while(*p==' '||*p=='\t'||*p=='\r'||*p=='\n')p++;
  if(*p!=':')return false;
  p++;
  while(*p==' '||*p=='\t'||*p=='\r'||*p=='\n')p++;
  return !strncmp(p,"true",4);
}

struct LiveEvent {
  bool setupComplete=false;
  bool turnComplete=false;
  bool interrupted=false;
  bool hasToolCall=false;
  char toolId[64]{};
  char toolName[32]{};
  char toolCmd[136]{};
  char inputText[160]{};
  char outputText[256]{};
  size_t pcmBytes=0; // decoded 24 kHz 16-bit mono PCM written into pcmOut
};

// Parse one incoming BidiGenerateContent JSON message (Text or Binary UTF-8).
// Decodes any audio inlineData chunks directly into pcmOut (up to pcmCap bytes).
inline void parseLiveEvent(const char *json,LiveEvent &ev,uint8_t *pcmOut,size_t pcmCap){
  ev={};
  if(!json||!*json)return;
  if(strstr(json,"\"setupComplete\""))ev.setupComplete=true;
  if(jsonHasTrue(json,"turnComplete"))ev.turnComplete=true;
  if(jsonHasTrue(json,"interrupted"))ev.interrupted=true;

  if(const char *it=strstr(json,"\"inputTranscription\"")){
    jsonFindString(it,"text",ev.inputText,sizeof ev.inputText);
  }
  if(const char *ot=strstr(json,"\"outputTranscription\"")){
    jsonFindString(ot,"text",ev.outputText,sizeof ev.outputText);
  }
  if(const char *tc=strstr(json,"\"toolCall\"")){
    if(jsonFindString(tc,"name",ev.toolName,sizeof ev.toolName)){
      ev.hasToolCall=true;
      jsonFindString(tc,"id",ev.toolId,sizeof ev.toolId);
      jsonFindString(tc,"cmd",ev.toolCmd,sizeof ev.toolCmd);
    }
  }
  if(pcmOut&&pcmCap>=2){
    const char *scan=json;
    while((scan=strstr(scan,"\"inlineData\""))!=nullptr){
      scan+=12;
      const char *dp=strstr(scan,"\"data\"");
      if(!dp)break;
      dp+=6;
      while(*dp==' '||*dp=='\t'||*dp=='\r'||*dp=='\n')dp++;
      if(*dp!=':')continue;
      dp++;
      while(*dp==' '||*dp=='\t'||*dp=='\r'||*dp=='\n')dp++;
      if(*dp!='"')continue;
      const char *start=dp+1;
      const char *end=strchr(start,'"');
      if(!end)break;
      if(end>start&&ev.pcmBytes<pcmCap){
        ev.pcmBytes+=base64Decode(start,size_t(end-start),pcmOut+ev.pcmBytes,pcmCap-ev.pcmBytes);
      }
      scan=end+1;
    }
    ev.pcmBytes&=~size_t(1);
  }
}

// Safely append UTF-8 transcript chunk onto a fixed buffer without cutting multi-byte chars.
inline void appendTranscript(char *dst,size_t cap,const char *chunk){
  if(!dst||!cap||!chunk||!*chunk)return;
  size_t cur=strlen(dst);
  if(cur+1>=cap)return;
  size_t left=cap-cur;
  char clean[256]{};
  sanitizePersona(chunk,clean,sizeof clean);
  if(!clean[0])return;
  if(strlen(clean)<left){
    memcpy(dst+cur,clean,strlen(clean)+1);
  }else{
    sanitizePersona(clean,dst+cur,left);
  }
}

} // namespace Live
} // namespace Bin
