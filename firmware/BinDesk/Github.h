#pragma once
// Direct GitHub Releases check and OTA download over HTTPS.
// Requires the repository to be public and the device to have paired a signing key.
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <atomic>
#include <new>
#include <strings.h>
#include <time.h>
#include "Ota.h"
namespace Github {
constexpr const char *UP_TO_DATE="Bin đã ở phiên bản mới nhất";
constexpr const char *REPO="Bin308/BinDesk";
enum class State { Idle, Checking, Downloading, Done, UpToDate, Failed };
std::atomic<State> state{State::Idle};
std::atomic<uint32_t> latestRelease{0};
char latestTag[20]{},error[96]{};
struct Redirect { char url[1536]{}; };
inline esp_err_t onEvent(esp_http_client_event_t *evt){
  if(evt->event_id==HTTP_EVENT_ON_HEADER&&evt->user_data&&evt->header_key&&evt->header_value&&
     strcasecmp(evt->header_key,"Location")==0){
    auto *r=static_cast<Redirect*>(evt->user_data);
    strlcpy(r->url,evt->header_value,sizeof(r->url));
  }
  return ESP_OK;
}
// Query github.com/<repo>/releases/latest without following redirects.
// Avoids the GitHub REST API rate limit and reads only HTTP headers.
inline const char *checkLatest(uint32_t &release,char *tag,size_t tagSize){
  if(time(nullptr)<1735689600)return "Hãy đồng bộ giờ trước";
  auto *redir=new (std::nothrow) Redirect{};
  if(!redir)return "Thiếu bộ nhớ";
  char url[128];
  snprintf(url,sizeof url,"https://github.com/%s/releases/latest",REPO);
  esp_http_client_config_t cfg={};
  cfg.url=url;
  cfg.crt_bundle_attach=esp_crt_bundle_attach;
  cfg.timeout_ms=12000;
  cfg.disable_auto_redirect=true;
  cfg.buffer_size=2048;
  cfg.buffer_size_tx=1024;
  cfg.event_handler=onEvent;
  cfg.user_data=redir;
  auto c=esp_http_client_init(&cfg);
  if(!c){delete redir;return "Không thể tạo kết nối";}
  esp_http_client_set_header(c,"User-Agent","BinDesk-OTA");
  int status=0;
  if(esp_http_client_open(c,0)==ESP_OK){
    esp_http_client_fetch_headers(c);
    status=esp_http_client_get_status_code(c);
    esp_http_client_close(c);
  }
  esp_http_client_cleanup(c);
  bool ok=(status==301||status==302||status==307||status==308)&&
          Package::parseTag(redir->url,release,tag,tagSize);
  delete redir;
  if(ok)return nullptr;
  return status==404?"Chưa có bản phát hành":"Không kiểm tra được GitHub";
}
inline const char *downloadLatest(){
  if(time(nullptr)<1735689600)return "Hãy đồng bộ giờ trước";
  if(!Ota::hasKey())return "Cần ghép khóa qua tệp OTA";
  uint32_t rel=0;char tag[20]{};
  if(const char *err=checkLatest(rel,tag,sizeof tag))return err;
  if(rel>BIN_RELEASE){strlcpy(latestTag,tag,sizeof latestTag);latestRelease=rel;}
  if(rel<=BIN_RELEASE)return UP_TO_DATE;
  auto *cur=new (std::nothrow) Redirect{};
  auto *next=new (std::nothrow) Redirect{};
  if(!cur||!next){delete cur;delete next;return "Thiếu bộ nhớ";}
  snprintf(cur->url,sizeof cur->url,
           "https://github.com/%s/releases/download/%s/BinDesk_ES3C40P_%s_OTA.bin",REPO,tag,tag);
  const char *result="Không tải được gói từ GitHub";
  for(int hop=0;hop<3;hop++){
    if(!Package::validAssetUrl(cur->url)){result="Địa chỉ tải không hợp lệ";break;}
    next->url[0]=0;
    esp_http_client_config_t cfg={};
    cfg.url=cur->url;
    cfg.crt_bundle_attach=esp_crt_bundle_attach;
    cfg.timeout_ms=18000;
    cfg.disable_auto_redirect=true;
    cfg.buffer_size=4096;
    cfg.buffer_size_tx=2048;
    cfg.event_handler=onEvent;
    cfg.user_data=next;
    auto c=esp_http_client_init(&cfg);
    if(!c){result="Không thể tạo kết nối";break;}
    esp_http_client_set_header(c,"User-Agent","BinDesk-OTA");
    int status=0;int64_t size=-1;
    if(esp_http_client_open(c,0)==ESP_OK){
      size=esp_http_client_fetch_headers(c);
      status=esp_http_client_get_status_code(c);
      if(status==200&&size>224&&size<=6291680){
        auto readAll=[&](uint8_t *p,size_t n){
          while(n){
            int got=esp_http_client_read(c,(char*)p,n);
            if(got<=0)return false;
            p+=got;n-=got;
          }
          return true;
        };
        result=Ota::stage(size_t(size),readAll,true);
        esp_http_client_close(c);
        esp_http_client_cleanup(c);
        break;
      }
      esp_http_client_close(c);
    }
    esp_http_client_cleanup(c);
    if((status==301||status==302||status==307||status==308)&&next->url[0]){
      Redirect *tmp=cur;cur=next;next=tmp;continue;
    }
    if(status==404)result="Không thấy tệp OTA trên GitHub";
    break;
  }
  delete cur;delete next;
  return result;
}
inline void checkTask(void*){
  uint32_t rel=0;char tag[20]{};
  if(!checkLatest(rel,tag,sizeof tag)&&rel>BIN_RELEASE){
    strlcpy(latestTag,tag,sizeof latestTag);
    latestRelease=rel;
  }
  state=State::Idle;
  vTaskDelete(nullptr);
}
inline void downloadTask(void*){
  Ota::percent=0;
  const char *err=downloadLatest();
  if(!err){state=State::Done;}
  else if(!strcmp(err,UP_TO_DATE)){state=State::UpToDate;}
  else{strlcpy(error,err,sizeof error);state=State::Failed;}
  vTaskDelete(nullptr);
}
inline bool startCheck(){
  State expected=State::Idle;
  if(!state.compare_exchange_strong(expected,State::Checking))return false;
  if(xTaskCreate(checkTask,"gh_chk",10240,nullptr,1,nullptr)!=pdPASS){state=State::Idle;return false;}
  return true;
}
inline bool startDownload(){
  State expected=State::Idle;
  if(!state.compare_exchange_strong(expected,State::Downloading))return false;
  if(xTaskCreate(downloadTask,"gh_ota",12288,nullptr,1,nullptr)!=pdPASS){state=State::Idle;return false;}
  return true;
}
}
