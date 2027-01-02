#pragma once
// ESP32-S3 voice assistant task: ES8311 mic capture -> HTTP/HTTPS POST /v1/voice
// -> BINV1 reply parsing -> streaming 16kHz PCM playback with live lip-sync.
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <esp_psram.h>
#include <esp_mac.h>
#include <opus.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <atomic>
#include <new>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "Sound.h"
#include "Conversation.h"
#include "Memory.h"
#include "LiveClient.h"
#include "Xiaozhi.h"
namespace Voice {
enum class State : uint8_t { Idle, Listening, Thinking, Speaking, Done, Failed, Ended };
std::atomic<State> state{State::Idle};
std::atomic<bool> stopReq{false}, cancelReq{false}, forceReq{false}, cmdPending{false};
// The UI can ring an alarm while a cancelled HTTPS request winds down.
// Publish audio ownership before checking cancellation on the worker.
std::atomic<bool> audioBusy{false};
std::atomic<int> micLevel{0}, micEnergy{0}, micFloor{0}, speakLevel{0}, recMs{0};
std::atomic<uint8_t> replyExpr{0};
char userText[257]{}, replyText[513]{}, cmdText[257]{}, error[96]{}, ttsNote[72]{}, errDetail[96]{};

struct Job {
  Bin::AiSettings ai;
  char context[192];
  char ssid[33];
  int volume=0;
  uint8_t micSens=1;
  bool memoryOn=false;
  char *history=nullptr;
  char *longPrompt=nullptr; // PSRAM copy of up to 16 KB custom persona
  char *memories=nullptr;   // PSRAM snapshot of long-term memories (up to 4 KB)
  ~Job(){free(longPrompt);free(history);free(memories);}
};

inline bool readExact(esp_http_client_handle_t c,uint8_t *dst,size_t n){
  while(n){
    if(cancelReq.load()||stopReq.load())return false;
    int got=esp_http_client_read(c,(char*)dst,int(n));
    if(got<=0)return false;
    dst+=got;n-=size_t(got);
  }
  return true;
}

inline size_t readUpTo(esp_http_client_handle_t c,char *dst,size_t cap){
  size_t used=0;
  while(used+1<cap&&!cancelReq.load()&&!stopReq.load()){
    int got=esp_http_client_read(c,dst+used,int(cap-1-used));
    if(got<=0)break;
    used+=size_t(got);
  }
  dst[used]=0;
  return used;
}

inline bool writeAll(esp_http_client_handle_t c,const char *src,size_t total){
  size_t sent=0;
  while(sent<total&&!cancelReq.load()&&!stopReq.load()){
    size_t chunk=min(size_t(4096),total-sent);
    int w=esp_http_client_write(c,src+sent,int(chunk));
    if(w<=0)return false;
    sent+=size_t(w);
  }
  return !cancelReq.load()&&!stopReq.load();
}

inline void playPcm(const int16_t *pcm,size_t totalSamples,uint32_t sampleRate,int scale){
  if(!totalSamples||scale<=0)return;
  audioBusy=true;
  if(cancelReq.load()||stopReq.load()||!Sound::active){audioBusy=false;return;}
  int16_t out16[320]{},stereo[640]{};
  uint32_t rateStep=sampleRate/50;
  size_t chunkIn=(sampleRate==16000)?320:(sampleRate==24000)?300:size_t(min(uint32_t(480),max(uint32_t(160),rateStep)));
  digitalWrite(1,LOW);delay(15);
  for(size_t off=0;off<totalSamples&&!stopReq.load()&&!cancelReq.load();off+=chunkIn){
    size_t take=min(chunkIn,totalSamples-off);
    if(sampleRate==24000&&take<3)break;
    size_t n16=Bin::resampleTo16k(pcm+off,take,sampleRate,out16,320);
    if(!n16)continue;
    int peak=0;
    for(size_t i=0;i<n16;i++){
      int16_t v=Bin::softGain(out16[i]);
      stereo[2*i]=stereo[2*i+1]=v;
      int a=abs(int(v));if(a>peak)peak=a;
    }
    speakLevel=min(100,peak/180);
    size_t written=0;
    if(i2s_channel_write(Sound::stream.txChan(),stereo,n16*4,&written,150)!=ESP_OK)break;
  }
  memset(stereo,0,sizeof stereo);
  for(int i=0;i<3;i++){size_t w=0;i2s_channel_write(Sound::stream.txChan(),stereo,sizeof stereo,&w,60);}
  delay(50);digitalWrite(1,HIGH);
  speakLevel=0;audioBusy=false;
}

inline int geminiChatIdx=0;
inline int geminiTtsIdx=0;
inline int geminiLiveIdx=0;
inline uint16_t deadChatMask=0;
inline uint16_t deadTtsMask=0;
inline uint16_t deadLiveMask=0;
inline uint32_t lastKeyHash=0;

inline uint32_t fnvHash(const char *s){
  uint32_t h=2166136261u;
  for(;*s;++s){h^=uint8_t(*s);h*=16777619u;}
  return h;
}
inline void waitAbortable(int msTotal){
  for(int w=0;w<msTotal&&!cancelReq.load()&&!stopReq.load();w+=50)delay(50);
}

inline const char *runGeminiDirect(uint8_t *&wav,size_t totalWav,const Job &job){
  uint64_t sentAt=esp_timer_get_time();
  if(!job.ai.token[0])return "Chưa nhập Gemini API key";
  if(time(nullptr)<1735689600)return "Bin chưa đồng bộ giờ, thử lại sau vài giây";
  uint32_t kh=fnvHash(job.ai.token);
  if(kh!=lastKeyHash){lastKeyHash=kh;deadChatMask=0;deadTtsMask=0;deadLiveMask=0;geminiChatIdx=0;geminiTtsIdx=0;geminiLiveIdx=0;}
  ttsNote[0]=0;
  // 1. Build JSON request for Gemini Flash in PSRAM (supports up to 16 KB persona).
  size_t customLen=job.longPrompt?strlen(job.longPrompt):strlen(job.ai.custom);
  size_t memLen=job.memories?strlen(job.memories):0;
  size_t sysCap=customLen+memLen+1664;
  size_t escCap=sysCap*2+64;
  size_t b64Cap=((totalWav+2)/3)*4+16;
  const char *previous=job.history?job.history:"";
  size_t reqCap=b64Cap+escCap+strlen(previous)+1024;
  char *reqBuf=(char*)ps_malloc(reqCap);
  char *sysPrompt=(char*)ps_malloc(sysCap);
  char *escPrompt=(char*)ps_malloc(escCap);
  if(!reqBuf||!sysPrompt||!escPrompt){
    free(reqBuf);free(sysPrompt);free(escPrompt);
    return "Thiếu PSRAM gọi Gemini";
  }
  Bin::buildPersonaPrompt(job.ai,job.longPrompt,job.context,sysPrompt,sysCap,job.memories,job.memoryOn);
  Bin::jsonEscape(sysPrompt,escPrompt,escCap);
  free(sysPrompt);
  int headLen=snprintf(reqBuf,reqCap,
    "{\"systemInstruction\":{\"parts\":[{\"text\":\"%s\"}]},"
    "\"contents\":[%s{\"role\":\"user\",\"parts\":[{\"inlineData\":{\"mimeType\":\"audio/wav\",\"data\":\"",
    escPrompt,previous);
  free(escPrompt);
  if(headLen<=0||size_t(headLen)>=reqCap){free(reqBuf);return "Lỗi tạo yêu cầu Gemini";}
  size_t pos=size_t(headLen);
  pos+=Bin::base64Encode(wav,totalWav,reqBuf+pos,reqCap-pos);
  free(wav);wav=nullptr;
  const char *tail="\"}},{\"text\":\"Nghe doan am thanh tieng Viet va tra ve JSON.\"}]}],"
                   "\"generationConfig\":{\"temperature\":0.7,\"responseMimeType\":\"application/json\"}}";
  size_t tailLen=strlen(tail);
  if(pos+tailLen+1>=reqCap){free(reqBuf);return "Lỗi bộ đệm Gemini";}
  memcpy(reqBuf+pos,tail,tailLen+1);
  pos+=tailLen;

  // Auto-fallback across Flash-Lite & Flash models on 404, 429, and transient 5xx (503 high demand).
  static const char *chatModels[]={
    "gemini-3.5-flash-lite",
    "gemini-2.5-flash-lite",
    "gemini-flash-lite-latest",
    "gemini-3.6-flash",
    "gemini-3.8-flash",
    "gemini-flash-latest",
    "gemini-2.5-flash"
  };
  constexpr int chatCount=int(sizeof(chatModels)/sizeof(chatModels[0]));
  if(deadChatMask==((1u<<chatCount)-1u))deadChatMask=0;
  const char *err="Không kết nối được Gemini";
  bool ok=false;
  for(int pass=0;pass<2&&!ok&&!cancelReq.load();pass++){
    bool saw5xx=false, fatal=false;
    for(int attempt=0;attempt<chatCount&&!ok&&!fatal&&!cancelReq.load();attempt++){
      int idx=(geminiChatIdx+attempt)%chatCount;
      if(deadChatMask&(1u<<idx))continue;
      char url[160];
      snprintf(url,sizeof url,
        "https://generativelanguage.googleapis.com/v1beta/models/%s:generateContent",chatModels[idx]);
      esp_http_client_config_t cfg={};
      cfg.url=url;
      cfg.crt_bundle_attach=esp_crt_bundle_attach;
      cfg.timeout_ms=25000;
      cfg.buffer_size=4096;
      cfg.buffer_size_tx=2048;
      cfg.method=HTTP_METHOD_POST;
      auto c=esp_http_client_init(&cfg);
      if(!c){err="Không thể tạo kết nối HTTPS";fatal=true;break;}
      esp_http_client_set_header(c,"Content-Type","application/json");
      esp_http_client_set_header(c,"x-goog-api-key",job.ai.token);
      bool tryNext=false;
      esp_err_t openRc=esp_http_client_open(c,int(pos));
      if(openRc!=ESP_OK){
        snprintf(errDetail,sizeof errDetail,"Không kết nối được Gemini (%s)",esp_err_to_name(openRc));
        err=errDetail;fatal=true;
      }else{
        bool sent=writeAll(c,reqBuf,pos);
        if(!sent){err="Gửi âm thanh lên Gemini bị gián đoạn";fatal=true;}
        else{
          esp_http_client_fetch_headers(c);
          int status=esp_http_client_get_status_code(c);
          Serial.printf("Gemini chat [%s] HTTP %d\n",chatModels[idx],status);
          if(status==404){
            deadChatMask|=(1u<<idx);
            snprintf(errDetail,sizeof errDetail,"Model Gemini không khả dụng (HTTP 404)");
            err=errDetail;tryNext=true;
          }else if(status==429){
            err="Hết lượt Gemini miễn phí, thử lại sau";
            tryNext=true;
          }else if(status==500||status==502||status==503||status==504){
            snprintf(errDetail,sizeof errDetail,"Máy chủ Gemini quá tải (HTTP %d), thử lại sau",status);
            err=errDetail;saw5xx=true;tryNext=true;
          }else if(status==400||status==401||status==403){
            snprintf(errDetail,sizeof errDetail,"Gemini từ chối khóa API (HTTP %d). Kiểm tra lại khóa",status);
            err=errDetail;fatal=true;
          }else if(status!=200){
            snprintf(errDetail,sizeof errDetail,"Gemini phản hồi lỗi (HTTP %d)",status);
            err=errDetail;fatal=true;
          }else{
            char *resp=(char*)ps_malloc(32768);
            if(!resp){err="Thiếu PSRAM đọc phản hồi";fatal=true;}
            else{
              readUpTo(c,resp,32768);
              Bin::Expr ex=Bin::Expr::Happy;
              userText[0]=replyText[0]=cmdText[0]=0;
              if(Bin::parseGeminiReply(resp,ex,userText,sizeof userText,replyText,sizeof replyText,cmdText,sizeof cmdText)){
                replyExpr=uint8_t(ex);
                if(cmdText[0]&&!Bin::endConversation(userText))cmdPending=true;
                geminiChatIdx=idx;
                ok=true;
              }else{err="Không đọc được câu trả lời Gemini";tryNext=true;}
              free(resp);
            }
          }
        }
        esp_http_client_close(c);
      }
      esp_http_client_cleanup(c);
      if(!tryNext)break;
      if(saw5xx)waitAbortable(250);
    }
    if(!ok&&!fatal&&saw5xx&&pass==0)waitAbortable(900);
    else break;
  }
  free(reqBuf);
  if(!ok)return err;
  if(cancelReq.load()||Bin::endConversation(userText))return nullptr;

  uint64_t repliedAt=esp_timer_get_time();
  Serial.printf("Bin chat %lu ms\n",(unsigned long)((repliedAt-sentAt)/1000));
  // 2. Show reply immediately and fetch free Gemini TTS audio (WAV or raw 24 kHz PCM -> 16 kHz ES8311).
  state=State::Speaking;
  if(job.volume<=0)strlcpy(ttsNote,"Loa đang tắt tiếng (âm lượng 0%)",sizeof ttsNote);
  if(job.volume>0&&!cancelReq.load()&&!stopReq.load()&&replyText[0]){
    strlcpy(ttsNote,"Không tải được giọng đọc Gemini",sizeof ttsNote);
    char *escReply=(char*)ps_malloc(1024), *ttsReq=(char*)ps_malloc(1536);
    if(escReply&&ttsReq){
      Bin::jsonEscape(replyText,escReply,1024);
      const char *vName=Bin::geminiVoiceNames[job.ai.voice%Bin::voiceCount];
      int reqLen=snprintf(ttsReq,1536,
        "{\"contents\":[{\"parts\":[{\"text\":\"%s\"}]}],"
        "\"generationConfig\":{\"responseModalities\":[\"AUDIO\"],"
        "\"speechConfig\":{\"voiceConfig\":{\"prebuiltVoiceConfig\":{\"voiceName\":\"%s\"}}}}}",
        escReply,vName);
      if(reqLen>0&&reqLen<1536){
        static const char *ttsModels[]={
          "gemini-3.8-flash-lite-tts",
          "gemini-3.8-flash-tts",
          "gemini-3.1-flash-tts",
          "gemini-2.5-flash-preview-tts"
        };
        constexpr int ttsCount=int(sizeof(ttsModels)/sizeof(ttsModels[0]));
        if(deadTtsMask==((1u<<ttsCount)-1u))deadTtsMask=0;
        bool ttsDone=false;
        for(int pass=0;pass<2&&!ttsDone&&!cancelReq.load()&&!stopReq.load();pass++){
          bool saw5xx=false, fatal=false;
          for(int attempt=0;attempt<ttsCount&&!ttsDone&&!fatal&&!cancelReq.load()&&!stopReq.load();attempt++){
            int idx=(geminiTtsIdx+attempt)%ttsCount;
            if(deadTtsMask&(1u<<idx))continue;
            char turl[160];
            snprintf(turl,sizeof turl,
              "https://generativelanguage.googleapis.com/v1beta/models/%s:generateContent",ttsModels[idx]);
            esp_http_client_config_t tcfg={};
            tcfg.url=turl;
            tcfg.crt_bundle_attach=esp_crt_bundle_attach;
            tcfg.timeout_ms=22000;
            tcfg.buffer_size=4096;
            tcfg.buffer_size_tx=2048;
            tcfg.method=HTTP_METHOD_POST;
            auto tc=esp_http_client_init(&tcfg);
            if(!tc){fatal=true;break;}
            esp_http_client_set_header(tc,"Content-Type","application/json");
            esp_http_client_set_header(tc,"x-goog-api-key",job.ai.token);
            bool tryNext=false;
            if(esp_http_client_open(tc,reqLen)==ESP_OK){
              if(writeAll(tc,ttsReq,size_t(reqLen))){
                esp_http_client_fetch_headers(tc);
                int ttsStatus=esp_http_client_get_status_code(tc);
                Serial.printf("Gemini TTS [%s] HTTP %d\n",ttsModels[idx],ttsStatus);
                if(ttsStatus==404){
                  deadTtsMask|=(1u<<idx);
                  snprintf(ttsNote,sizeof ttsNote,"Giọng đọc Gemini không khả dụng (HTTP 404)");
                  tryNext=true;
                }else if(ttsStatus==429){
                  strlcpy(ttsNote,"Giọng đọc Gemini hết lượt miễn phí hôm nay",sizeof ttsNote);
                  tryNext=true;
                }else if(ttsStatus==500||ttsStatus==502||ttsStatus==503||ttsStatus==504){
                  snprintf(ttsNote,sizeof ttsNote,"Giọng đọc Gemini quá tải (HTTP %d)",ttsStatus);
                  saw5xx=true;tryNext=true;
                }else if(ttsStatus!=200){
                  snprintf(ttsNote,sizeof ttsNote,"Giọng đọc Gemini lỗi (HTTP %d)",ttsStatus);
                  fatal=true;
                }else{
                  constexpr size_t ttsCap=1400*1024;
                  char *ttsBuf=(char*)ps_malloc(ttsCap);
                  if(ttsBuf){
                    readUpTo(tc,ttsBuf,ttsCap);
                    const char *base=strstr(ttsBuf,"\"inlineData\"");
                    const char *dp=strstr(base?base:ttsBuf,"\"data\"");
                    if(dp)dp=strchr(dp+6,'"');
                    if(dp){
                      const char *start=dp+1;
                      const char *end=strchr(start,'"');
                      if(end&&end>start){
                        uint8_t *raw=reinterpret_cast<uint8_t*>(ttsBuf);
                        size_t rawBytes=Bin::base64Decode(start,size_t(end-start),raw,ttsCap);
                        size_t pcmOff=0,pcmBytes=0;uint32_t rate=24000;
                        if(Bin::extractPcmAudio(raw,rawBytes,pcmOff,pcmBytes,rate)&&pcmBytes>=600){
                          ttsNote[0]=0;geminiTtsIdx=idx;ttsDone=true;
                          Serial.printf("Bin TTS %lu ms\n",(unsigned long)((esp_timer_get_time()-repliedAt)/1000));
                          playPcm(reinterpret_cast<const int16_t*>(raw+pcmOff),pcmBytes/2,rate,job.volume);
                        }else strlcpy(ttsNote,"Gemini không trả âm thanh hợp lệ",sizeof ttsNote);
                      }
                    }
                    free(ttsBuf);
                  }
                }
              }
              esp_http_client_close(tc);
            }
            esp_http_client_cleanup(tc);
            if(!tryNext)break;
            if(saw5xx)waitAbortable(250);
          }
          if(!ttsDone&&!fatal&&saw5xx&&pass==0)waitAbortable(900);
          else break;
        }
      }
    }
    free(escReply);free(ttsReq);
  }
  return nullptr;
}

// Lock-free PSRAM SPSC ring buffer (256 KB = ~5.3 s @ 24 kHz or ~8 s @ 16 kHz mono PCM)
// decouples WebSocket TLS/JSON/Opus reads from continuous ES8311 I2S DMA playback.
struct LiveAudioRing {
  static constexpr size_t cap=256*1024;
  static constexpr size_t mask=cap-1;
  uint8_t *buf=nullptr;
  uint32_t sampleRate=24000;
  std::atomic<size_t> head{0}, tail{0};
  std::atomic<bool> producerDone{false}, consumerDone{true}, stopNow{false};

