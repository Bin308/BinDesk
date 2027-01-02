#pragma once
// Background Open-Meteo HTTPS weather fetcher.
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <atomic>
#include <new>
#include <stdio.h>
#include <time.h>
#include "DeskTools.h"
namespace Weather {
std::atomic<bool> busy{false};
std::atomic<bool> ready{false};
std::atomic<bool> failed{false};
Bin::WeatherData latest{};
struct Req { float lat, lon; };
inline void fetchTask(void *arg){
  Req *req=static_cast<Req*>(arg);
  float lat=req->lat, lon=req->lon;
  delete req;
  bool ok=false;
  if(time(nullptr)>=1735689600){
    char url[240];
    snprintf(url,sizeof url,
      "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
      "&current=temperature_2m,relative_humidity_2m,weather_code"
      "&daily=temperature_2m_max,temperature_2m_min&timezone=Asia%%2FBangkok&forecast_days=1",
      double(lat),double(lon));
    char *buf=new (std::nothrow) char[2048];
    if(buf){
      esp_http_client_config_t cfg={};
      cfg.url=url;
      cfg.crt_bundle_attach=esp_crt_bundle_attach;
      cfg.timeout_ms=10000;
      cfg.buffer_size=2048;
      auto c=esp_http_client_init(&cfg);
      if(c){
        esp_http_client_set_header(c,"User-Agent","BinDesk");
        if(esp_http_client_open(c,0)==ESP_OK){
          esp_http_client_fetch_headers(c);
          if(esp_http_client_get_status_code(c)==200){
            int total=0;
            while(total<2047){
              int n=esp_http_client_read(c,buf+total,2047-total);
              if(n<=0)break;
              total+=n;
            }
            buf[total]=0;
            Bin::WeatherData parsed{};
            if(Bin::parseOpenMeteo(buf,parsed)){latest=parsed;ok=true;}
          }
          esp_http_client_close(c);
        }
        esp_http_client_cleanup(c);
      }
      delete[] buf;
    }
  }
  // The UI releases busy only after consuming this result, even on failure.
  failed=!ok;
  ready=true;
  vTaskDelete(nullptr);
}
inline bool start(float lat,float lon){
  bool expected=false;
  if(!busy.compare_exchange_strong(expected,true))return false;
  auto *req=new (std::nothrow) Req{lat,lon};
  if(!req){busy=false;return false;}
  if(xTaskCreate(fetchTask,"wx_get",10240,req,1,nullptr)!=pdPASS){
    delete req;busy=false;return false;
  }
  return true;
}
}
