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
#include "Sound.h"
#include "VoiceProto.h"
namespace Voice {
enum class State : uint8_t { Idle, Listening, Thinking, Speaking, Done, Failed };
std::atomic<State> state{State::Idle};
std::atomic<bool> stopReq{false}, cancelReq{false}, cmdPending{false};
std::atomic<int> micLevel{0}, speakLevel{0}, recMs{0};
std::atomic<uint8_t> replyExpr{0};
char userText[257]{}, replyText[513]{}, cmdText[257]{}, error[96]{};

struct Job {
  Bin::AiSettings ai;
  char context[192];
};

inline bool readExact(esp_http_client_handle_t c,uint8_t *dst,size_t n){
  while(n){
    if(cancelReq.load())return false;
    int got=esp_http_client_read(c,(char*)dst,int(n));
    if(got<=0)return false;
    dst+=got;n-=size_t(got);
  }
  return true;
}

inline void voiceTask(void *arg){
  Job *job=static_cast<Job*>(arg);
  constexpr uint32_t maxSamples=16000*8; // 8 seconds max
  constexpr size_t wavCap=44+maxSamples*2;
  uint8_t *wav=(uint8_t*)ps_malloc(wavCap);
  if(!wav){
    strlcpy(error,"Thiếu PSRAM thu âm",sizeof error);
    delete job;state=State::Failed;vTaskDelete(nullptr);return;
  }
  // 1. Record from ES8311 microphone into PSRAM (Sound::begin is owned by the UI task to avoid Wire I2C races).
  if(!Sound::active){
    free(wav);delete job;
    strlcpy(error,"Micro ES8311 chưa sẵn sàng",sizeof error);
    state=State::Failed;vTaskDelete(nullptr);return;
  }
  int16_t *pcm=reinterpret_cast<int16_t*>(wav+44);
  int16_t raw[640]{}; // 320 stereo frames = 20 ms
  uint32_t recorded=0;
  int noiseFloor=350, speechMs=0, silentMs=0;
  bool heardSpeech=false;
  micLevel=0;recMs=0;
  // Drain stale I2S DMA buffers for 60 ms.
  for(int i=0;i<3;i++){size_t got=0;i2s_channel_read(Sound::stream.rxChan(),raw,sizeof raw,&got,40);}
  while(recorded<maxSamples&&!stopReq.load()&&!cancelReq.load()){
    size_t bytes=0;
    if(i2s_channel_read(Sound::stream.rxChan(),raw,sizeof raw,&bytes,60)!=ESP_OK||bytes<4)continue;
    uint32_t frames=uint32_t(bytes/4);
    int peak=0;
    for(uint32_t i=0;i<frames&&recorded<maxSamples;i++){
      int16_t l=raw[2*i],r=raw[2*i+1];
      int16_t s=(abs(int(l))>=abs(int(r)))?l:r;
      pcm[recorded++]=s;
      int a=abs(int(s));
      if(a>peak)peak=a;
    }
    int elapsed=int(recorded*1000ULL/16000ULL);
    recMs=elapsed;
    micLevel=min(100,int(24*log10f(1.f+peak)));
    if(elapsed<=260){
      noiseFloor=max(320,(noiseFloor*3+peak)/4);
    }else{
      int thresh=max(650,noiseFloor*2+240);
      if(peak>=thresh){
        speechMs+=20;silentMs=0;
        if(speechMs>=180)heardSpeech=true;
      }else{
        silentMs+=20;
        if(heardSpeech&&elapsed>=1100&&silentMs>=1400)break;
      }
    }
  }
  micLevel=0;
  if(cancelReq.load()){
    free(wav);delete job;state=State::Idle;vTaskDelete(nullptr);return;
  }
  if(recorded<4000){ // < 0.25s
    free(wav);delete job;
    strlcpy(error,"Chưa nghe rõ giọng nói",sizeof error);
    state=State::Failed;vTaskDelete(nullptr);return;
  }
  uint32_t pcmLen=recorded*2;
  Bin::writeWavHeader(wav,pcmLen,16000);
  size_t totalWav=44+pcmLen;

  // 2. Send WAV to AI server.
  state=State::Thinking;
  stopReq=false;
  char endpoint[120];
  snprintf(endpoint,sizeof endpoint,"%s/v1/voice",job->ai.url);
  esp_http_client_config_t cfg={};
  cfg.url=endpoint;
  if(!strncmp(endpoint,"https://",8))cfg.crt_bundle_attach=esp_crt_bundle_attach;
  cfg.timeout_ms=28000;
  cfg.buffer_size=4096;
  cfg.buffer_size_tx=2048;
  cfg.method=HTTP_METHOD_POST;
  auto c=esp_http_client_init(&cfg);
  if(!c){
    free(wav);delete job;
    strlcpy(error,"Không thể kết nối máy chủ AI",sizeof error);
    state=State::Failed;vTaskDelete(nullptr);return;
  }
  esp_http_client_set_header(c,"Content-Type","audio/wav");
  esp_http_client_set_header(c,"User-Agent","BinDesk-Voice/2.0");
  esp_http_client_set_header(c,"X-Bin-Persona",Bin::personaIds[job->ai.persona%Bin::personaCount]);
  esp_http_client_set_header(c,"X-Bin-Voice",Bin::voiceIds[job->ai.voice%Bin::voiceCount]);
  if(job->ai.token[0]){
    char auth[80];snprintf(auth,sizeof auth,"Bearer %s",job->ai.token);
    esp_http_client_set_header(c,"Authorization",auth);
  }
  if(job->ai.custom[0]){
    char b64[240]{};
    Bin::base64Encode(reinterpret_cast<const uint8_t*>(job->ai.custom),strlen(job->ai.custom),b64,sizeof b64);
    esp_http_client_set_header(c,"X-Bin-Prompt",b64);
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
            if(hdr.cmdLen)cmdPending=true;
            ok=true;
            state=State::Speaking;
            // 3. Stream 16kHz 16-bit mono PCM directly to ES8311 DAC.
            if(hdr.pcmBytes>0&&Sound::volume>0&&Sound::active){
              int16_t mono[512]{},stereo[1024]{};
              uint32_t left=hdr.pcmBytes;
              int scale=Sound::volume;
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
            speakLevel=0;
          }
        }
      }
    }
    esp_http_client_close(c);
  }
  esp_http_client_cleanup(c);
  if(wav)free(wav);
  delete job;
  if(cancelReq.load()){state=State::Idle;}
  else if(ok){state=State::Done;}
  else{strlcpy(error,err,sizeof error);state=State::Failed;}
  vTaskDelete(nullptr);
}

inline bool start(const Bin::AiSettings &ai,const char *context){
  State st=state.load();
  if(st==State::Listening||st==State::Thinking||st==State::Speaking)return false;
  if(!ai.url[0]){
    strlcpy(error,"Chưa nhập địa chỉ máy chủ AI",sizeof error);
    state=State::Failed;return false;
  }
  auto *job=new (std::nothrow) Job{};
  if(!job){
    strlcpy(error,"Thiếu bộ nhớ",sizeof error);
    state=State::Failed;return false;
  }
  job->ai=ai;
  strlcpy(job->context,context?context:"",sizeof job->context);
  stopReq=false;cancelReq=false;cmdPending=false;
  micLevel=0;speakLevel=0;recMs=0;
  userText[0]=replyText[0]=cmdText[0]=error[0]=0;
  state=State::Listening;
  if(xTaskCreate(voiceTask,"bin_voice",14336,job,2,nullptr)!=pdPASS){
    delete job;state=State::Idle;return false;
  }
  return true;
}
inline void stopEarly(){stopReq=true;}
inline void cancel(){cancelReq=true;stopReq=true;}
inline bool active(){
  State st=state.load();
  return st==State::Listening||st==State::Thinking||st==State::Speaking;
}
}
