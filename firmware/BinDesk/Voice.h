#pragma once
// ESP32-S3 voice assistant task: ES8311 mic capture -> HTTP/HTTPS POST /v1/voice
// -> BINV1 reply parsing -> streaming 16kHz PCM playback with live lip-sync.
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <esp_psram.h>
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
  int volume=0;
  char *history=nullptr;
  char *longPrompt=nullptr; // PSRAM copy of up to 16 KB custom persona
  ~Job(){free(longPrompt);free(history);}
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
      int32_t v=(int32_t(out16[i])*scale)/100;
      if(v>32767)v=32767;else if(v<-32768)v=-32768;
      stereo[2*i]=stereo[2*i+1]=int16_t(v);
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
inline uint16_t deadChatMask=0;
inline uint16_t deadTtsMask=0;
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
  if(kh!=lastKeyHash){lastKeyHash=kh;deadChatMask=0;deadTtsMask=0;geminiChatIdx=0;geminiTtsIdx=0;}
  ttsNote[0]=0;
  // 1. Build JSON request for Gemini Flash in PSRAM (supports up to 16 KB persona).
  size_t customLen=job.longPrompt?strlen(job.longPrompt):strlen(job.ai.custom);
  size_t sysCap=customLen+1536;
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
  Bin::buildPersonaPrompt(job.ai,job.longPrompt,job.context,sysPrompt,sysCap);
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
      const char *vName=(job.ai.voice==1)?"Puck":"Kore";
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

inline void voiceTask(void *arg){
  Job *job=static_cast<Job*>(arg);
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
                  int32_t v=(int32_t(mono[i])*scale)/100;
                  if(v>32767)v=32767;else if(v<-32768)v=-32768;
                  stereo[2*i]=stereo[2*i+1]=int16_t(v);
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

inline bool start(const Bin::AiSettings &ai,const char *longCustom,const char *context,const Bin::VoiceSession &session){
  State st=state.load();
  if(st==State::Listening||st==State::Thinking||st==State::Speaking)return false;
  if(!Bin::aiConfigured(ai)){
    strlcpy(error,!strcmp(ai.url,"gemini")?"Chưa nhập Gemini API key":"Chưa cấu hình trợ lý AI",sizeof error);
    state=State::Failed;return false;
  }
  auto *job=new (std::nothrow) Job{};
  if(!job){
    strlcpy(error,"Thiếu bộ nhớ",sizeof error);
    state=State::Failed;return false;
  }
  job->ai=ai;
  job->volume=Sound::volume;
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
  strlcpy(job->context,context?context:"",sizeof job->context);
  stopReq=false;cancelReq=false;forceReq=false;cmdPending=false;
  micLevel=0;micEnergy=0;micFloor=0;speakLevel=0;recMs=0;
  userText[0]=replyText[0]=cmdText[0]=error[0]=ttsNote[0]=0;
  audioBusy=true;
  state=State::Listening;
  if(xTaskCreate(voiceTask,"bin_voice",16384,job,2,nullptr)!=pdPASS){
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