  size_t prebufBytes() const { return size_t(sampleRate)*2*30/100; } // 300 ms jitter cushion
  void reset(uint32_t rate=24000){
    sampleRate=(rate>=8000&&rate<=48000)?rate:24000;
    head.store(0,std::memory_order_relaxed);
    tail.store(0,std::memory_order_relaxed);
    producerDone.store(false,std::memory_order_relaxed);
    consumerDone.store(false,std::memory_order_relaxed);
    stopNow.store(false,std::memory_order_relaxed);
  }
  size_t avail() const { return head.load(std::memory_order_acquire)-tail.load(std::memory_order_acquire); }
  size_t freeSpace() const { return cap-avail(); }
  void pushWait(const uint8_t *src,size_t n){
    size_t off=0;
    while(off<n&&!cancelReq.load()&&!stopReq.load()&&!stopNow.load()){
      size_t f=freeSpace();
      if(!f){vTaskDelay(pdMS_TO_TICKS(4));continue;}
      size_t take=min(f,n-off);
      size_t h=head.load(std::memory_order_relaxed)&mask;
      size_t first=min(take,cap-h);
      memcpy(buf+h,src+off,first);
      if(take>first)memcpy(buf,src+off+first,take-first);
      head.fetch_add(take,std::memory_order_release);
      off+=take;
    }
  }
  size_t pop(uint8_t *dst,size_t maxBytes){
    size_t a=avail();
    size_t take=min(a,maxBytes)&~size_t(1);
    if(!take)return 0;
    size_t t=tail.load(std::memory_order_relaxed)&mask;
    size_t first=min(take,cap-t);
    memcpy(dst,buf+t,first);
    if(take>first)memcpy(dst+first,buf,take-first);
    tail.fetch_add(take,std::memory_order_release);
    return take;
  }
};

inline void livePlayTask(void *arg){
  auto *ring=static_cast<LiveAudioRing*>(arg);
  size_t preBytes=ring->prebufBytes();
  // Pre-buffer 300 ms (or until short turn ends) so Wi-Fi/TLS jitter never starves I2S DMA.
  while(!cancelReq.load()&&!stopReq.load()&&!ring->stopNow.load()){
    if(ring->avail()>=preBytes||ring->producerDone.load())break;
    vTaskDelay(pdMS_TO_TICKS(5));
  }
  audioBusy=true;
  if(cancelReq.load()||stopReq.load()||ring->stopNow.load()||!Sound::active||ring->avail()<2){
    audioBusy=false;
    ring->consumerDone.store(true,std::memory_order_release);
    vTaskDelete(nullptr);return;
  }
  state=State::Speaking;
  digitalWrite(1,LOW);delay(15);

  uint32_t rate=ring->sampleRate;
  size_t readCapBytes=(rate<16000)?300:600; // <=150 samples for 8/12k, <=300 samples for 16/24/48k
  int16_t rawIn[300]{}, blk[303]{}, out16[320]{}, stereo[640]{}, rem[3]{};
  size_t remCount=0;
  while(!cancelReq.load()&&!stopReq.load()&&!ring->stopNow.load()){
    size_t got=ring->pop(reinterpret_cast<uint8_t*>(rawIn),readCapBytes);
    if(got>=2){
      size_t nIn=got/2;
      size_t n16=0;
      if(rate==24000){
        if(remCount)memcpy(blk,rem,remCount*sizeof(int16_t));
        memcpy(blk+remCount,rawIn,nIn*sizeof(int16_t));
        size_t total=remCount+nIn;
        size_t usable=(total/3)*3;
        remCount=total-usable;
        if(remCount)memcpy(rem,blk+usable,remCount*sizeof(int16_t));
        if(!usable)continue;
        n16=Bin::resample24kTo16k(blk,usable,out16,320);
      }else{
        n16=Bin::resampleTo16k(rawIn,nIn,rate,out16,320);
      }
      if(!n16)continue;
      int peak=0;
      for(size_t i=0;i<n16;i++){
        int16_t v=Bin::softGain(out16[i]);
        stereo[2*i]=stereo[2*i+1]=v;
        int a=abs(int(v));if(a>peak)peak=a;
      }
      speakLevel=min(100,peak/180);
      size_t written=0;
      if(i2s_channel_write(Sound::stream.txChan(),stereo,n16*4,&written,150)!=ESP_OK)break;
    }else if(ring->producerDone.load()){
      break;
    }else{
      memset(stereo,0,320*sizeof(int16_t));
      speakLevel=0;
      size_t w=0;i2s_channel_write(Sound::stream.txChan(),stereo,320*sizeof(int16_t),&w,40);
    }
  }
  memset(stereo,0,320*sizeof(int16_t));
  for(int i=0;i<3;i++){size_t w=0;i2s_channel_write(Sound::stream.txChan(),stereo,320*sizeof(int16_t),&w,60);}
  delay(45);digitalWrite(1,HIGH);
  speakLevel=0;audioBusy=false;
  ring->consumerDone.store(true,std::memory_order_release);
  vTaskDelete(nullptr);
}

// Persistent real-time WebSocket session for Gemini Live (BidiGenerateContent).
// Streams 16 kHz mic PCM up as you speak and buffers 24 kHz PCM chunks into a smooth playback task.
inline const char *runGeminiLive(const Job &job){
  if(!job.ai.token[0])return "Chưa nhập Gemini API key";
  if(time(nullptr)<1735689600)return "Bin chưa đồng bộ giờ, thử lại sau vài giây";
  uint32_t kh=fnvHash(job.ai.token);
  if(kh!=lastKeyHash){lastKeyHash=kh;deadChatMask=0;deadTtsMask=0;deadLiveMask=0;geminiChatIdx=0;geminiTtsIdx=0;geminiLiveIdx=0;}

  constexpr size_t pcmInBytes=Bin::VoiceGate::maxSamples*sizeof(int16_t);
  constexpr size_t pcmOutCap=128*1024;
  constexpr size_t chunkJsonCap=24*1024;
  int16_t *pcmIn=(int16_t*)ps_malloc(pcmInBytes);
  uint8_t *pcmOut=(uint8_t*)ps_malloc(pcmOutCap);
  char *chunkJson=(char*)ps_malloc(chunkJsonCap);
  uint8_t *ringBuf=(uint8_t*)ps_malloc(LiveAudioRing::cap);
  if(!pcmIn||!pcmOut||!chunkJson||!ringBuf){
    free(pcmIn);free(pcmOut);free(chunkJson);free(ringBuf);
    return "Thiếu PSRAM chạy Gemini Live";
  }
  LiveAudioRing ring;
  ring.buf=ringBuf;

  LiveWs::Client ws;
  static const char *liveModels[]={
    "gemini-live-1",
    "gemini-4-live",
    "gemini-2.5-flash-native-audio-preview-12-2025",
    "gemini-2.5-flash-native-audio-preview-09-2025"
  };
  constexpr int liveCount=int(sizeof(liveModels)/sizeof(liveModels[0]));
  if(deadLiveMask==((1u<<liveCount)-1u))deadLiveMask=0;

  char wsPath[220];
  snprintf(wsPath,sizeof wsPath,
    "/ws/google.ai.generativelanguage.v1beta.GenerativeService.BidiGenerateContent?key=%s",
    job.ai.token);

  size_t customLen=job.longPrompt?strlen(job.longPrompt):strlen(job.ai.custom);
  size_t memLen=job.memories?strlen(job.memories):0;
  size_t sysCap=customLen+memLen+1280;
  size_t escCap=sysCap*2+64;
  size_t setupCap=escCap+2200;
  bool connected=false;
  const char *err="Không kết nối được Gemini Live";
  uint64_t connT0=esp_timer_get_time();

  for(int attempt=0;attempt<liveCount&&!connected&&!cancelReq.load();attempt++){
    int idx=(geminiLiveIdx+attempt)%liveCount;
    if(deadLiveMask&(1u<<idx))continue;
    if(!ws.connect("generativelanguage.googleapis.com",443,wsPath,cancelReq)){
      if(ws.httpStatus==401||ws.httpStatus==403){
        snprintf(errDetail,sizeof errDetail,"Gemini Live từ chối khóa API (HTTP %d)",ws.httpStatus);
        err=errDetail;break;
      }
      if(ws.httpStatus>0){
        snprintf(errDetail,sizeof errDetail,"Gemini Live lỗi kết nối (HTTP %d)",ws.httpStatus);
        err=errDetail;
      }
      continue;
    }
    char *setupBuf=(char*)ps_malloc(setupCap);
    char *sysBuf=(char*)ps_malloc(sysCap);
    char *escBuf=(char*)ps_malloc(escCap);
    size_t setupLen=(setupBuf&&sysBuf&&escBuf)?
      Bin::Live::buildLiveSetup(liveModels[idx],job.ai,job.longPrompt,job.context,
                                setupBuf,setupCap,sysBuf,sysCap,escBuf,escCap,
                                job.memories,job.memoryOn):0;
    free(sysBuf);free(escBuf);
    bool sent=setupLen>0&&ws.sendText(setupBuf,setupLen,cancelReq);
    free(setupBuf);
    if(!sent){ws.close(false);continue;}

    uint64_t setupEnd=esp_timer_get_time()+8000ULL*1000ULL;
    Bin::Live::WsMessage msg;
    Bin::Live::LiveEvent ev;
    while(!cancelReq.load()&&esp_timer_get_time()<setupEnd){
      int pr=ws.poll(msg,cancelReq);
      if(pr<0){
        if(ws.closeCode==1008||ws.closeCode==1007||ws.closeCode==1003){
          deadLiveMask|=(1u<<idx);
          snprintf(errDetail,sizeof errDetail,"Model Live chưa khả dụng (WS %u)",unsigned(ws.closeCode));
          err=errDetail;
        }else if(ws.closeCode){
          snprintf(errDetail,sizeof errDetail,"Gemini Live đóng kết nối (WS %u)",unsigned(ws.closeCode));
          err=errDetail;
        }
        break;
      }
      if(pr==0){vTaskDelay(pdMS_TO_TICKS(10));continue;}
      if(msg.opcode==Bin::Live::OP_TEXT||msg.opcode==Bin::Live::OP_BIN){
        Bin::Live::parseLiveEvent(reinterpret_cast<const char*>(msg.data),ev,nullptr,0);
        if(ev.setupComplete){
          geminiLiveIdx=idx;
          connected=true;
          Serial.printf("Bin Live ready [%s] in %lu ms\n",liveModels[idx],
            (unsigned long)((esp_timer_get_time()-connT0)/1000));
          break;
        }
      }
    }
    if(!connected)ws.close(false);
  }

  if(!connected){
    free(pcmIn);free(pcmOut);free(chunkJson);free(ringBuf);
    return cancelReq.load()?nullptr:err;
  }

  // Persistent multi-turn loop over the open WebSocket.
  int16_t raw[Bin::VoiceGate::frame*2]{};
  Bin::Live::WsMessage msg;
  Bin::Live::LiveEvent ev;
  const char *retErr=nullptr;
  bool sessionAlive=true;

  while(sessionAlive&&!cancelReq.load()){
    // Phase A: Listen via ES8311 mic & stream 16 kHz PCM chunks in real time once speech begins.
    stopReq=false;forceReq=false;
    recMs=0;micLevel=0;micEnergy=0;micFloor=0;
    audioBusy=true;
    if(cancelReq.load()||!Sound::active){audioBusy=false;break;}
    state=State::Listening;
    for(int i=0;i<16&&!cancelReq.load();i++){
      size_t n=0;
      i2s_channel_read(Sound::stream.rxChan(),raw,sizeof raw,&n,0);
      if(!n)break;
    }

    Bin::VoiceGate gate;
    gate.sens=job.micSens;
    size_t sentSamples=0;
    uint64_t began=esp_timer_get_time();
    int misses=0, pollDiv=0;
    bool idleExit=false, activitySent=false;
    userText[0]=0;

    while(!stopReq.load()&&!cancelReq.load()){
      uint32_t elapsed=uint32_t((esp_timer_get_time()-began)/1000);
      if(gate.expired(elapsed)){idleExit=true;break;}
      size_t bytes=0;
      if(i2s_channel_read(Sound::stream.rxChan(),raw,sizeof raw,&bytes,60)!=ESP_OK||bytes!=sizeof raw){
        if(++misses>=10){retErr="Không đọc được micro";sessionAlive=false;break;}
        delay(2);continue;
      }
      misses=0;
      if(forceReq.exchange(false)&&!gate.heard)gate.forceStart();
      bool finished=gate.push(raw,pcmIn);
      recMs=gate.heard?int(gate.used/16):-int(elapsed);
      micLevel=min(100,int(24*log10f(1.f+gate.peak)));
      micEnergy=gate.lastEnergy;
      micFloor=gate.floor;

      if(gate.heard){
        if(!activitySent){
          size_t stLen=Bin::Live::buildActivityStart(chunkJson,chunkJsonCap);
          if(!stLen||!ws.sendText(chunkJson,stLen,cancelReq)){sessionAlive=false;break;}
          activitySent=true;
        }
        // On onset, skip old silent look-back beyond 320 ms (5120 samples) so upload stays crisp.
        if(sentSamples==0&&gate.used>5120)sentSamples=gate.used-5120;
        size_t avail=gate.used-sentSamples;
        if(avail>=1600||finished){
          while(sentSamples<gate.used&&!cancelReq.load()){
            size_t take=min(size_t(1600),gate.used-sentSamples);
            if(take<1600&&!finished)break;
            size_t jLen=Bin::Live::buildAudioChunk(
              reinterpret_cast<const uint8_t*>(pcmIn+sentSamples),take*2,chunkJson,chunkJsonCap);
            if(!jLen||!ws.sendText(chunkJson,jLen,cancelReq)){
              sessionAlive=false;break;
            }
            sentSamples+=take;
          }
          if(!sessionAlive)break;
        }
      }
      // Keep WS alive (answer pings & collect live inputTranscription) without ever cutting off user speech.
      if(++pollDiv>=5){
        pollDiv=0;
        int pr=ws.poll(msg,cancelReq);
        if(pr<0){sessionAlive=false;break;}
        if(pr==1&&(msg.opcode==Bin::Live::OP_TEXT||msg.opcode==Bin::Live::OP_BIN)){
          Bin::Live::parseLiveEvent(reinterpret_cast<const char*>(msg.data),ev,nullptr,0);
          if(ev.inputText[0])Bin::Live::appendTranscript(userText,sizeof userText,ev.inputText);
        }
      }
      if(finished)break;
    }

    audioBusy=false;micLevel=0;
    if(cancelReq.load()||idleExit||!sessionAlive)break;
    if(!gate.heard||!activitySent)break;

    // Flush any remaining captured speech and explicitly signal end of user turn (activityEnd).
    unsigned target=gate.uploadSamples();
    if(target>sentSamples){
      while(sentSamples<target&&!cancelReq.load()){
        size_t take=min(size_t(1600),target-sentSamples);
        size_t jLen=Bin::Live::buildAudioChunk(
          reinterpret_cast<const uint8_t*>(pcmIn+sentSamples),take*2,chunkJson,chunkJsonCap);
        if(!jLen||!ws.sendText(chunkJson,jLen,cancelReq)){sessionAlive=false;break;}
        sentSamples+=take;
      }
    }
    if(!sessionAlive||cancelReq.load())break;
    size_t endLen=Bin::Live::buildActivityEnd(chunkJson,chunkJsonCap);
    if(!endLen||!ws.sendText(chunkJson,endLen,cancelReq)){sessionAlive=false;break;}

    // Phase B: Receive streaming audio chunks into jitter ring buffer, live subtitles, and bin_cmd tool calls.
    stopReq=false;
    replyText[0]=cmdText[0]=ttsNote[0]=0;
    replyExpr=uint8_t(Bin::Expr::Happy);
    state=State::Thinking;
    uint64_t endSpeechAt=esp_timer_get_time();
    uint64_t lastRxAt=endSpeechAt;
    bool playStarted=false, gotAudio=false, turnDone=false;
    if(job.volume<=0)strlcpy(ttsNote,"Loa đang tắt tiếng (âm lượng 0%)",sizeof ttsNote);

    while(!turnDone&&!cancelReq.load()){
      int pr=ws.poll(msg,cancelReq);
      if(pr<0){sessionAlive=false;break;}
      if(pr==0){
        uint64_t waitMs=(esp_timer_get_time()-lastRxAt)/1000;
        if((stopReq.load()&&waitMs>=2500)||waitMs>=18000){
          if(!stopReq.load())sessionAlive=false;
          break;
        }
        vTaskDelay(pdMS_TO_TICKS(3));
        continue;
      }
      lastRxAt=esp_timer_get_time();
      if(msg.opcode!=Bin::Live::OP_TEXT&&msg.opcode!=Bin::Live::OP_BIN)continue;

      Bin::Live::parseLiveEvent(reinterpret_cast<const char*>(msg.data),ev,pcmOut,pcmOutCap);
      if(ev.inputText[0])Bin::Live::appendTranscript(userText,sizeof userText,ev.inputText);
      if(ev.outputText[0]){
        Bin::Live::appendTranscript(replyText,sizeof replyText,ev.outputText);
        replyExpr=uint8_t(Bin::inferExpr(replyText,Bin::Expr(replyExpr.load())));
      }

      if(ev.hasToolCall){
        Bin::VoiceAction va;
        bool valid=Bin::parseVoiceCommand(ev.toolCmd,va);
        if(valid&&!Bin::endConversation(userText)){
          strlcpy(cmdText,ev.toolCmd,sizeof cmdText);
          cmdPending=true;
        }
        size_t trLen=Bin::Live::buildToolResponse(ev.toolId,ev.toolName,valid,chunkJson,chunkJsonCap);
        if(trLen)ws.sendText(chunkJson,trLen,cancelReq);
      }

      if(ev.pcmBytes>=2&&!stopReq.load()&&!cancelReq.load()&&job.volume>0){
        if(!playStarted){
          ring.reset();
          ring.pushWait(pcmOut,ev.pcmBytes);
          if(xTaskCreate(livePlayTask,"bin_play",6144,&ring,3,nullptr)==pdPASS){
            playStarted=true;
          }else{
            ring.consumerDone.store(true,std::memory_order_release);
          }
          if(!gotAudio){
            gotAudio=true;
            Serial.printf("Bin Live first audio %lu ms\n",
              (unsigned long)((esp_timer_get_time()-endSpeechAt)/1000));
          }
        }else{
          ring.pushWait(pcmOut,ev.pcmBytes);
        }
      }
      if(ev.turnComplete||ev.interrupted)turnDone=true;
    }

    if(playStarted){
      ring.producerDone.store(true,std::memory_order_release);
      if(cancelReq.load()||stopReq.load())ring.stopNow.store(true,std::memory_order_release);
      while(!ring.consumerDone.load(std::memory_order_acquire))vTaskDelay(pdMS_TO_TICKS(5));
    }
    speakLevel=0;audioBusy=false;
    if(cancelReq.load())break;
    if(!sessionAlive){
      if(!gotAudio&&!replyText[0])retErr="Kết nối Gemini Live bị ngắt, thử lại nhé";
      break;
    }
    if(Bin::endConversation(userText))break;
    waitAbortable(350);
  }

  ws.close(!cancelReq.load());
  free(pcmIn);free(pcmOut);free(chunkJson);free(ringBuf);
  return retErr;
}

// Persistent Xiaozhi Cloud (api.tenclass.net / self-hosted xiaozhi-esp32-server)
// WebSocket + Opus 16kHz/60ms streaming voice session with activation code & MCP desk control.
inline const char *runXiaozhi(const Job &job){
  if(time(nullptr)<1735689600)return "Bin chưa đồng bộ giờ, thử lại sau vài giây";
  uint64_t efuseMac=ESP.getEfuseMac();
  char macStr[18]{}, uuidStr[37]{};
  Bin::Xiaozhi::formatMac(efuseMac,macStr);
  Bin::Xiaozhi::formatUuid(efuseMac,uuidStr);

  // 1. Resolve WebSocket endpoint via Xiaozhi OTA (or direct ws:// / wss:// override in token).
  Bin::Xiaozhi::OtaInfo ota{};
  if(!strncmp(job.ai.token,"ws://",5)||!strncmp(job.ai.token,"wss://",6)){
    ota.hasWebsocket=true;
    strlcpy(ota.wsUrl,job.ai.token,sizeof ota.wsUrl);
    ota.wsVersion=1;
  }else{
    const char *otaUrl=(!strncmp(job.ai.token,"http://",7)||!strncmp(job.ai.token,"https://",8))
      ?job.ai.token:Bin::Xiaozhi::defaultOtaUrl;
    char body[512]{};
    size_t bodyLen=Bin::Xiaozhi::buildOtaBody(macStr,uuidStr,job.ssid,BIN_VERSION,body,sizeof body);
    esp_http_client_config_t cfg={};
    cfg.url=otaUrl;
    if(!strncmp(otaUrl,"https://",8))cfg.crt_bundle_attach=esp_crt_bundle_attach;
    cfg.timeout_ms=12000;
    cfg.buffer_size=2048;
    cfg.method=HTTP_METHOD_POST;
    auto c=esp_http_client_init(&cfg);
    if(!c)return "Không tạo được kết nối Xiaozhi OTA";
    esp_http_client_set_header(c,"Content-Type","application/json");
    esp_http_client_set_header(c,"Activation-Version","1");
    esp_http_client_set_header(c,"Device-Id",macStr);
    esp_http_client_set_header(c,"Client-Id",uuidStr);
    esp_http_client_set_header(c,"Accept-Language","vi-VN");
    esp_http_client_set_header(c,"User-Agent","BinDesk/" BIN_VERSION);
    bool otaOk=false;
    int status=0;
    if(esp_http_client_open(c,int(bodyLen))==ESP_OK){
      if(writeAll(c,body,bodyLen)){
        esp_http_client_fetch_headers(c);
        status=esp_http_client_get_status_code(c);
        Serial.printf("Xiaozhi OTA HTTP %d\n",status);
        if(status==200){
          char *resp=(char*)ps_malloc(4096);
          if(resp){
            readUpTo(c,resp,4096);
            otaOk=Bin::Xiaozhi::parseOtaReply(resp,ota);
            free(resp);
          }
        }
      }
      esp_http_client_close(c);
    }
    esp_http_client_cleanup(c);
    if(cancelReq.load())return nullptr;
    if(!otaOk){
      if(status)snprintf(errDetail,sizeof errDetail,"Xiaozhi OTA lỗi (HTTP %d)",status);
      else snprintf(errDetail,sizeof errDetail,"Không kết nối được máy chủ Xiaozhi");
      return errDetail;
    }
    if(ota.hasActivation){
      snprintf(errDetail,sizeof errDetail,"Mã kích hoạt Xiaozhi: %s (nhập tại xiaozhi.me)",ota.code);
      return errDetail;
    }
    if(!ota.hasWebsocket)return "Xiaozhi chưa trả địa chỉ WebSocket";
  }

  // 2. Connect WebSocket & perform Xiaozhi hello handshake.
  bool useTls=true;int port=443;
  char host[96]{}, path[160]{};
  if(!Bin::Xiaozhi::parseWsUrl(ota.wsUrl,useTls,host,sizeof host,port,path,sizeof path))
    return "Địa chỉ WebSocket Xiaozhi không hợp lệ";

  char extraHdr[384]{};
  int ehPos=0;
  if(ota.wsToken[0]){
    bool hasSpace=strchr(ota.wsToken,' ')!=nullptr;
    ehPos+=snprintf(extraHdr+ehPos,sizeof(extraHdr)-size_t(ehPos),
      "Authorization: %s%s\r\n",hasSpace?"":"Bearer ",ota.wsToken);
  }
  snprintf(extraHdr+ehPos,sizeof(extraHdr)-size_t(ehPos),
    "Protocol-Version: %d\r\nDevice-Id: %s\r\nClient-Id: %s\r\n",
    ota.wsVersion,macStr,uuidStr);

  LiveWs::Client ws;
  if(!ws.connect(host,port,path,cancelReq,useTls,extraHdr)){
    if(ws.httpStatus)snprintf(errDetail,sizeof errDetail,"Xiaozhi WS từ chối (HTTP %d)",ws.httpStatus);
    else snprintf(errDetail,sizeof errDetail,"Không kết nối được WebSocket Xiaozhi");
    return errDetail;
  }

  char *jsonBuf=(char*)ps_malloc(2048);
  int16_t *pcmIn=(int16_t*)ps_malloc(Bin::VoiceGate::maxSamples*sizeof(int16_t));
  uint8_t *ringBuf=(uint8_t*)ps_malloc(LiveAudioRing::cap);
  int16_t *decPcm=(int16_t*)ps_malloc(5760*sizeof(int16_t)); // max 120ms @ 48kHz
  if(!jsonBuf||!pcmIn||!ringBuf||!decPcm){
    free(jsonBuf);free(pcmIn);free(ringBuf);free(decPcm);
    ws.close(false);
    return "Thiếu PSRAM chạy Xiaozhi";
  }

  size_t hLen=Bin::Xiaozhi::buildHello(ota.wsVersion,jsonBuf,2048);
  if(!hLen||!ws.sendText(jsonBuf,hLen,cancelReq)){
    free(jsonBuf);free(pcmIn);free(ringBuf);free(decPcm);
    ws.close(false);
    return "Gửi chào Xiaozhi thất bại";
  }

  char sessionId[64]{};
  uint32_t srvRate=24000;
  bool helloOk=false;
  uint64_t helloEnd=esp_timer_get_time()+8000ULL*1000ULL;
  Bin::Live::WsMessage msg;
  Bin::Xiaozhi::ServerMsg sm;
  while(!cancelReq.load()&&esp_timer_get_time()<helloEnd){
    int pr=ws.poll(msg,cancelReq);
    if(pr<0)break;
    if(pr==0){vTaskDelay(pdMS_TO_TICKS(10));continue;}
    if(msg.opcode==Bin::Live::OP_TEXT){
      Bin::Xiaozhi::parseServerMsg(reinterpret_cast<const char*>(msg.data),sm);
      if(sm.type==Bin::Xiaozhi::MsgType::Hello){
        strlcpy(sessionId,sm.sessionId,sizeof sessionId);
        srvRate=uint32_t(sm.sampleRate);
        helloOk=true;
        Serial.printf("Xiaozhi ready: session=%s rate=%u ver=%d\n",sessionId,unsigned(srvRate),ota.wsVersion);
        break;
      }
    }
  }
  if(!helloOk){
    free(jsonBuf);free(pcmIn);free(ringBuf);free(decPcm);
    ws.close(false);
    return cancelReq.load()?nullptr:"Xiaozhi không phản hồi hello";
  }

  // 3. Initialize Opus 16 kHz VOIP encoder and server-rate decoder.
  int encErr=0, decErr=0;
  OpusEncoder *enc=opus_encoder_create(16000,1,OPUS_APPLICATION_VOIP,&encErr);
  OpusDecoder *dec=opus_decoder_create(int(srvRate),1,&decErr);
  if(!enc||!dec||encErr!=OPUS_OK||decErr!=OPUS_OK){
    if(enc)opus_encoder_destroy(enc);
    if(dec)opus_decoder_destroy(dec);
    free(jsonBuf);free(pcmIn);free(ringBuf);free(decPcm);
    ws.close(false);
    return "Lỗi khởi tạo bộ giải mã Opus";
  }
  opus_encoder_ctl(enc,OPUS_SET_BITRATE(24000));
  opus_encoder_ctl(enc,OPUS_SET_COMPLEXITY(3));
  opus_encoder_ctl(enc,OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));

