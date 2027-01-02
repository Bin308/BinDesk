#pragma once
#include <esp_http_server.h>
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <esp_wifi.h>
#include "Web.h"
#include "Github.h"
#include "DeskTools.h"
#include "Theme.h"
namespace Portal {
enum class Event { Idle, Busy, Wifi, Rotate, Desk, Display, Beep, Staged, Failed, Close };
std::atomic<Event> action{Event::Idle};
std::atomic<bool> accepting{false};
httpd_handle_t server=nullptr;
bool direct=false;
char pin[12]{},ssid[33]{},password[64]{},error[96]{},info[96]{};
Bin::DeskSettings desk{};
Bin::DevicePrefs dev{};
int brightness=65;
int failures=0;
esp_err_t reply(httpd_req_t* r,const char *msg,const char *status="200 OK",bool html=false){
  httpd_resp_set_status(r,status);
  httpd_resp_set_type(r,html?"text/html; charset=utf-8":"text/plain; charset=utf-8");
  httpd_resp_set_hdr(r,"Cache-Control","no-store");
  httpd_resp_set_hdr(r,"X-Frame-Options","DENY");
  httpd_resp_set_hdr(r,"X-Content-Type-Options","nosniff");
  httpd_resp_set_hdr(r,"Referrer-Policy","no-referrer");
  return httpd_resp_sendstr(r,msg);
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
// Run one scan at a time on the HTTP server task, separate from the display loop.
// Use a bounded text response. Never return BSSIDs, saved profiles or passwords.
esp_err_t scanNetworks(httpd_req_t *r){
  wifi_mode_t mode;
  const char *failed="Chưa dò được Wi-Fi. Thử lại hoặc nhập tên mạng.";
  if(esp_wifi_get_mode(&mode)!=ESP_OK||mode!=WIFI_MODE_APSTA)
    return reply(r,failed,"503 Service Unavailable");
  constexpr size_t limit=64;
  char networks[limit*41+1]{};
  size_t used=0;
  uint16_t count=0;
  bool ok=esp_wifi_scan_start(nullptr,true)==ESP_OK && esp_wifi_scan_get_ap_num(&count)==ESP_OK;
  for(uint16_t i=0;ok && i<count && i<limit;++i){
    wifi_ap_record_t ap{};
    if(esp_wifi_scan_get_ap_record(&ap)!=ESP_OK){ok=false;break;}
    ap.ssid[32]=0;
    const char *name=reinterpret_cast<const char*>(ap.ssid);
    if(!*name || strpbrk(name,"\r\n\t"))continue;
    int n=snprintf(networks+used,sizeof networks-used,"%d\t%d\t%s\n",int(ap.rssi),ap.authmode==WIFI_AUTH_OPEN?0:1,name);
    if(n<0 || size_t(n)>=sizeof networks-used){ok=false;break;}
    used+=n;
  }
  esp_wifi_clear_ap_list();
  return ok?reply(r,networks):reply(r,failed,"503 Service Unavailable");
}
esp_err_t handle(httpd_req_t *r){
  if(!accepting)return ESP_FAIL;
  if(r->method==HTTP_GET){
    if(!strcmp(r->uri,"/mode"))return reply(r,direct?"ap":"lan");
    if(!strcmp(r->uri,"/desk")){
      char out[192];
      snprintf(out,sizeof out,"DESK\t%s\t%.4f\t%.4f\t%d\t%u\t%u\t%u\t%u\t%d\t%u\t%u\t%u",
        desk.city,double(desk.lat),double(desk.lon),int(desk.alarmOn),
        unsigned(desk.alarmHour),unsigned(desk.alarmMin),
        unsigned(desk.waterMins),unsigned(desk.restMins),
        int(desk.nightOn),unsigned(desk.nightStart),unsigned(desk.nightEnd),unsigned(desk.nightLight));
      return reply(r,out);
    }
    if(!strcmp(r->uri,"/display")){
      char out[160];
      snprintf(out,sizeof out,"DISP\t%d\t%u\t%u\t%u\t%s",
        brightness,unsigned(dev.volume),unsigned(dev.theme),unsigned(dev.homeStyle),info);
      return reply(r,out);
    }
    return reply(r,PORTAL,"200 OK",true);
  }
  char code[10]{};
  if(httpd_req_get_hdr_value_str(r,"X-Bin-Pin",code,sizeof code)!=ESP_OK||!pin[0]||strcmp(code,pin)){
    if(++failures>=5){accepting=false;action=Event::Close;}
    reply(r,"Sai PIN hoặc phiên đã đóng.","403 Forbidden");return ESP_FAIL;
  }
  if(action!=Event::Idle||Github::state!=Github::State::Idle){reply(r,"Bin đang bận.","409 Conflict");return ESP_FAIL;}
  size_t n=r->content_len;
  bool upload=!strcmp(r->uri,"/ota");
  char data[225]{};
  if(!upload&&(!n||n>=sizeof data||!receive(r,(uint8_t*)data,n)||strlen(data)!=n))
    return reply(r,"Dữ liệu không hợp lệ","400 Bad Request");
  if(!strcmp(r->uri,"/scan")&&direct)return scanNetworks(r);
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
  if(!strcmp(r->uri,"/beep")){action=Event::Beep;return reply(r,"Đã phát âm thử trên Bin.");}
  if(!strcmp(r->uri,"/display")){
    char *f[4]{};char *p=data;int nf=0;
    while(nf<4){f[nf++]=p;char *t=strchr(p,'\t');if(!t)break;*t=0;p=t+1;}
    if(nf!=4)return reply(r,"Dữ liệu hiển thị không hợp lệ","400 Bad Request");
    brightness=Bin::clampInt(atoi(f[0]),10,100);
    Bin::DevicePrefs next=dev;
    next.volume=uint8_t(Bin::clampInt(atoi(f[1]),0,100));
    next.theme=uint8_t(atoi(f[2]));
    next.homeStyle=uint8_t(atoi(f[3]));
    Bin::clampDevice(next);
    dev=next;action=Event::Display;
    return reply(r,"Đã áp dụng màu sắc, độ sáng và âm lượng.");
  }
  if(!strcmp(r->uri,"/desk")){
    char *fields[12]{};
    char *p=data;int nf=0;
    while(nf<12){
      fields[nf++]=p;
      char *t=strchr(p,'\t');
      if(!t)break;
      *t=0;p=t+1;
    }
    if(nf!=12||!fields[0][0]||strlen(fields[0])>=sizeof(desk.city))
      return reply(r,"Cài đặt tiện ích không hợp lệ","400 Bad Request");
    Bin::DeskSettings next=desk;
    strlcpy(next.city,fields[0],sizeof next.city);
    next.lat=strtof(fields[1],nullptr);
    next.lon=strtof(fields[2],nullptr);
    next.alarmOn=atoi(fields[3])!=0;
    next.alarmHour=uint8_t(atoi(fields[4]));
    next.alarmMin=uint8_t(atoi(fields[5]));
    next.waterMins=uint8_t(atoi(fields[6]));
    next.restMins=uint8_t(atoi(fields[7]));
    next.nightOn=atoi(fields[8])!=0;
    next.nightStart=uint8_t(atoi(fields[9]));
    next.nightEnd=uint8_t(atoi(fields[10]));
    next.nightLight=uint8_t(atoi(fields[11]));
    Bin::clampSettings(next);
    desk=next;action=Event::Desk;
    return reply(r,"Đã lưu cài đặt tiện ích.");
  }
  if(upload||(!direct&&!strcmp(r->uri,"/check"))){
    Event expected=Event::Idle;
    if(!accepting||!action.compare_exchange_strong(expected,Event::Busy))return ESP_FAIL;
    Ota::percent=0;
    const char *err=upload?Ota::stage(n,[&](uint8_t*p,size_t len){return receive(r,p,len);},false):download(data);
    if(err){strlcpy(error,err,sizeof error);reply(r,err,"422 Unprocessable Content");action=Event::Failed;return ESP_FAIL;}
    char out[150];snprintf(out,sizeof out,"Mã %s. Đối chiếu với CONFIRM.txt và xác nhận trên Bin.",Ota::fingerprint);
    auto rc=reply(r,out);action=Event::Staged;return rc;
  }
  return reply(r,"Không có chức năng này","404 Not Found");
}
void stop(){
  accepting=false;
  if(server)httpd_stop(server);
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
