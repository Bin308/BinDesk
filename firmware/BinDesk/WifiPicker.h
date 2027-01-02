#pragma once
#include <atomic>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace Bin {
// The UI prepares the list before starting HTTP. While the portal is open only
// its single HTTP task owns the picker. The LCD reads just the atomic count.
struct WifiPicker {
  enum class Status { Ready, Pending, Empty, Failed };
  enum class State { Idle, Active, Retry, Passive };
  static constexpr unsigned limit=64;
  static constexpr uint32_t ttlMs=90000;
  static constexpr int scanning=-1,failed=-2;
  std::atomic<int> count{0};
  char rows[limit*41+1]{};
  State state=State::Idle;
  uint32_t updated=0,retryAt=0;

  void clear(){
    state=State::Idle;updated=retryAt=0;count=0;
    memset(rows,0,sizeof rows);
  }

  // Arduino returns records in descending RSSI order. Keep the strongest
  // occurrence of a name, excluding hidden SSIDs and text delimiters.
  template<class Radio> int collect(Radio &radio,int total,uint32_t now){
    size_t used=0;
    int names=0;
    rows[0]=0;
    for(int i=0;i<total&&i<256&&names<int(limit);i++){
      auto ssid=radio.wifi.SSID(uint8_t(i));
      auto name=ssid.c_str();
      if(!name||!*name||strlen(name)>32||strpbrk(name,"\r\n\t"))continue;
      char key[35];
      snprintf(key,sizeof key,"\t%s\n",name);
      if(strstr(rows,key))continue;
      int n=snprintf(rows+used,sizeof rows-used,"%d\t%d\t%s\n",
        int(radio.wifi.RSSI(uint8_t(i))),radio.wifi.encryptionType(uint8_t(i))==0?0:1,name);
      if(n<=0||size_t(n)>=sizeof rows-used){rows[used]=0;break;}
      used+=n;++names;
    }
    radio.wifi.scanDelete();
    updated=now;
    count=total<0?failed:names;
    return count.load();
  }

  template<class Radio> void prepare(Radio &radio){
    clear();
    if(!radio.wifi.STA.begin(false)){count=failed;return;}
    // No phone is connected yet. Bound the wait even if a driver event is lost.
    radio.wifi.setScanTimeout(3500);
    int result=radio.wifi.scanNetworks(false,false,false,160);
    if(result<0)radio.cancelScan();
    collect(radio,result,radio.now());
    radio.wifi.setScanTimeout(5500);
  }

  template<class Radio> Status request(Radio &radio,bool refresh){
    uint32_t now=radio.now();
    int result;
    if(state==State::Idle){
      if(!refresh&&count>0&&uint32_t(now-updated)<ttlMs)return Status::Ready;
      state=State::Active;count=scanning;
      result=radio.startScan(false);
    }else if(state==State::Retry){
      if(int32_t(now-retryAt)<0)return Status::Pending;
      state=State::Passive;
      result=radio.startScan(true);
    }else{
      result=radio.wifi.scanComplete();
      if(result==failed)radio.cancelScan();
    }
    if(result==scanning)return Status::Pending;
    int n=collect(radio,result,now);
    if(n<=0&&state==State::Active){
      // Allow a just-started interface to settle. Listen for beacons once
      // if the active scan failed or returned no usable names.
      state=State::Retry;retryAt=now+450;count=scanning;
      return Status::Pending;
    }
    state=State::Idle;
    return n>0?Status::Ready:n==0?Status::Empty:Status::Failed;
  }

  template<class Radio> void close(Radio &radio){
    if(state==State::Active||state==State::Passive){
      if(radio.wifi.scanComplete()<0)radio.cancelScan();
      radio.wifi.scanDelete();
    }
    clear();
  }
};
}