  LiveAudioRing ring;
  ring.buf=ringBuf;
  int16_t raw[Bin::VoiceGate::frame*2]{};
  uint8_t opusPkt[512]{}, wirePkt[540]{};
  const char *retErr=nullptr;
  bool sessionAlive=true;

  auto handleMcp=[&](const Bin::Xiaozhi::ServerMsg &m){
    bool ok=false;
    if(!strcmp(m.mcpMethod,"tools/call")){
      Bin::VoiceAction va;
      ok=Bin::parseVoiceCommand(m.mcpCmd,va);
      if(ok){strlcpy(cmdText,m.mcpCmd,sizeof cmdText);cmdPending=true;}
    }
    size_t rLen=Bin::Xiaozhi::buildMcpReply(sessionId,m,ok,job.memoryOn,jsonBuf,2048);
    if(rLen)ws.sendText(jsonBuf,rLen,cancelReq);
  };

  while(sessionAlive&&!cancelReq.load()){
    // Phase A: Listen via ES8311 mic, encode 60 ms (960 samples) Opus packets & stream up.
    stopReq=false;forceReq=false;
    recMs=0;micLevel=0;micEnergy=0;micFloor=0;
    audioBusy=true;
    if(cancelReq.load()||!Sound::active){audioBusy=false;break;}
    state=State::Listening;
    for(int i=0;i<16&&!cancelReq.load();i++){
      size_t n=0;
      i2s_channel_read(Sound::stream.rxChan(),raw,sizeof raw,&n,0);
      if(!n)break;
    }

    Bin::VoiceGate gate;
    gate.sens=job.micSens;
    size_t sentSamples=0;
    uint64_t began=esp_timer_get_time();
    int misses=0, pollDiv=0;
    bool idleExit=false, listenSent=false;
    userText[0]=0;

    while(!stopReq.load()&&!cancelReq.load()){
      uint32_t elapsed=uint32_t((esp_timer_get_time()-began)/1000);
      if(gate.expired(elapsed)){idleExit=true;break;}
      size_t bytes=0;
      if(i2s_channel_read(Sound::stream.rxChan(),raw,sizeof raw,&bytes,60)!=ESP_OK||bytes!=sizeof raw){
        if(++misses>=10){retErr="Không đọc được micro";sessionAlive=false;break;}
        delay(2);continue;
      }
      misses=0;
      if(forceReq.exchange(false)&&!gate.heard)gate.forceStart();
      bool finished=gate.push(raw,pcmIn);
      recMs=gate.heard?int(gate.used/16):-int(elapsed);
      micLevel=min(100,int(24*log10f(1.f+gate.peak)));
      micEnergy=gate.lastEnergy;
      micFloor=gate.floor;

      if(gate.heard){
        if(!listenSent){
          size_t lLen=Bin::Xiaozhi::buildListenStart(sessionId,"manual",jsonBuf,2048);
          if(!lLen||!ws.sendText(jsonBuf,lLen,cancelReq)){sessionAlive=false;break;}
          listenSent=true;
          if(gate.used>4800)sentSamples=gate.used-4800; // keep 300 ms look-back
        }
        // Encode and send 60 ms (960 samples) Opus packets continuously.
        while(gate.used-sentSamples>=960&&!cancelReq.load()){
          int encBytes=opus_encode(enc,pcmIn+sentSamples,960,opusPkt,sizeof opusPkt);
          sentSamples+=960;
          if(encBytes>0){
            size_t wLen=Bin::Xiaozhi::packAudioFrame(ota.wsVersion,opusPkt,size_t(encBytes),wirePkt,sizeof wirePkt);
            if(!wLen||!ws.sendBinary(wirePkt,wLen,cancelReq)){sessionAlive=false;break;}
          }
        }
        if(!sessionAlive)break;
      }
      if(++pollDiv>=5){
        pollDiv=0;
        int pr=ws.poll(msg,cancelReq);
        if(pr<0){sessionAlive=false;break;}
        if(pr==1&&msg.opcode==Bin::Live::OP_TEXT){
          Bin::Xiaozhi::parseServerMsg(reinterpret_cast<const char*>(msg.data),sm);
          if(sm.type==Bin::Xiaozhi::MsgType::Mcp)handleMcp(sm);
          else if(sm.type==Bin::Xiaozhi::MsgType::Stt&&sm.text[0])strlcpy(userText,sm.text,sizeof userText);
        }
      }
      if(finished)break;
    }

    audioBusy=false;micLevel=0;
    if(cancelReq.load()||idleExit||!sessionAlive)break;
    if(!gate.heard||!listenSent)break;

    // Pad and send last partial Opus frame (< 960 samples) if >= 160 samples, then listen stop.
    size_t tailSamples=gate.used>sentSamples?(gate.used-sentSamples):0;
    if(tailSamples>=160){
      int16_t pad[960]{};
      size_t take=min(size_t(960),tailSamples);
      memcpy(pad,pcmIn+sentSamples,take*sizeof(int16_t));
      int encBytes=opus_encode(enc,pad,960,opusPkt,sizeof opusPkt);
      if(encBytes>0){
        size_t wLen=Bin::Xiaozhi::packAudioFrame(ota.wsVersion,opusPkt,size_t(encBytes),wirePkt,sizeof wirePkt);
        if(wLen)ws.sendBinary(wirePkt,wLen,cancelReq);
      }
    }
    size_t sLen=Bin::Xiaozhi::buildListenStop(sessionId,jsonBuf,2048);
    if(!sLen||!ws.sendText(jsonBuf,sLen,cancelReq)){sessionAlive=false;break;}

    // Phase B: Receive Opus audio frames, STT/TTS subtitles, LLM emotion, and MCP tool calls.
    stopReq=false;
    replyText[0]=cmdText[0]=ttsNote[0]=0;
    replyExpr=uint8_t(Bin::Expr::Happy);
    state=State::Thinking;
    uint64_t endSpeechAt=esp_timer_get_time();
    uint64_t lastRxAt=endSpeechAt;
    bool playStarted=false, gotAudio=false, turnDone=false, aborted=false;
    if(job.volume<=0)strlcpy(ttsNote,"Loa đang tắt tiếng (âm lượng 0%)",sizeof ttsNote);

    while(!turnDone&&!cancelReq.load()){
      if(stopReq.load()&&!aborted){
        aborted=true;
        size_t aLen=Bin::Xiaozhi::buildAbort(sessionId,jsonBuf,2048);
        if(aLen)ws.sendText(jsonBuf,aLen,cancelReq);
        if(playStarted)ring.stopNow.store(true,std::memory_order_release);
      }
      int pr=ws.poll(msg,cancelReq);
      if(pr<0){sessionAlive=false;break;}
      if(pr==0){
        uint64_t waitMs=(esp_timer_get_time()-lastRxAt)/1000;
        if((aborted&&waitMs>=2000)||waitMs>=18000){
          if(!aborted)sessionAlive=false;
          break;
        }
        vTaskDelay(pdMS_TO_TICKS(3));
        continue;
      }
      lastRxAt=esp_timer_get_time();
      if(msg.opcode==Bin::Live::OP_TEXT){
        Bin::Xiaozhi::parseServerMsg(reinterpret_cast<const char*>(msg.data),sm);
        if(sm.type==Bin::Xiaozhi::MsgType::Stt&&sm.text[0]){
          strlcpy(userText,sm.text,sizeof userText);
        }else if(sm.type==Bin::Xiaozhi::MsgType::Llm){
          if(sm.emotion[0])replyExpr=uint8_t(Bin::Xiaozhi::mapEmotion(sm.emotion));
          if(sm.text[0]&&!replyText[0])strlcpy(replyText,sm.text,sizeof replyText);
        }else if(sm.type==Bin::Xiaozhi::MsgType::Tts){
          if(!strcmp(sm.state,"sentence_start")&&sm.text[0]){
            strlcpy(replyText,sm.text,sizeof replyText);
          }else if(!strcmp(sm.state,"stop")){
            turnDone=true;
          }
        }else if(sm.type==Bin::Xiaozhi::MsgType::Mcp){
          handleMcp(sm);
        }
      }else if(msg.opcode==Bin::Live::OP_BIN&&!aborted&&!cancelReq.load()&&job.volume>0){
        const uint8_t *opusData=nullptr;size_t opusLen=0;
        if(Bin::Xiaozhi::unpackAudioFrame(ota.wsVersion,msg.data,msg.len,opusData,opusLen)){
          int nDec=opus_decode(dec,opusData,opus_int32(opusLen),decPcm,5760,0);
          if(nDec>0){
            size_t pcmBytes=size_t(nDec)*2;
            if(!playStarted){
              ring.reset(srvRate);
              ring.pushWait(reinterpret_cast<const uint8_t*>(decPcm),pcmBytes);
              if(xTaskCreate(livePlayTask,"bin_play",6144,&ring,3,nullptr)==pdPASS){
                playStarted=true;
              }else{
                ring.consumerDone.store(true,std::memory_order_release);
              }
              if(!gotAudio){
                gotAudio=true;
                Serial.printf("Xiaozhi first audio %lu ms\n",
                  (unsigned long)((esp_timer_get_time()-endSpeechAt)/1000));
              }
            }else{
              ring.pushWait(reinterpret_cast<const uint8_t*>(decPcm),pcmBytes);
            }
          }
        }
      }
    }

    if(playStarted){
      ring.producerDone.store(true,std::memory_order_release);
      if(cancelReq.load()||stopReq.load())ring.stopNow.store(true,std::memory_order_release);
      while(!ring.consumerDone.load(std::memory_order_acquire))vTaskDelay(pdMS_TO_TICKS(5));
    }
    speakLevel=0;audioBusy=false;
    if(cancelReq.load())break;
    if(!sessionAlive){
      if(!gotAudio&&!replyText[0])retErr="Kết nối Xiaozhi bị ngắt, thử lại nhé";
      break;
    }
    if(Bin::endConversation(userText))break;
    waitAbortable(350);
  }

