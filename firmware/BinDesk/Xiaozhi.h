#pragma once
// Pure C++ Xiaozhi Cloud (api.tenclass.net / xiaozhi-esp32-server) OTA activation,
// WebSocket JSON control, BinaryProtocol v1/v2/v3 Opus framing, emotion mapping,
// and MCP JSON-RPC 2.0 desk command handler. No Arduino dependencies.
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "Face.h"
#include "VoiceProto.h"

namespace Bin {
namespace Xiaozhi {

constexpr const char *defaultOtaUrl="https://api.tenclass.net/xiaozhi/ota/";

inline void formatMac(uint64_t efuseMac,char out[18]){
  snprintf(out,18,"%02x:%02x:%02x:%02x:%02x:%02x",
    unsigned(efuseMac&0xFF),unsigned((efuseMac>>8)&0xFF),unsigned((efuseMac>>16)&0xFF),
    unsigned((efuseMac>>24)&0xFF),unsigned((efuseMac>>32)&0xFF),unsigned((efuseMac>>40)&0xFF));
}

// Deterministic RFC 4122 v4-formatted UUID derived from chip eFuse MAC so Xiaozhi
// binding stays permanently paired across reboots and OTA updates.
inline void formatUuid(uint64_t efuseMac,char out[37]){
  uint32_t a=uint32_t(efuseMac&0xFFFFFFFFu)^0x42696E44u;
  uint32_t b=uint32_t((efuseMac>>16)&0xFFFFFFFFu)^0x65736B32u;
  uint32_t c=a*2654435761u^0xA5A55A5Au;
  uint32_t d=b*2246822519u^0x3C6EF372u;
  snprintf(out,37,"%08x-%04x-4%03x-%04x-%04x%08x",
    unsigned(a),unsigned((b>>16)&0xFFFFu),unsigned(b&0x0FFFu),
    unsigned(0x8000u|(c&0x3FFFu)),unsigned((c>>16)&0xFFFFu),unsigned(d));
}

inline bool parseWsUrl(const char *url,bool &useTls,char *host,size_t hostCap,int &port,char *path,size_t pathCap){
  if(!url||!host||!hostCap||!path||!pathCap)return false;
  const char *p=nullptr;
  if(!strncmp(url,"wss://",6)){useTls=true;port=443;p=url+6;}
  else if(!strncmp(url,"ws://",5)){useTls=false;port=80;p=url+5;}
  else return false;
  const char *slash=strchr(p,'/');
  const char *hostEnd=slash?slash:p+strlen(p);
  const char *colon=nullptr;
  for(const char *q=p;q<hostEnd;++q)if(*q==':'){colon=q;break;}
  const char *nameEnd=colon?colon:hostEnd;
  size_t hlen=size_t(nameEnd-p);
  if(!hlen||hlen>=hostCap)return false;
  memcpy(host,p,hlen);host[hlen]=0;
  if(colon){
    int pt=atoi(colon+1);
    if(pt<=0||pt>65535)return false;
    port=pt;
  }
  if(slash){
    size_t plen=strlen(slash);
    if(plen>=pathCap)return false;
    memcpy(path,slash,plen+1);
  }else{
    if(pathCap<2)return false;
    path[0]='/';path[1]=0;
  }
  return true;
}

inline bool jsonFindInt(const char *json,const char *key,int &out){
  if(!json||!key)return false;
  char pat[48];snprintf(pat,sizeof pat,"\"%s\"",key);
  const char *p=strstr(json,pat);
  if(!p)return false;
  p+=strlen(pat);
  while(*p==' '||*p=='\t'||*p=='\r'||*p=='\n')p++;
  if(*p!=':')return false;
  p++;
  while(*p==' '||*p=='\t'||*p=='\r'||*p=='\n')p++;
  if(*p!='-'&&(*p<'0'||*p>'9'))return false;
  out=atoi(p);
  return true;
}

struct OtaInfo {
  bool hasActivation=false;
  char code[16]{};
  char message[128]{};
  bool hasWebsocket=false;
  char wsUrl[160]{};
  char wsToken[160]{};
  int wsVersion=1;
};

inline bool parseOtaReply(const char *json,OtaInfo &out){
  out={};
  if(!json||!*json)return false;
  if(const char *act=strstr(json,"\"activation\"")){
    if(jsonFindString(act,"code",out.code,sizeof out.code)&&out.code[0]){
      out.hasActivation=true;
      jsonFindString(act,"message",out.message,sizeof out.message);
    }
  }
  if(const char *ws=strstr(json,"\"websocket\"")){
    if(jsonFindString(ws,"url",out.wsUrl,sizeof out.wsUrl)&&out.wsUrl[0]){
      out.hasWebsocket=true;
      jsonFindString(ws,"token",out.wsToken,sizeof out.wsToken);
      int ver=1;
      if(jsonFindInt(ws,"version",ver)&&ver>=1&&ver<=3)out.wsVersion=ver;
    }
  }
  return out.hasActivation||out.hasWebsocket;
}

inline size_t buildOtaBody(const char *mac,const char *uuid,const char *ssid,const char *ver,char *out,size_t cap){
  char eSsid[96]{};
  jsonEscape(ssid?ssid:"",eSsid,sizeof eSsid);
  int n=snprintf(out,cap,
    "{\"version\":2,\"language\":\"vi-VN\",\"mac_address\":\"%s\",\"uuid\":\"%s\","
    "\"chip_model_name\":\"esp32s3\","
    "\"application\":{\"name\":\"BinDesk\",\"version\":\"%s\"},"
    "\"board\":{\"type\":\"ES3C40P\",\"name\":\"BinDesk-ES3C40P\",\"ssid\":\"%s\"},"
    "\"protocol\":{\"features\":{\"mcp\":true,\"aec\":false}}}",
    mac?mac:"",uuid?uuid:"",ver?ver:"2.4.0",eSsid);
  if(n<=0||size_t(n)>=cap)return 0;
  return size_t(n);
}

inline size_t buildHello(int version,char *out,size_t cap){
  int n=snprintf(out,cap,
    "{\"type\":\"hello\",\"version\":%d,\"transport\":\"websocket\","
    "\"features\":{\"mcp\":true,\"aec\":false},"
    "\"audio_params\":{\"format\":\"opus\",\"sample_rate\":16000,\"channels\":1,\"frame_duration\":60}}",
    version>=1&&version<=3?version:1);
  if(n<=0||size_t(n)>=cap)return 0;
  return size_t(n);
}

inline size_t buildListenStart(const char *sessionId,const char *mode,char *out,size_t cap){
  int n=snprintf(out,cap,
    "{\"session_id\":\"%s\",\"type\":\"listen\",\"state\":\"start\",\"mode\":\"%s\"}",
    sessionId?sessionId:"",mode?mode:"manual");
  if(n<=0||size_t(n)>=cap)return 0;
  return size_t(n);
}

inline size_t buildListenStop(const char *sessionId,char *out,size_t cap){
  int n=snprintf(out,cap,
    "{\"session_id\":\"%s\",\"type\":\"listen\",\"state\":\"stop\"}",
    sessionId?sessionId:"");
  if(n<=0||size_t(n)>=cap)return 0;
  return size_t(n);
}

inline size_t buildAbort(const char *sessionId,char *out,size_t cap){
  int n=snprintf(out,cap,
    "{\"session_id\":\"%s\",\"type\":\"abort\",\"reason\":\"wake_word_detected\"}",
    sessionId?sessionId:"");
  if(n<=0||size_t(n)>=cap)return 0;
  return size_t(n);
}

// Pack Opus bytes for Xiaozhi BinaryProtocol v1 (raw), v2 (16-byte header), or v3 (4-byte header).
inline size_t packAudioFrame(int version,const uint8_t *opus,size_t opusLen,uint8_t *out,size_t outCap){
  if(!opus||!opusLen||!out)return 0;
  if(version==2){
    if(outCap<16+opusLen)return 0;
    memset(out,0,16);
    out[0]=0;out[1]=2;
    out[12]=uint8_t((opusLen>>24)&0xFF);out[13]=uint8_t((opusLen>>16)&0xFF);
    out[14]=uint8_t((opusLen>>8)&0xFF);out[15]=uint8_t(opusLen&0xFF);
    memcpy(out+16,opus,opusLen);
    return 16+opusLen;
  }
  if(version==3){
    if(outCap<4+opusLen)return 0;
    out[0]=0;out[1]=0;
    out[2]=uint8_t((opusLen>>8)&0xFF);out[3]=uint8_t(opusLen&0xFF);
    memcpy(out+4,opus,opusLen);
    return 4+opusLen;
  }
  if(outCap<opusLen)return 0;
  memcpy(out,opus,opusLen);
  return opusLen;
}

// Unpack incoming binary WS frame into raw Opus slice pointer + length.
inline bool unpackAudioFrame(int version,const uint8_t *frame,size_t frameLen,
                             const uint8_t *&opusOut,size_t &opusLen){
  opusOut=nullptr;opusLen=0;
  if(!frame||!frameLen)return false;
  if(version==2){
    if(frameLen<16)return false;
    uint32_t plen=(uint32_t(frame[12])<<24)|(uint32_t(frame[13])<<16)|(uint32_t(frame[14])<<8)|frame[15];
    if(plen==0||plen>frameLen-16)return false;
    opusOut=frame+16;opusLen=size_t(plen);return true;
  }
  if(version==3){
    if(frameLen<4)return false;
    uint16_t plen=uint16_t((uint16_t(frame[2])<<8)|frame[3]);
    if(plen==0||plen>frameLen-4)return false;
    opusOut=frame+4;opusLen=size_t(plen);return true;
  }
  opusOut=frame;opusLen=frameLen;return true;
}

inline Expr mapEmotion(const char *s){
  if(!s||!*s)return Expr::Happy;
  if(!strcmp(s,"neutral")||!strcmp(s,"relaxed")||!strcmp(s,"cool"))return Expr::Neutral;
  if(!strcmp(s,"happy")||!strcmp(s,"laughing")||!strcmp(s,"funny")||!strcmp(s,"delicious")||!strcmp(s,"winking"))return Expr::Happy;
  if(!strcmp(s,"loving")||!strcmp(s,"kissy")||!strcmp(s,"confident")||!strcmp(s,"embarrassed"))return Expr::Love;
  if(!strcmp(s,"sad")||!strcmp(s,"crying")||!strcmp(s,"angry")||!strcmp(s,"silly"))return Expr::Sad;
  if(!strcmp(s,"surprised")||!strcmp(s,"shocked")||!strcmp(s,"confused"))return Expr::Surprised;
  if(!strcmp(s,"sleepy"))return Expr::Sleepy;
  if(!strcmp(s,"thinking"))return Expr::Thinking;
  return Expr::Happy;
}

enum class MsgType : uint8_t { Unknown, Hello, Stt, Llm, Tts, Mcp };

struct ServerMsg {
  MsgType type=MsgType::Unknown;
  char sessionId[64]{};
  int sampleRate=24000;
  char state[24]{};
  char text[256]{};
  char emotion[24]{};
  // MCP JSON-RPC 2.0 fields
  int mcpId=0;
  bool mcpHasId=false;
  char mcpMethod[32]{};
  char mcpTool[48]{};
  char mcpCmd[136]{};
};

inline void parseServerMsg(const char *json,ServerMsg &m){
  m={};
  if(!json||!*json)return;
  char t[24]{};
  if(!jsonFindString(json,"type",t,sizeof t))return;
  jsonFindString(json,"session_id",m.sessionId,sizeof m.sessionId);
  if(!strcmp(t,"hello")){
    m.type=MsgType::Hello;
    int sr=24000;
    if(const char *ap=strstr(json,"\"audio_params\"")){
      if(jsonFindInt(ap,"sample_rate",sr)&&(sr==8000||sr==12000||sr==16000||sr==24000||sr==48000))
        m.sampleRate=sr;
    }
  }else if(!strcmp(t,"stt")){
    m.type=MsgType::Stt;
    jsonFindString(json,"text",m.text,sizeof m.text);
  }else if(!strcmp(t,"llm")){
    m.type=MsgType::Llm;
    jsonFindString(json,"emotion",m.emotion,sizeof m.emotion);
    jsonFindString(json,"text",m.text,sizeof m.text);
  }else if(!strcmp(t,"tts")){
    m.type=MsgType::Tts;
    jsonFindString(json,"state",m.state,sizeof m.state);
    jsonFindString(json,"text",m.text,sizeof m.text);
  }else if(!strcmp(t,"mcp")){
    m.type=MsgType::Mcp;
    const char *pl=strstr(json,"\"payload\"");
    if(!pl)pl=json;
    m.mcpHasId=jsonFindInt(pl,"id",m.mcpId);
    jsonFindString(pl,"method",m.mcpMethod,sizeof m.mcpMethod);
    if(!strcmp(m.mcpMethod,"tools/call")){
      if(const char *pa=strstr(pl,"\"params\"")){
        jsonFindString(pa,"name",m.mcpTool,sizeof m.mcpTool);
        jsonFindString(pa,"cmd",m.mcpCmd,sizeof m.mcpCmd);
      }
    }
  }
}

inline size_t buildMcpReply(const char *sessionId,const ServerMsg &m,bool cmdOk,bool memoryOn,char *out,size_t cap){
  if(!m.mcpHasId||!out||!cap)return 0;
  int n=0;
  if(!strcmp(m.mcpMethod,"initialize")){
    n=snprintf(out,cap,
      "{\"session_id\":\"%s\",\"type\":\"mcp\",\"payload\":{"
      "\"jsonrpc\":\"2.0\",\"id\":%d,\"result\":{"
      "\"protocolVersion\":\"2024-11-05\","
      "\"capabilities\":{\"tools\":{}},"
      "\"serverInfo\":{\"name\":\"BinDesk\",\"version\":\"2.4.0\"}}}}",
      sessionId?sessionId:"",m.mcpId);
  }else if(!strcmp(m.mcpMethod,"tools/list")){
    n=snprintf(out,cap,
      "{\"session_id\":\"%s\",\"type\":\"mcp\",\"payload\":{"
      "\"jsonrpc\":\"2.0\",\"id\":%d,\"result\":{\"tools\":[{"
      "\"name\":\"self.bin.command\","
      "\"description\":\"Dieu khien tien ich Bin Desk (hen gio, Pomodoro, bao thuc, do sang, am luong, giao dien, che do dem, nhac uong nuoc/nghi mat, thoi tiet%s)\","
      "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"cmd\":{\"type\":\"string\","
      "\"description\":\"timer:<60..5940>, timer:stop, timer:reset, pomo:start, pomo:pause, pomo:next, pomo:reset, "
      "alarm:on:HH:MM, alarm:off, bright:<10..100>, vol:<0..100>, theme:<0..4>, style:<0..2>, night:on, night:off, "
      "water:<0..180>, rest:<0..180>, weather:refresh%s\"}},\"required\":[\"cmd\"]}}]}}}",
      sessionId?sessionId:"",m.mcpId,
      memoryOn?", ky uc":"",
      memoryOn?", mem:add:<thong tin>, mem:del:<tu khoa>, mem:clear":"");
  }else if(!strcmp(m.mcpMethod,"tools/call")){
    n=snprintf(out,cap,
      "{\"session_id\":\"%s\",\"type\":\"mcp\",\"payload\":{"
      "\"jsonrpc\":\"2.0\",\"id\":%d,\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"%s\"}],\"isError\":%s}}}",
      sessionId?sessionId:"",m.mcpId,cmdOk?"Da thuc hien lenh tren Bin Desk":"Lenh khong hop le",cmdOk?"false":"true");
  }
  if(n<=0||size_t(n)>=cap)return 0;
  return size_t(n);
}

} // namespace Xiaozhi
} // namespace Bin
