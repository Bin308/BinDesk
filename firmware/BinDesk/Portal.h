#pragma once
#include <esp_http_server.h>
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <esp_wifi.h>
#include "Web.h"
#include "Github.h"
#include "DeskTools.h"
#include "Settings.h"
#include "WifiPicker.h"
#include "VoiceProto.h"
#include "Memory.h"
namespace Portal {
enum class Event { Idle, Busy, UpToDate, Settings, PromptGet, PromptSet, MemGet, MemSet, Wifi, Rotate, Desk, Display, Ai, AiPrefs, Beep, Staged, Failed, Close };
std::atomic<Event> action{Event::Idle};
std::atomic<bool> accepting{false};
httpd_handle_t server=nullptr;
bool direct=false;
char pin[12]{},ssid[33]{},password[64]{},error[96]{},info[96]{};
Bin::DeskSettings desk{};
Bin::DevicePrefs dev{};
Bin::AiSettings ai{};
Bin::AiPrefs aiPrefs{};
char *promptBuf=nullptr; // 16 KB PSRAM buffer owned by UI task during apply()
char *memBuf=nullptr;    // 4 KB PSRAM buffer for long-term user memories
int brightness=65;
int failures=0;
// The HTTP task exchanges requests with the UI task through action. Only
// the UI task reads or changes device settings, including on-screen edits.
char settings[720]{},patch[360]{};
int previewVolume=0;
enum class Result { Saved, Invalid, Failed };
Result result=Result::Failed;
void complete(Result status){
  result=status;
  action=Event::Idle;
}
void readSettings(){
  snprintf(settings,sizeof settings,
    "DESK\t%s\t%.6f\t%.6f\t%d\t%u\t%u\t%u\t%u\t%d\t%u\t%u\t%u\n"
    "DISP\t%d\t%u\t%u\t%u\t%s\n"
    "AI\t%s\t%d\t%u\t%u\t%s\n"
    "PREF\t%u\t%u\t%u\t%u",
    desk.city,double(desk.lat),double(desk.lon),int(desk.alarmOn),unsigned(desk.alarmHour),
    unsigned(desk.alarmMin),unsigned(desk.waterMins),unsigned(desk.restMins),int(desk.nightOn),
    unsigned(desk.nightStart),unsigned(desk.nightEnd),unsigned(desk.nightLight),brightness,
    unsigned(dev.volume),unsigned(dev.theme),unsigned(dev.homeStyle),info,
    ai.url,ai.token[0]?1:0,unsigned(ai.persona),unsigned(ai.voice),"",
    unsigned(aiPrefs.memoryOn),unsigned(aiPrefs.micSens),unsigned(aiPrefs.micMute),unsigned(aiPrefs.greetOn));
  complete(Result::Saved);
}
esp_err_t reply(httpd_req_t* r,const char *msg,const char *status="200 OK",bool html=false){
  httpd_resp_set_status(r,status);
  httpd_resp_set_type(r,html?"text/html; charset=utf-8":"text/plain; charset=utf-8");
  httpd_resp_set_hdr(r,"Cache-Control","no-store");
  httpd_resp_set_hdr(r,"X-Frame-Options","DENY");
  httpd_resp_set_hdr(r,"X-Content-Type-Options","nosniff");
  httpd_resp_set_hdr(r,"Referrer-Policy","no-referrer");
  return httpd_resp_sendstr(r,msg);
}
esp_err_t apply(httpd_req_t *r,Event event,const char *success){
  action=event;
  uint32_t started=millis();
  while(accepting&&action==event&&millis()-started<4000)delay(5);
  if(!accepting||action!=Event::Idle)
    return reply(r,"Chưa xác nhận được. Hãy tải lại cài đặt.","503 Service Unavailable");
  if(result==Result::Invalid)return reply(r,"Cài đặt không hợp lệ.","400 Bad Request");
  if(result==Result::Failed){
    if(event==Event::Beep)return reply(r,"Không phát được âm thử.","500 Internal Server Error");
    if(event==Event::PromptSet||event==Event::PromptGet)
      return reply(r,"Không ghi được mô tả dài vào bộ nhớ Bin. Hãy khởi động lại Bin rồi thử lại.","500 Internal Server Error");
    if(event==Event::MemSet||event==Event::MemGet)
      return reply(r,"Không truy cập được ký ức trên bộ nhớ Bin.","500 Internal Server Error");
    return reply(r,"Không lưu được cài đặt.","500 Internal Server Error");
  }
  return reply(r,success);
}
bool receive(httpd_req_t *r,uint8_t* buf,size_t n){
  while(n){int got=httpd_req_recv(r,(char*)buf,n);if(got<=0)return false;
    buf+=got;n-=got;}
  return true;
}
bool validURL(const char* s){
  if(strncmp(s,"https://",8))return false;
  auto tail=strstr(s+8,".workers.dev/");if(!tail||tail==s+8)return false;
  for(auto a=s+8;a<tail;a++)if(!isalnum((uint8_t)*a)&&*a!='-'&&*a!='.')return false;
  const char *key=tail+13;
  if(strlen(key)!=48)return false;
  while(*key)if(!isxdigit((uint8_t)*key++))return false;
  return true;
}
const char *download(const char *url){
  if(!strcmp(url,"github"))return Github::downloadLatest();
  if(!validURL(url))return "Sai địa chỉ cổng tải";
  if(time(nullptr)<1735689600)return "Hãy đồng bộ giờ trước";
  esp_http_client_config_t cfg={};cfg.url=url;cfg.crt_bundle_attach=esp_crt_bundle_attach;
  cfg.timeout_ms=14000;cfg.disable_auto_redirect=true;cfg.buffer_size=4096;
  auto c=esp_http_client_init(&cfg);if(!c)return "Không thể tạo kết nối";
  const char *result="Không tải được gói qua HTTPS";
  if(esp_http_client_open(c,0)==ESP_OK){
    int64_t size=esp_http_client_fetch_headers(c);
    if(esp_http_client_get_status_code(c)==200&&size>224&&size<=6291680)
      result=Ota::stage(size,[&](uint8_t*p,size_t n){return esp_http_client_read_response(c,(char*)p,n)==int(n);},true);
    esp_http_client_close(c);
  }
  esp_http_client_cleanup(c);
  return result;
}
// Use Arduino's scan API end-to-end so there is a single owner of the results.
struct SetupRadio {
  WiFiClass &wifi=WiFi;
  uint32_t now(){return millis();}
  int startScan(bool passive){
    if(!wifi.STA.begin(false)||wifi.getMode()!=WIFI_AP_STA)return WIFI_SCAN_FAILED;
    wifi.setScanTimeout(5500);
    return wifi.scanNetworks(true,false,passive,passive?260:160);
  }
  void cancelScan(){esp_wifi_scan_stop();}
} radio;
Bin::WifiPicker picker;
static_assert(WIFI_SCAN_RUNNING==Bin::WifiPicker::scanning&&WIFI_SCAN_FAILED==Bin::WifiPicker::failed);
esp_err_t scanNetworks(httpd_req_t *r,const char *command){
  bool refresh=!strcmp(command,"refresh")||!strcmp(command,"1");
  if(!refresh&&strcmp(command,"auto")&&strcmp(command,"poll"))
    return reply(r,"Lệnh dò không hợp lệ.","400 Bad Request");
  using Status=Bin::WifiPicker::Status;
  switch(picker.request(radio,refresh)){
    case Status::Ready:return reply(r,picker.rows);
    case Status::Pending:return reply(r,"Đang dò Wi-Fi…","202 Accepted");
    case Status::Empty:return reply(r,"");
    default:return reply(r,"Bin chưa quét được Wi-Fi. Hãy bấm Dò lại hoặc nhập tên mạng.","503 Service Unavailable");
  }
}
esp_err_t handle(httpd_req_t *r){
  if(!accepting)return ESP_FAIL;
  if(r->method==HTTP_GET){
    if(!strcmp(r->uri,"/mode"))return reply(r,direct?"ap":"lan");
    if(!strcmp(r->uri,"/desk")||!strcmp(r->uri,"/display"))
      return reply(r,"Hãy tải lại trang quản lý.","404 Not Found");
    if(strcmp(r->uri,"/settings")&&strcmp(r->uri,"/prompt")&&strcmp(r->uri,"/memory"))return reply(r,PORTAL,"200 OK",true);
  }
  char code[10]{};
  if(httpd_req_get_hdr_value_str(r,"X-Bin-Pin",code,sizeof code)!=ESP_OK||!pin[0]||strcmp(code,pin)){
    if(++failures>=5){accepting=false;action=Event::Close;}
    reply(r,"Sai PIN hoặc phiên đã đóng.","403 Forbidden");return ESP_FAIL;
  }
  if(action!=Event::Idle||Github::state!=Github::State::Idle){reply(r,"Bin đang bận.","409 Conflict");return ESP_FAIL;}
  if(r->method==HTTP_GET){
    if(!strcmp(r->uri,"/prompt")){
      if(!promptBuf)return reply(r,"Thiếu bộ nhớ.","500 Internal Server Error");
      return apply(r,Event::PromptGet,promptBuf);
    }
    if(!strcmp(r->uri,"/memory")){
      if(!memBuf)return reply(r,"Thiếu bộ nhớ.","500 Internal Server Error");
      return apply(r,Event::MemGet,memBuf);
    }
    return apply(r,Event::Settings,settings);
  }
  size_t n=r->content_len;
  if(!strcmp(r->uri,"/prompt")){
    if(!promptBuf)return reply(r,"Thiếu bộ nhớ.","500 Internal Server Error");
    if(n>Bin::maxPersonaBytes)return reply(r,"Mô tả quá 16.000 byte.","400 Bad Request");
    if(n&&!receive(r,(uint8_t*)promptBuf,n))return reply(r,"Gián đoạn khi gửi mô tả.","400 Bad Request");
    promptBuf[n]=0;
    return apply(r,Event::PromptSet,"Đã lưu mô tả tính cách.");
  }
  if(!strcmp(r->uri,"/memory")){
    if(!memBuf)return reply(r,"Thiếu bộ nhớ.","500 Internal Server Error");
    if(n>Bin::MemoryStore::maxTotalBytes)return reply(r,"Ký ức vượt quá giới hạn.","400 Bad Request");
    if(n&&!receive(r,(uint8_t*)memBuf,n))return reply(r,"Gián đoạn khi cập nhật ký ức.","400 Bad Request");
    memBuf[n]=0;
    return apply(r,Event::MemSet,"Đã cập nhật ký ức của Bin.");
  }
  bool upload=!strcmp(r->uri,"/ota");
  char data[360]{};
  if(!upload&&(!n||n>=sizeof data||!receive(r,(uint8_t*)data,n)||strlen(data)!=n))
    return reply(r,"Dữ liệu không hợp lệ","400 Bad Request");
  if(!strcmp(r->uri,"/scan")&&direct)return scanNetworks(r,data);
  if(!strcmp(r->uri,"/wifi")&&direct){
    char *pass=strchr(data,'\n');if(!pass)return reply(r,"Thiếu tên mạng","400 Bad Request");
    *pass++=0;
    if(!data[0]||strlen(data)>32||strlen(pass)>63||(strlen(pass)&&strlen(pass)<8)||strchr(pass,'\n'))
      return reply(r,"Kiểm tra lại Wi-Fi","400 Bad Request");
    strlcpy(ssid,data,sizeof ssid);strlcpy(password,pass,sizeof password);
    auto rc=reply(r,"Xem kết quả kết nối trên Bin. Điện thoại có thể ngắt kết nối với điểm phát của Bin.");
    action=Event::Wifi;return rc;
  }
  if(!strcmp(r->uri,"/clock")){
    time_t t=strtoll(data,nullptr,10);
    if(t<1704067200||t>4102444799LL)return reply(r,"Ngày không hợp lệ","400 Bad Request");
    timeval tv={t,0};settimeofday(&tv,nullptr);return reply(r,"Đã đồng bộ giờ.");
  }
  if(!strcmp(r->uri,"/rotate")){action=Event::Rotate;return reply(r,"Đã yêu cầu xoay màn hình.");}
  if(!strcmp(r->uri,"/beep")){
    if(!Bin::readSetting(data,previewVolume,0,100))return reply(r,"Sai âm lượng.","400 Bad Request");
    if(!previewVolume)return reply(r,"Âm lượng 0% – đang tắt tiếng.");
    return apply(r,Event::Beep,"Đã phát âm thử trên Bin.");
  }
  if(!strcmp(r->uri,"/display")||!strcmp(r->uri,"/desk")||!strcmp(r->uri,"/ai")||!strcmp(r->uri,"/aiprefs")){
    strlcpy(patch,data,sizeof patch);
    if(!strcmp(r->uri,"/display"))return apply(r,Event::Display,"Đã lưu cài đặt hiển thị và âm lượng.");
    if(!strcmp(r->uri,"/ai"))return apply(r,Event::Ai,"Đã lưu cài đặt trợ lý AI.");
    if(!strcmp(r->uri,"/aiprefs"))return apply(r,Event::AiPrefs,"Đã lưu tùy chọn trí nhớ và micro.");
    return apply(r,Event::Desk,"Đã lưu cài đặt tiện ích.");
  }
  if(upload||(!direct&&!strcmp(r->uri,"/check"))){
    Event expected=Event::Idle;
    if(!accepting||!action.compare_exchange_strong(expected,Event::Busy))return ESP_FAIL;
    Ota::percent=0;
    const char *err=upload?Ota::stage(n,[&](uint8_t*p,size_t len){return receive(r,p,len);},false):download(data);
    if(err&&!strcmp(err,Github::UP_TO_DATE)){action=Event::UpToDate;return reply(r,err);}
    if(err){strlcpy(error,err,sizeof error);reply(r,err,"422 Unprocessable Content");action=Event::Failed;return ESP_FAIL;}
    char out[150];snprintf(out,sizeof out,"Mã %s. Đối chiếu với CONFIRM.txt và xác nhận trên Bin.",Ota::fingerprint);
    auto rc=reply(r,out);action=Event::Staged;return rc;
  }
  return reply(r,"Không có chức năng này","404 Not Found");
}
void stop(){
  accepting=false;
  if(server)httpd_stop(server);
  if(direct)picker.close(radio);
  server=nullptr;action=Event::Idle;pin[0]=0;
}
bool start(const char *code,bool ap){
  if(server)stop();
  failures=0;direct=ap;strlcpy(pin,code,sizeof pin);
  httpd_config_t config=HTTPD_DEFAULT_CONFIG();
  config.stack_size=16384;config.max_open_sockets=3;config.lru_purge_enable=true;
  config.recv_wait_timeout=6;config.send_wait_timeout=6;config.uri_match_fn=httpd_uri_match_wildcard;
  if(httpd_start(&server,&config)!=ESP_OK){server=nullptr;return false;}
  for(auto method:{HTTP_GET,HTTP_POST}){
    httpd_uri_t route={};route.uri="/*";route.method=method;route.handler=handle;
    if(httpd_register_uri_handler(server,&route)!=ESP_OK){stop();return false;}
  }
  accepting=true;return true;
}
}