  opus_encoder_destroy(enc);
  opus_decoder_destroy(dec);
  ws.close(!cancelReq.load());
  free(jsonBuf);free(pcmIn);free(ringBuf);free(decPcm);
  return retErr;
}

inline void voiceTask(void *arg){
  Job *job=static_cast<Job*>(arg);
  if(!strcmp(job->ai.url,"xiaozhi")){
    const char *xErr=runXiaozhi(*job);
    delete job;
    audioBusy=false;
    if(cancelReq.load())state=State::Idle;
    else if(!xErr)state=State::Ended;
    else{strlcpy(error,xErr,sizeof error);state=State::Failed;}
    vTaskDelete(nullptr);return;
  }
  if(!strcmp(job->ai.url,"gemini-live")){
    const char *lErr=runGeminiLive(*job);
    delete job;
    audioBusy=false;
    if(cancelReq.load())state=State::Idle;
    else if(!lErr)state=State::Ended;
    else{strlcpy(error,lErr,sizeof error);state=State::Failed;}
    vTaskDelete(nullptr);return;
  }
  constexpr uint32_t maxSamples=Bin::VoiceGate::maxSamples;
  constexpr size_t wavCap=44+maxSamples*2;
  uint8_t *wav=(uint8_t*)ps_malloc(wavCap);
  if(!wav){
    strlcpy(error,"Thiếu PSRAM thu âm",sizeof error);
    delete job;audioBusy=false;state=State::Failed;vTaskDelete(nullptr);return;
  }
  // 1. Record from ES8311 microphone into PSRAM (Sound::begin is owned by the UI task to avoid Wire I2C races).
  if(!Sound::active){
    audioBusy=false;
    free(wav);delete job;
    strlcpy(error,"Micro ES8311 chưa sẵn sàng",sizeof error);
    state=State::Failed;vTaskDelete(nullptr);return;
  }
  int16_t *pcm=reinterpret_cast<int16_t*>(wav+44);
  int16_t raw[Bin::VoiceGate::frame*2]{};
  Bin::VoiceGate gate;
  gate.sens=job->micSens;
  micLevel=0;recMs=0;
  // Remove queued audio from the previous playback, without waiting for new frames.
  for(int i=0;i<16&&!cancelReq.load();i++){
    size_t n=0;
    i2s_channel_read(Sound::stream.rxChan(),raw,sizeof raw,&n,0);
    if(!n)break;
  }
  uint64_t began=esp_timer_get_time();
  int misses=0;
  while(!stopReq.load()&&!cancelReq.load()){
    uint32_t elapsed=uint32_t((esp_timer_get_time()-began)/1000);
    if(gate.expired(elapsed))break;
    size_t bytes=0;
    if(i2s_channel_read(Sound::stream.rxChan(),raw,sizeof raw,&bytes,60)!=ESP_OK||bytes!=sizeof raw){
      if(++misses>=10)break;
      delay(2);continue;
    }
    misses=0;
    if(forceReq.exchange(false)&&!gate.heard)gate.forceStart();
    bool finished=gate.push(raw,pcm);
    // Negative values count idle time, positive values count captured audio.
    recMs=gate.heard?int(gate.used/16):-int(elapsed);
    micLevel=min(100,int(24*log10f(1.f+gate.peak)));
    micEnergy=gate.lastEnergy;
    micFloor=gate.floor;
    if(finished)break;
  }
  audioBusy=false;micLevel=0;
  unsigned recorded=gate.uploadSamples();
  if(cancelReq.load()||!recorded||misses>=10){
    free(wav);delete job;
    if(cancelReq.load())state=State::Idle;
    else if(misses>=10){
      strlcpy(error,"Không đọc được micro",sizeof error);
      state=State::Failed;
    }else{
      Serial.printf("Bin voice idle timeout (floor=%d maxPeak=%d)\n",gate.floor,gate.maxPeak);
      state=State::Ended; // idle timeout, no network request
    }
    vTaskDelete(nullptr);return;
  }
  uint32_t pcmLen=recorded*2;
  Bin::writeWavHeader(wav,pcmLen,16000);
  size_t totalWav=44+pcmLen;

  // 2. Send WAV to Gemini Direct or custom AI server.
  Serial.printf("Bin voice %u ms WAV\n",recorded/16);
  stopReq=false;
  state=State::Thinking;
  if(!strcmp(job->ai.url,"gemini")){
    const char *gErr=runGeminiDirect(wav,totalWav,*job);
    if(wav)free(wav);
    delete job;
    if(cancelReq.load())state=State::Idle;
    else if(!gErr)state=Bin::endConversation(userText)?State::Ended:State::Done;
    else{strlcpy(error,gErr,sizeof error);state=State::Failed;}
    vTaskDelete(nullptr);return;
  }
  const char *promptSrc=(job->longPrompt&&job->longPrompt[0])?job->longPrompt:job->ai.custom;
  size_t promptLen=strlen(promptSrc);
  size_t promptB64Cap=promptLen?(((promptLen+2)/3)*4+8):0;
  char endpoint[120];
  snprintf(endpoint,sizeof endpoint,"%s/v1/voice",job->ai.url);
  esp_http_client_config_t cfg={};
  cfg.url=endpoint;
  if(!strncmp(endpoint,"https://",8))cfg.crt_bundle_attach=esp_crt_bundle_attach;
  cfg.timeout_ms=28000;
  cfg.buffer_size=4096;
  cfg.buffer_size_tx=int(max(size_t(2048),min(size_t(24576),promptB64Cap+1024)));
  cfg.method=HTTP_METHOD_POST;
  auto c=esp_http_client_init(&cfg);
  if(!c){
    free(wav);delete job;
    strlcpy(error,"Không thể kết nối máy chủ AI",sizeof error);
    state=State::Failed;vTaskDelete(nullptr);return;
  }
  esp_http_client_set_header(c,"Content-Type","audio/wav");
  esp_http_client_set_header(c,"User-Agent","BinDesk-Voice/2.1");
  esp_http_client_set_header(c,"X-Bin-Persona",Bin::personaIds[job->ai.persona%Bin::personaCount]);
  esp_http_client_set_header(c,"X-Bin-Voice",Bin::voiceIds[job->ai.voice%Bin::voiceCount]);
  if(job->ai.token[0]){
    char auth[80];snprintf(auth,sizeof auth,"Bearer %s",job->ai.token);
    esp_http_client_set_header(c,"Authorization",auth);
  }
  char *promptB64=nullptr;
  if(promptLen){
    promptB64=(char*)ps_malloc(promptB64Cap);
    if(promptB64){
      Bin::base64Encode(reinterpret_cast<const uint8_t*>(promptSrc),promptLen,promptB64,promptB64Cap);
      esp_http_client_set_header(c,"X-Bin-Prompt",promptB64);
    }
  }
  if(job->context[0]){
    char b64[272]{};
    Bin::base64Encode(reinterpret_cast<const uint8_t*>(job->context),strlen(job->context),b64,sizeof b64);
    esp_http_client_set_header(c,"X-Bin-State",b64);
  }

  bool ok=false;
  const char *err="Không kết nối được máy chủ AI";
  if(esp_http_client_open(c,int(totalWav))==ESP_OK){
    size_t sent=0;bool writeOk=true;
    while(sent<totalWav&&!cancelReq.load()){
      size_t chunk=min(size_t(4096),totalWav-sent);
      int w=esp_http_client_write(c,(const char*)(wav+sent),int(chunk));
      if(w<=0){writeOk=false;break;}
      sent+=size_t(w);
    }
    free(wav);wav=nullptr;
    if(writeOk&&!cancelReq.load()){
      esp_http_client_fetch_headers(c);
      int status=esp_http_client_get_status_code(c);
      if(status==401||status==403)err="Sai mã truy cập máy chủ AI";
      else if(status!=200)err="Máy chủ AI phản hồi lỗi";
      else{
        uint8_t hdrBytes[Bin::VoiceHeader::size]{};
        Bin::VoiceHeader hdr;
        if(!readExact(c,hdrBytes,sizeof hdrBytes)||!hdr.parse(hdrBytes)){
          err="Phản hồi từ máy chủ AI không hợp lệ";
        }else{
          userText[0]=replyText[0]=cmdText[0]=0;
          bool bodyOk=true;
          if(hdr.userLen){bodyOk=readExact(c,(uint8_t*)userText,hdr.userLen);userText[hdr.userLen]=0;}
          if(bodyOk&&hdr.replyLen){bodyOk=readExact(c,(uint8_t*)replyText,hdr.replyLen);replyText[hdr.replyLen]=0;}
          if(bodyOk&&hdr.cmdLen){bodyOk=readExact(c,(uint8_t*)cmdText,hdr.cmdLen);cmdText[hdr.cmdLen]=0;}
          if(!bodyOk){
            err="Gián đoạn khi nhận câu trả lời";
          }else{
            replyExpr=uint8_t(hdr.expr);
            bool ending=Bin::endConversation(userText);
            if(!ending&&hdr.cmdLen)cmdPending=true;
            ok=true;
            if(!ending)state=State::Speaking;
            // 3. Stream 16kHz 16-bit mono PCM directly to ES8311 DAC.
            audioBusy=true;
            if(!ending&&hdr.pcmBytes>0&&job->volume>0&&!cancelReq.load()&&!stopReq.load()&&Sound::active){
              int16_t mono[512]{},stereo[1024]{};
              uint32_t left=hdr.pcmBytes;
              int scale=job->volume;
              digitalWrite(1,LOW);delay(15);
              while(left>0&&!stopReq.load()&&!cancelReq.load()){
                uint32_t want=min(left,uint32_t(sizeof mono));
                want&=~uint32_t(1);
                if(!want)break;
                if(!readExact(c,(uint8_t*)mono,want))break;
                left-=want;
                uint32_t samples=want/2;
                int peak=0;
                for(uint32_t i=0;i<samples;i++){
                  int16_t v=Bin::softGain(mono[i]);
                  stereo[2*i]=stereo[2*i+1]=v;
                  int a=abs(int(v));if(a>peak)peak=a;
                }
                speakLevel=min(100,peak/180);
                size_t written=0;
                if(i2s_channel_write(Sound::stream.txChan(),stereo,samples*4,&written,150)!=ESP_OK)break;
              }
              memset(stereo,0,sizeof stereo);
              for(int i=0;i<3;i++){size_t w=0;i2s_channel_write(Sound::stream.txChan(),stereo,sizeof stereo,&w,60);}
              delay(50);digitalWrite(1,HIGH);
            }
            speakLevel=0;audioBusy=false;
          }
        }
      }
    }
    esp_http_client_close(c);
  }
  esp_http_client_cleanup(c);
  if(promptB64)free(promptB64);
  if(wav)free(wav);
  delete job;
  if(cancelReq.load()){state=State::Idle;}
  else if(ok){state=Bin::endConversation(userText)?State::Ended:State::Done;}
  else{strlcpy(error,err,sizeof error);state=State::Failed;}
  vTaskDelete(nullptr);
}

inline bool start(const Bin::AiSettings &ai,const Bin::AiPrefs &ap,const char *longCustom,
                  const char *memPrompt,const char *context,const Bin::VoiceSession &session,const char *wifiSsid=""){
  State st=state.load();
  if(st==State::Listening||st==State::Thinking||st==State::Speaking)return false;
  if(ap.micMute){
    strlcpy(error,"Micro đang tắt riêng tư",sizeof error);
    state=State::Failed;return false;
  }
  if(!Bin::aiConfigured(ai)){
    strlcpy(error,Bin::isGeminiUrl(ai.url)?"Chưa nhập Gemini API key":"Chưa cấu hình trợ lý AI",sizeof error);
    state=State::Failed;return false;
  }
  auto *job=new (std::nothrow) Job{};
  if(!job){
    strlcpy(error,"Thiếu bộ nhớ",sizeof error);
    state=State::Failed;return false;
  }
  job->ai=ai;
  strlcpy(job->ssid,wifiSsid?wifiSsid:"",sizeof job->ssid);
  job->volume=Sound::volume;
  job->micSens=ap.micSens;
  job->memoryOn=ap.memoryOn!=0;
  if(session.count&&!strcmp(ai.url,"gemini")){
    job->history=(char*)ps_malloc(Bin::VoiceSession::historyCap);
    if(!job->history||!session.serialize(job->history,Bin::VoiceSession::historyCap)){
      delete job;strlcpy(error,"Thiếu bộ nhớ hội thoại",sizeof error);
      state=State::Failed;return false;
    }
  }
  if(longCustom&&longCustom[0]){
    size_t n=min(strlen(longCustom),Bin::maxPersonaBytes);
    job->longPrompt=(char*)ps_malloc(n+1);
    if(!job->longPrompt){
      delete job;strlcpy(error,"Thiếu bộ nhớ tính cách",sizeof error);
      state=State::Failed;return false;
    }
    memcpy(job->longPrompt,longCustom,n);job->longPrompt[n]=0;
  }
  if(memPrompt&&memPrompt[0]){
    size_t n=min(strlen(memPrompt),Bin::MemoryStore::maxTotalBytes);
    job->memories=(char*)ps_malloc(n+1);
    if(job->memories){memcpy(job->memories,memPrompt,n);job->memories[n]=0;}
  }
  strlcpy(job->context,context?context:"",sizeof job->context);
  stopReq=false;cancelReq=false;forceReq=false;cmdPending=false;
  micLevel=0;micEnergy=0;micFloor=0;speakLevel=0;recMs=0;
  userText[0]=replyText[0]=cmdText[0]=error[0]=ttsNote[0]=0;
  bool isStream=!strcmp(ai.url,"gemini-live")||!strcmp(ai.url,"xiaozhi");
  uint32_t stackBytes=!strcmp(ai.url,"xiaozhi")?32768:16384;
  audioBusy=!isStream;
  state=isStream?State::Thinking:State::Listening;
  if(xTaskCreate(voiceTask,"bin_voice",stackBytes,job,2,nullptr)!=pdPASS){
    delete job;audioBusy=false;strlcpy(error,"Thiếu bộ nhớ thu âm",sizeof error);
    state=State::Failed;return false;
  }
  return true;
}
inline void forceListen(){
  if(state.load()==State::Listening)forceReq=true;
}
inline void stopEarly(){
  State st=state.load();
  if(st==State::Speaking||(st==State::Listening&&recMs.load()>0))stopReq=true;
}
inline void cancel(){cancelReq=true;stopReq=true;}
inline bool active(){
  State st=state.load();
  return st==State::Listening||st==State::Thinking||st==State::Speaking;
}
inline void reset(){
  if(!active()){
    cancelReq=false;stopReq=false;forceReq=false;
    state=State::Idle;error[0]=0;ttsNote[0]=0;cmdPending=false;
    micEnergy=0;micFloor=0;
    memset(userText,0,sizeof userText);memset(replyText,0,sizeof replyText);
    memset(cmdText,0,sizeof cmdText);
  }
}
}
