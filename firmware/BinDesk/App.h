#pragma once
#include <esp_psram.h>
namespace Desk {
using Bin::Page;
using Bin::Point;
using Bin::Expr;
using Portal::Event;
using Portal::Result;
using Bin::AlertKind;
AlertKind activeAlert=AlertKind::None;
bool setupWasReady=false,resumeConfirm=false;
uint32_t placeRevision=0,fetchRevision=0;
Bin::Ui ui;
Bin::VoiceSession conversation;
Bin::MemoryStore memory;
Bin::Engine mind;
Bin::ReminderState remind;
Preferences prefs;
Point samples[4]{};
struct WifiProfile {char ssid[33];char pass[64];} saved{};
// One finger. Taps fire on release so a horizontal drag can switch pages instead.
struct Gesture {bool down=false,consumed=false,moved=false,longDone=false;Point start{},last{};uint64_t at=0;} gest;
uint64_t ms(){return esp_timer_get_time()/1000ULL;}
bool paint=true,facePaint=false,dimmed=false,screenOff=false,isTestBoot=false,changing=false,mdns=false,bootHeld=false,fsOk=false;
char *customPrompt=nullptr; // 16 KB PSRAM buffer persisted in SPIFFS /persona.txt
uint64_t started=0,webEnd=0,autoClose=0,checkAt=0,bootAt=0,clockAt=0,retryAt=0,nextTap=0,nextMic=0,nextTry=0,
         lastFrame=0,nextGhCheck=0,washEnd=0,nextWash=0,nextWeather=0,nextChime=0,alertEnd=0,nextVoiceAnim=0,greetUntil=0;
int mask=0,hour=-1,minute=-1,yday=-1,washStep=0,alertChimeKind=0,lastGreetSlot=-1;
int activeBrightness(){
  int base=ui.nightActive?min(ui.brightness,int(ui.desk.nightLight)):ui.brightness;
  return dimmed?max(4,base/(ui.nightActive?2:5)):base;
}
bool saveDesk(){
  Bin::clampSettings(ui.desk);
  if(!ui.nvs||prefs.putBytes("desk12",&ui.desk,sizeof ui.desk)!=sizeof ui.desk){
    ui.desk=Portal::desk;return false;
  }
  if(ui.desk.waterMins!=Portal::desk.waterMins)remind.waterSec=0;
  if(ui.desk.restMins!=Portal::desk.restMins)remind.restSec=0;
  if(!ui.desk.alarmOn)ui.alarm.stop();
  Portal::desk=ui.desk;return true;
}
bool saveDev(){
  Bin::clampDevice(ui.dev);
  Bin::DisplaySettings d{ui.dev,uint8_t(ui.brightness)};
  if(!ui.nvs||prefs.putBytes("dev131",&d,sizeof d)!=sizeof d){
    ui.dev=Portal::dev;ui.brightness=Portal::brightness;return false;
  }
  Sound::setVolume(ui.dev.volume);
  Portal::dev=ui.dev;Portal::brightness=ui.brightness;return true;
}
bool requestWeather(uint64_t now){
  if(!ui.online||Weather::busy)return false;
  paint=true;
  if(!Weather::start(ui.desk.lat,ui.desk.lon)){
    nextWeather=now+60000;ui.weatherFailed=true;return false;
  }
  fetchRevision=placeRevision;ui.weatherBusy=true;nextWeather=now+30ULL*60*1000;return true;
}
bool saveAi(){
  Bin::clampAi(ui.ai);
  if(!ui.nvs||prefs.putBytes("ai20",&ui.ai,sizeof ui.ai)!=sizeof ui.ai){
    ui.ai=Portal::ai;return false;
  }
  Portal::ai=ui.ai;return true;
}
bool saveAiPrefs(){
  Bin::clampAiPrefs(ui.aiPrefs);
  if(!ui.nvs||prefs.putBytes("ai23",&ui.aiPrefs,sizeof ui.aiPrefs)!=sizeof ui.aiPrefs){
    ui.aiPrefs=Portal::aiPrefs;return false;
  }
  Portal::aiPrefs=ui.aiPrefs;
  if(!ui.aiPrefs.greetOn){ui.greeting[0]=0;greetUntil=0;}
  return true;
}
bool mountPrompt(){
  if(fsOk)return true;
  fsOk=SPIFFS.begin(true);
  if(!fsOk){SPIFFS.format();fsOk=SPIFFS.begin(true);}
  if(fsOk&&customPrompt&&SPIFFS.exists("/persona.txt")){
    File f=SPIFFS.open("/persona.txt",FILE_READ);
    if(f){
      size_t n=f.readBytes(customPrompt,Bin::maxPersonaBytes);
      customPrompt[n]=0;
      f.close();
    }
  }else if(customPrompt&&!customPrompt[0]&&ui.ai.custom[0]){
    strlcpy(customPrompt,ui.ai.custom,Bin::maxPersonaBytes+1);
  }
  if(fsOk&&SPIFFS.exists("/memory.txt")){
    char *tmp=(char*)ps_malloc(Bin::MemoryStore::maxTotalBytes+1);
    if(tmp){
      File f=SPIFFS.open("/memory.txt",FILE_READ);
      if(f){
        size_t n=f.readBytes(tmp,Bin::MemoryStore::maxTotalBytes);
        tmp[n]=0;f.close();
        memory.load(tmp);
      }
      free(tmp);
    }
  }
  return fsOk;
}
bool saveMemory(){
  if(!mountPrompt())return false;
  char *tmp=(char*)ps_malloc(Bin::MemoryStore::maxTotalBytes+1);
  if(!tmp)return false;
  size_t len=memory.serialize(tmp,Bin::MemoryStore::maxTotalBytes+1);
  File f=SPIFFS.open("/memory.txt",FILE_WRITE);
  bool ok=false;
  if(f){
    size_t w=len?f.write(reinterpret_cast<const uint8_t*>(tmp),len):0;
    f.close();
    ok=(w==len);
  }
  free(tmp);
  return ok;
}
bool savePrompt(const char *src){
  if(!customPrompt||!mountPrompt())return false;
  size_t len=Bin::sanitizePersona(src,customPrompt,Bin::maxPersonaBytes+1);
  File f=SPIFFS.open("/persona.txt",FILE_WRITE);
  if(!f)return false;
  size_t w=len?f.write(reinterpret_cast<const uint8_t*>(customPrompt),len):0;
  f.close();
  if(w!=len)return false;
  // Keep a single-line preview in ui.ai.custom (server mode fallback, rollback compatible).
  strlcpy(ui.ai.custom,customPrompt,sizeof ui.ai.custom);
  for(char *p=ui.ai.custom;*p;++p)if(*p=='\n'||*p=='\t')*p=' ';
  return true;
}
void buildAiContext(char *out,size_t n){
  char wx[48]="chua co";
  if(ui.weather.valid)snprintf(wx,sizeof wx,"%s %dC %s",ui.desk.city,ui.weather.temp,ui.weather.desc);
  char al[20]="tat";
  if(ui.desk.alarmOn)snprintf(al,sizeof al,"%02d:%02d",ui.desk.alarmHour,ui.desk.alarmMin);
  snprintf(out,n,"Gio %s | %s | %s | Thoi tiet %s | Bao thuc %s | Pomo %s | Sang %d%% | Am luong %d%%",
    ui.clock,ui.date,ui.lunar[0]?ui.lunar:"-",wx,al,
    ui.pomo.running?ui.pomo.label():"dung",ui.brightness,int(ui.dev.volume));
}
void executeVoiceCommands(const char *cmds){
  if(!cmds||!*cmds)return;
  uint64_t now=ms();
  char buf[257];strlcpy(buf,cmds,sizeof buf);
  char *p=buf;
  while(*p){
    char *nl=strchr(p,'\n');
    if(nl)*nl=0;
    Bin::VoiceAction act;
    if(Bin::parseVoiceCommand(p,act)){
      using K=Bin::VoiceAction::Kind;
      switch(act.kind){
        case K::TimerSet:
          ui.timer.presetSec=act.a;ui.timer.reset();ui.timer.toggle(now);break;
        case K::TimerStop: ui.timer.running=false;break;
        case K::TimerReset: ui.timer.reset();break;
        case K::PomoStart: if(!ui.pomo.running)ui.pomo.toggle(now);break;
        case K::PomoPause: if(ui.pomo.running)ui.pomo.toggle(now);break;
        case K::PomoNext: ui.pomo.nextPhase(false);break;
        case K::PomoReset: ui.pomo.reset();break;
        case K::AlarmOn:
          ui.desk.alarmOn=true;ui.desk.alarmHour=uint8_t(act.a);ui.desk.alarmMin=uint8_t(act.b);
          saveDesk();break;
        case K::AlarmOff:
          ui.desk.alarmOn=false;ui.alarm.stop();saveDesk();break;
        case K::Bright:
          ui.brightness=act.a;saveDev();Panel::brightness(activeBrightness());break;
        case K::Volume:
          ui.dev.volume=uint8_t(act.a);saveDev();break;
        case K::Theme:
          ui.dev.theme=uint8_t(act.a);saveDev();break;
        case K::Style:
          ui.dev.homeStyle=uint8_t(act.a);saveDev();break;
        case K::NightOn:
          ui.desk.nightOn=true;saveDesk();ui.nightActive=Bin::isNightHour(hour,ui.desk);
          Panel::brightness(activeBrightness());break;
        case K::NightOff:
          ui.desk.nightOn=false;saveDesk();ui.nightActive=false;
          Panel::brightness(activeBrightness());break;
        case K::Water:
          ui.desk.waterMins=uint8_t(act.a);saveDesk();break;
        case K::Rest:
          ui.desk.restMins=uint8_t(act.a);saveDesk();break;
        case K::WeatherRefresh:
          requestWeather(now);break;
        case K::MemAdd:
          if(ui.aiPrefs.memoryOn&&memory.add(act.text))saveMemory();
          break;
        case K::MemDel:
          if(memory.removeMatching(act.text)>0)saveMemory();
          break;
        case K::MemClear:
          if(memory.count>0){memory.clear();saveMemory();}
          break;
        case K::ExprSet: {
          Expr ex=Bin::mapExprName(act.text);
          Voice::replyExpr=uint8_t(ex);
          ui.pose.expr=ex;
          break;
        }
        default: break;
      }
    }
    if(!nl)break;
    p=nl+1;
  }
  paint=true;
}
void wakeScreen(){
  if(!screenOff)return;
  screenOff=false;dimmed=false;Panel::sleep(false);paint=true;
}
void draw(){
  ui.draw();Panel::show(ui.g.buf,ui.flipped);paint=facePaint=false;lastFrame=ms();
  if(!screenOff&&ui.page!=Page::Wash)Panel::brightness(activeBrightness());
}
// Only the face changed: send just the columns it occupies.
void drawFace(){
  auto c=Bin::faceColumns(ui.page);
  ui.draw();Panel::show(ui.g.buf,ui.flipped,c.left,c.right);facePaint=false;lastFrame=ms();
}
bool lively(Page p){return p==Page::Home||p==Page::Face;}
void to(Page p){
  if(ui.page==Page::Test&&p!=Page::Test)Sound::stop();
  if(ui.page==Page::Voice&&p!=Page::Voice){
    conversation.close();
    Voice::cancel();
    memset(ui.voiceUser,0,sizeof ui.voiceUser);
    memset(ui.voiceReply,0,sizeof ui.voiceReply);
    ui.voiceNote[0]=0;
    if(gest.down)gest.consumed=true;
  }
  if(ui.page==Page::Wash&&p!=Page::Wash)Panel::brightness(ui.brightness);
  if(p!=Page::Home&&p!=Page::Face)wakeScreen();
  if(lively(p)&&!lively(ui.page))mind.wake(ms());
  ui.page=p;paint=true;autoClose=0;
}
void notify(const char *s,const char *more="",int seconds=6,Expr face=Expr::Sad){
  strlcpy(ui.notice,s,sizeof ui.notice);strlcpy(ui.details,more,sizeof ui.details);
  ui.noticeFace=face;to(Page::Notice);autoClose=ms()+1000*seconds;
}
void triggerAlert(const char *title,const char *sub,Expr face,int chimeKind,AlertKind kind){
  activeAlert=kind;gest.consumed=true;
  bool isAlarm=kind==AlertKind::Alarm;
  wakeScreen();mind.wake(ms());
  strlcpy(ui.alertTitle,title,sizeof ui.alertTitle);
  strlcpy(ui.alertSub,sub,sizeof ui.alertSub);
  ui.alertFace=face;ui.alertIsAlarm=isAlarm;alertChimeKind=chimeKind;
  to(Page::Alert);draw();
  Sound::chime(chimeKind);
  uint64_t now=ms();
  nextChime=isAlarm?now+5000:0;
  alertEnd=now+(isAlarm?60000:35000);
}
void closeWeb(){
  Portal::stop();ui.web=false;
  if(mdns){MDNS.end();mdns=false;}
  if(ui.apOpen){WiFi.softAPdisconnect(true);WiFi.mode(WIFI_OFF);ui.apOpen=false;}
  ui.qrSize=0;ui.password[0]=0;ui.pin[0]=0;webEnd=0;
}
void connect(const char *name,const char *pass){
  if(!name[0])return;
  WiFi.mode(WIFI_STA);WiFi.setAutoReconnect(true);
  WiFi.begin(name,pass[0]?pass:nullptr);nextTry=ms()+30000;
}
void home(){
  bool ap=ui.apOpen;
  if(ui.web||ap)closeWeb();
  if(ap&&saved.ssid[0])connect(saved.ssid,saved.pass);
  to(Page::Home);
}
void finishAlert(bool snooze){
  Bin::dismiss(activeAlert,ui.alarm,ui.timer,ui.pomo,snooze,ms());
  activeAlert=AlertKind::None;
  nextChime=alertEnd=0;home();
  if(resumeConfirm&&Bin::pendingAlert(ui.alarm,ui.timer,ui.pomo)==AlertKind::None){
    // Never install on behalf of the user after an alert interrupts confirmation.
    resumeConfirm=false;to(Page::Confirm);autoClose=ms()+120000;gest.consumed=true;
  }
}
void qrCallback(esp_qrcode_handle_t handle){
  int dim=esp_qrcode_get_size(handle);if(dim>49)return;ui.qrSize=dim;
  for(int y=0;y<dim;y++)for(int x=0;x<dim;x++)ui.qr[y*dim+x]=esp_qrcode_get_module(handle,x,y);
}
void portal(bool setup){
  closeWeb();char code[120];
  if(setup||!WiFi.isConnected()){
    // Stop any previous association. Scan as a station before the phone
    // joins the setup AP, then keep STA enabled for background refreshes.
    to(Page::Progress);strlcpy(ui.notice,"Đang dò Wi-Fi",sizeof ui.notice);
    ui.progress=-1;draw();
    WiFi.setAutoReconnect(false);
    if(WiFi.getMode()!=WIFI_OFF){WiFi.disconnect(false,false);WiFi.mode(WIFI_OFF);}
    Portal::picker.prepare(Portal::radio);
    ui.wifiCount=Portal::picker.count.load();
    snprintf(ui.ap,sizeof ui.ap,"Bin-%04X",unsigned(ESP.getEfuseMac()>>32)&65535);
    const char *letters="ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    for(int i=0;i<10;i++)ui.password[i]=letters[esp_random()%32];
    ui.password[10]=0;
    ui.apOpen=WiFi.softAP(ui.ap,ui.password,1,0,1);
    if(!ui.apOpen){WiFi.mode(WIFI_OFF);connect(saved.ssid,saved.pass);notify("Lỗi mở Wi-Fi","Thử lại sau vài giây");return;}
    strlcpy(ui.ip,WiFi.softAPIP().toString().c_str(),sizeof ui.ip);
    snprintf(code,sizeof code,"WIFI:T:WPA;S:%s;P:%s;;",ui.ap,ui.password);
  }else{
    mdns=MDNS.begin("bin");
    if(mdns)MDNS.addService("http","tcp",80);
    strlcpy(ui.ip,WiFi.localIP().toString().c_str(),sizeof ui.ip);snprintf(code,sizeof code,"http://%s/",ui.ip);
  }
  snprintf(ui.pin,sizeof ui.pin,"%06u",unsigned(esp_random()%1000000));
  esp_qrcode_config_t config=ESP_QRCODE_CONFIG_DEFAULT();config.display_func=qrCallback;config.max_qrcode_version=7;
  esp_qrcode_generate(&config,code);
  ui.remain=600;webEnd=ms()+600000;
  Portal::desk=ui.desk;
  Portal::dev=ui.dev;
  Portal::ai=ui.ai;
  Portal::aiPrefs=ui.aiPrefs;
  Portal::brightness=ui.brightness;
  const esp_partition_t *runPart=esp_ota_get_running_partition();
  snprintf(Portal::info,sizeof Portal::info,"v" BIN_VERSION " · %s · PSRAM %dMB%s",
    runPart?runPart->label:"app",ui.mem,ui.online?" · Wi-Fi OK":"");
  ui.web=Portal::start(ui.pin,ui.apOpen);
  if(ui.web&&ui.apOpen)setupWasReady=true;
  to(ui.apOpen?Page::Network:Page::Manage);
}
void changeRotation(){
  ui.flipped=!ui.flipped;if(ui.nvs)prefs.putBool("flip",ui.flipped);paint=true;
}
void startCal(){ui.step=0;to(Page::Calibrate);autoClose=ms()+30000;}
void cycleLight(){
  ui.brightness=ui.brightness<20?20:ui.brightness<40?40:ui.brightness<65?65:ui.brightness<100?100:20;
  saveDev();wakeScreen();dimmed=false;Panel::brightness(activeBrightness());paint=true;
}
void startWash(){
  washStep=0;washEnd=ms()+20000;nextWash=0;
  to(Page::Wash);Panel::brightness(max(65,ui.brightness));
}
void openTest(){to(Page::Test);ui.codec=Sound::begin();ui.volume=0;}
void accept(){
  if(Bin::pendingAlert(ui.alarm,ui.timer,ui.pomo)!=AlertKind::None){
    resumeConfirm=true;to(Page::Home);clockAt=0;gest.consumed=true;return;
  }
  if(!Ota::target||!ui.nvs){notify("Không thể lưu cập nhật");return;}
  if(prefs.putBytes("nextKey",Ota::keyId,32)!=32||esp_ota_set_boot_partition(Ota::target)!=ESP_OK){
    prefs.remove("nextKey");notify("Không thể chuyển bản");return;
  }
  strlcpy(ui.notice,"Đã ghi bản cập nhật",sizeof ui.notice);
  strlcpy(ui.details,"Bin đang khởi động lại",sizeof ui.details);
  to(Page::Install);draw();delay(1050);ESP.restart();
}
void calibrate(int rx,int ry){
  samples[ui.step++]={rx,ry};
  if(ui.step==4){
    int m=Bin::detect(samples,ui.flipped);
    if(m>=0){mask=m;if(ui.nvs)prefs.putUChar("axes101",mask);notify("Đã căn cảm ứng","Cả 4 điểm đều khớp",6,Expr::Happy);}
    else notify("Chưa khớp bốn điểm","Giữ BOOT 3 giây để thử lại");
  }
  paint=true;
}
// Is this point on Bin's face? Also returns where to look, in face units.
bool onFace(Point p,float &lx,float &ly){
  if(ui.page==Page::Home&&ui.dev.homeStyle==1)return false;
  int cx=ui.page==Page::Face?240:112,cy=ui.page==Page::Face?138:158,s=ui.page==Page::Face?2:1;
  lx=float(p.x-cx)/(80*s);ly=float(p.y-cy)/(60*s);
  return ui.page==Page::Face||(ui.page==Page::Home&&p.x<232&&p.y>=56&&p.y<250);
}
void longPress(Point p){
  float lx,ly;
  if(lively(ui.page)&&onFace(p,lx,ly)){mind.pet(ms());gest.longDone=true;}
}
// dir=+1 moves right in the carousel (finger swiped to the left).
void swipe(int dir){
  const Page order[]={Page::Face,Page::Home,Page::Weather,Page::Tools,Page::Menu};
  int s=-1;
  for(int i=0;i<5;i++)if(ui.page==order[i])s=i;
  if(s<0){if((ui.page==Page::Test||ui.page==Page::Care||ui.page==Page::Style)&&dir<0)to(Page::Menu);return;}
  s+=dir;if(s>=0&&s<5)to(order[s]);
}
void listenTurn(){
  if(!conversation.running||ui.page!=Page::Voice||Voice::active())return;
  char ctx[192];buildAiContext(ctx,sizeof ctx);
  char *memPrompt=nullptr;
  if(memory.count>0){
    memPrompt=(char*)ps_malloc(Bin::MemoryStore::maxTotalBytes+128);
    if(memPrompt)memory.formatPrompt(memPrompt,Bin::MemoryStore::maxTotalBytes+128);
  }
  ui.voiceLevel=0;ui.voiceEnergy=0;ui.voiceFloor=0;ui.voiceSec=30;ui.voiceTick=0;ui.voiceDetected=false;
  ui.pose=Bin::Pose();paint=true;
  bool startedOk=ui.online&&!ui.aiPrefs.micMute&&Sound::begin()&&
    Voice::start(ui.ai,ui.aiPrefs,customPrompt,memPrompt,ctx,conversation,saved.ssid);
  free(memPrompt);
  if(!startedOk){
    const char *why=!ui.online?"Cần kết nối Wi-Fi":
                    ui.aiPrefs.micMute?"Micro đang tắt riêng tư":
                    !Sound::active?"Micro ES8311 chưa sẵn sàng":Voice::error;
    strlcpy(ui.voiceReply,why,sizeof ui.voiceReply);
    conversation.close();Sound::stop();
    ui.voiceMode=5;ui.pose.expr=Expr::Sad;return;
  }
  bool isStream=!strcmp(ui.ai.url,"gemini-live")||!strcmp(ui.ai.url,"xiaozhi");
  ui.voiceMode=isStream?2:1;
  ui.pose.expr=isStream?Expr::Thinking:Expr::Listening;
}
void openVoice(){
  if(!ui.online){notify("Cần kết nối Wi-Fi","Mở Cài đặt > Wi-Fi để nối mạng",4);return;}
  if(ui.aiPrefs.micMute){notify("Micro đang tắt riêng tư","Bật lại ở trang quản lý điện thoại",4);return;}
  if(Voice::active()){notify("Đang đóng phiên trước","Thử lại sau vài giây",2);return;}
  if(ui.web)closeWeb();
  to(Page::Voice);
  Voice::reset();conversation.close();
  ui.voiceReply[0]=ui.voiceUser[0]=ui.voiceNote[0]=0;
  ui.voiceMode=0;ui.pose=Bin::Pose();paint=true;
  if(!Bin::aiConfigured(ui.ai))return;
  conversation.open();listenTurn();
}
void tap(int x,int y){
  uint64_t now=ms();
  if(lively(ui.page)){
    float lx,ly;
    if(ui.page==Page::Home&&y<56&&x>=270&&x<348)openVoice();
    else if(ui.page==Page::Home&&y<56&&x>=348)cycleLight();
    else if(onFace({x,y},lx,ly)){mind.tap(now);mind.lookAt(lx,ly,now);}
    else mind.tap(now);
    return;
  }
  if(ui.page==Page::Voice){
    if(y<58&&x>350){home();return;}
    if(y<58&&x<190&&!conversation.running&&!Voice::active()){
      ui.ai.persona=(ui.ai.persona+1)%Bin::personaCount;saveAi();paint=true;return;
    }
    if(y>=245){
      if(ui.voiceMode==1){
        if(x<235)home();
        else if(Voice::state.load()==Voice::State::Listening){
          if(ui.voiceDetected)Voice::stopEarly();
          else Voice::forceListen();
        }
      }else if(ui.voiceMode==2){
        home();
      }else if(ui.voiceMode==3){
        if(x<235)home();
        else Voice::stopEarly();
      }else if(ui.voiceMode==4){
        home();
      }else{
        if(x<312){
          if(!Bin::aiConfigured(ui.ai))portal(false);
          else openVoice();
        }else home();
      }
    }
    return;
  }
  if(ui.page==Page::Weather){
    if(y<60&&x>340){
      if(!ui.online)notify("Chưa có Wi-Fi","Kết nối Wi-Fi để xem thời tiết",4);
      else requestWeather(now);
    }
    return;
  }
  if(ui.page==Page::Tools){
    if(y<58){ui.toolTab=x<164?0:x<316?1:2;paint=true;return;}
    if(ui.toolTab==0){
      if(y>=225){
        if(x<192)ui.pomo.toggle(now);
        else if(x<336)ui.pomo.nextPhase(false);
        else ui.pomo.reset();
        paint=true;
      }
    }else if(ui.toolTab==1){
      if(y>=174&&y<220){
        ui.timer.adjust(x<138?-300:x<240?-60:x<342?60:300);paint=true;
      }else if(y>=225){
        if(x<312)ui.timer.toggle(now);else ui.timer.reset();
        paint=true;
      }
    }else{
      if(y>=174&&y<220){
        if(x<138)ui.desk.alarmHour=(ui.desk.alarmHour+23)%24;
        else if(x<240)ui.desk.alarmHour=(ui.desk.alarmHour+1)%24;
        else if(x<342)ui.desk.alarmMin=(ui.desk.alarmMin+59)%60;
        else ui.desk.alarmMin=(ui.desk.alarmMin+1)%60;
        saveDesk();paint=true;
      }else if(y>=225){
        ui.desk.alarmOn=!ui.desk.alarmOn;
        saveDesk();paint=true;
      }
    }
    return;
  }
  if(ui.page==Page::Care){
    if(y<60&&x>350){to(Page::Menu);return;}
    switch(Bin::careTile(x,y)){
      case 0: {
        const uint8_t opts[]={0,30,45,60,90,120};
        uint8_t next=0;for(int i=0;i<6;i++)if(ui.desk.waterMins<opts[i]){next=opts[i];break;}
        ui.desk.waterMins=next;saveDesk();paint=true;break;
      }
      case 1: {
        const uint8_t opts[]={0,30,45,60,90};
        uint8_t next=0;for(int i=0;i<5;i++)if(ui.desk.restMins<opts[i]){next=opts[i];break;}
        ui.desk.restMins=next;saveDesk();paint=true;break;
      }
      case 2:
        ui.desk.nightOn=!ui.desk.nightOn;saveDesk();
        ui.nightActive=Bin::isNightHour(hour,ui.desk);
        Panel::brightness(activeBrightness());paint=true;break;
      case 3:
        ui.desk.nightLight=ui.desk.nightLight<=8?12:ui.desk.nightLight<=12?18:ui.desk.nightLight<=18?25:8;
        saveDesk();Panel::brightness(activeBrightness());paint=true;break;
      default: break;
    }
    return;
  }
  if(ui.page==Page::Alert){
    if(y>=240)finishAlert(ui.alertIsAlarm&&x<235);
    return;
  }
  if(ui.page==Page::Style){
    if(y<60&&x>350){to(Page::Menu);return;}
    switch(Bin::careTile(x,y)){
      case 0: ui.dev.theme=(ui.dev.theme+1)%Bin::themeCount;saveDev();paint=true;break;
      case 1: ui.dev.homeStyle=(ui.dev.homeStyle+1)%Bin::styleCount;saveDev();paint=true;break;
      case 2: {
        const uint8_t vols[]={0,30,50,70,100};
        uint8_t next=0;for(int i=0;i<5;i++)if(ui.dev.volume<vols[i]){next=vols[i];break;}
        ui.dev.volume=next;saveDev();draw();if(ui.dev.volume>0)Sound::chime(0);break;
      }
      case 3: cycleLight();break;
      default: break;
    }
    return;
  }
  if(ui.page==Page::Menu){
    if(y<60&&x>350){home();return;}
    switch(Bin::menuTile(x,y)){
      case 0: portal(false);break;
      case 1:
        if(!ui.online)portal(false);
        else{
          if(ui.web)closeWeb();
          if(Github::startDownload()){to(Page::Progress);strlcpy(ui.notice,"Đang kiểm tra GitHub",sizeof ui.notice);ui.progress=0;}
          else notify("Đang kiểm tra cập nhật","Thử lại sau vài giây",3);
        }
        break;
      case 2: to(Page::Care);break;
      case 3: to(Page::Style);break;
      case 4: openTest();break;
      case 5: changeRotation();break;
      default: break;
    }
    return;
  }
  if(ui.page==Page::Notice){if(y>225)home();return;}
  if(ui.page==Page::Confirm&&y>=248&&y<306){
    if(x>=242&&x<464)accept();
    else if(x>=16&&x<228){Ota::target=nullptr;home();}
    return;
  }
  if(ui.page==Page::Network||ui.page==Page::Manage||ui.page==Page::Test){
    if(y<60&&x>350){home();return;}
    if(y<235)return;
    if(ui.page==Page::Test){
      if(x<163){if(!Sound::test())notify("Không phát được âm","Kiểm tra ES8311 và loa");}
      else if(x<318)startCal();
      else startWash();
    }else if(!ui.web||(!ui.apOpen&&x<235))portal(true);
    else home();
  }
}
void pollInput(uint64_t now){
  if(ui.page==Page::Progress||ui.page==Page::Install){gest.consumed=true;return;}
  bool down=digitalRead(0)==LOW;
  if(!down&&bootAt){
    if(!bootHeld&&now-bootAt>40&&ui.page!=Page::Confirm&&ui.page!=Page::Calibrate){
      if(screenOff){wakeScreen();mind.wake(now);}
      else if(ui.page==Page::Wash)openTest();
      else changeRotation();
    }
    bootAt=0;bootHeld=false;
  }
  if(down&&!bootAt)bootAt=now;
  if(down&&!bootHeld&&now-bootAt>=2600&&ui.page!=Page::Confirm&&ui.page!=Page::Alert){
    bootHeld=true;home();startCal();
  }
  if(now<nextTap||!ui.touchOk)return;
  nextTap=now+14;int rx,ry;
  int pressed=Panel::sample(rx,ry);
  if(pressed<0)return;  // transient I2C error or two fingers, keep the current state
  if(pressed){
    Point p=Bin::touch(rx,ry,ui.flipped,mask);
    if(!gest.down){
      gest={};gest.down=true;gest.start=gest.last=p;gest.at=now;
      if(ui.page==Page::Wash){gest.consumed=true;openTest();return;}
      if(screenOff||dimmed||mind.asleep)gest.consumed=true;  // the first touch only wakes Bin
      wakeScreen();
      mind.wake(now);
      // Calibration needs raw coordinates, taken on press.
      if(ui.page==Page::Calibrate){gest.consumed=true;calibrate(rx,ry);}
      return;
    }
    gest.last=p;
    if(abs(p.x-gest.start.x)>20||abs(p.y-gest.start.y)>20)gest.moved=true;
    if(!gest.moved&&!gest.longDone&&!gest.consumed&&now-gest.at>650)longPress(gest.start);
    return;
  }
  if(!gest.down)return;
  gest.down=false;
  if(gest.consumed||gest.longDone)return;
  int dx=gest.last.x-gest.start.x,dy=gest.last.y-gest.start.y;
  if(abs(dx)>70&&abs(dx)>2*abs(dy))swipe(dx<0?1:-1);
  else if(!gest.moved)tap(gest.start.x,gest.start.y);
}
void networkEvent(){
  if(Weather::ready.exchange(false)){
    bool current=fetchRevision==placeRevision;
    if(current){
      ui.weatherFailed=Weather::failed;
      if(!ui.weatherFailed)ui.weather=Weather::latest;
      else nextWeather=ms()+60000;
    }
    Weather::busy=false;ui.weatherBusy=false;paint=true;
    if(!current)requestWeather(ms());
  }
  if(Github::latestRelease.load()>BIN_RELEASE&&strcmp(ui.latest,Github::latestTag)){
    strlcpy(ui.latest,Github::latestTag,sizeof ui.latest);paint=true;
  }
  Github::State gs=Github::state.load();
  if(gs==Github::State::Downloading){
    if(ui.page!=Page::Progress){to(Page::Progress);strlcpy(ui.notice,"Đang kiểm tra GitHub",sizeof ui.notice);ui.progress=0;}
    int n=Ota::percent;
    if(n>0&&strcmp(ui.notice,"Đang tải bản mới")){strlcpy(ui.notice,"Đang tải bản mới",sizeof ui.notice);paint=true;}
    if(ui.progress!=n){ui.progress=n;paint=true;}
    return;
  }
  if(gs==Github::State::Done){
    Github::state=Github::State::Idle;
    home();to(Page::Confirm);autoClose=ms()+120000;gest.consumed=true;
    ui.paired=Ota::paired;
    snprintf(ui.version,sizeof ui.version,"Bin  v%u.%u.%u",unsigned(Ota::incoming/10000),unsigned(Ota::incoming/100%100),unsigned(Ota::incoming%100));
    strlcpy(ui.digest,Ota::fingerprint,sizeof ui.digest);
    return;
  }
  if(gs==Github::State::UpToDate){
    Github::state=Github::State::Idle;
    home();notify("Bin đã ở bản mới nhất","Phiên bản v" BIN_VERSION,4,Expr::Happy);return;
  }
  if(gs==Github::State::Failed){
    Github::state=Github::State::Idle;
    home();notify(Github::error,"Bản đang chạy vẫn được giữ lại");return;
  }
  Event ev=Portal::action.load();
  if(ev==Event::Idle)return;
  if(ev==Event::Busy){
    if(ui.page!=Page::Progress){to(Page::Progress);strlcpy(ui.notice,"Đang kiểm tra gói OTA",sizeof ui.notice);}
    int n=Ota::percent;if(ui.progress!=n){ui.progress=n;paint=true;}return;
  }
  if(ev==Event::Rotate){changeRotation();Portal::action=Event::Idle;return;}
  if(ev==Event::UpToDate){
    if(ui.page==Page::Progress)to(Page::Manage);
    Portal::action=Event::Idle;return;
  }
  if(ev==Event::Settings){Portal::readSettings();return;}
  if(ev==Event::PromptGet){
    if(Portal::promptBuf){
      const char *src=(customPrompt&&customPrompt[0])?customPrompt:ui.ai.custom;
      strlcpy(Portal::promptBuf,src,Bin::maxPersonaBytes+1);
      Portal::complete(Result::Saved);
    }else Portal::complete(Result::Failed);
    return;
  }
  if(ev==Event::PromptSet){
    Portal::complete((Portal::promptBuf&&savePrompt(Portal::promptBuf))?Result::Saved:Result::Failed);
    return;
  }
  if(ev==Event::MemGet){
    if(Portal::memBuf){
      mountPrompt();
      memory.serialize(Portal::memBuf,Bin::MemoryStore::maxTotalBytes+1);
      Portal::complete(Result::Saved);
    }else Portal::complete(Result::Failed);
    return;
  }
  if(ev==Event::MemSet){
    if(Portal::memBuf){
      memory.load(Portal::memBuf);
      Portal::complete(saveMemory()?Result::Saved:Result::Failed);
    }else Portal::complete(Result::Failed);
    return;
  }
  if(ev==Event::AiPrefs){
    auto next=ui.aiPrefs;
    if(!Bin::patchAiPrefs(Portal::patch,next)){Portal::complete(Result::Invalid);return;}
    ui.aiPrefs=next;
    if(!saveAiPrefs()){Portal::complete(Result::Failed);return;}
    Portal::complete(Result::Saved);paint=true;return;
  }
  if(ev==Event::Beep){
    Portal::complete(Sound::preview(Portal::previewVolume)?Result::Saved:Result::Failed);return;
  }
  if(ev==Event::Display){
    Bin::DisplaySettings d{ui.dev,uint8_t(ui.brightness)};
    if(!Bin::patchDisplay(Portal::patch,d)){Portal::complete(Result::Invalid);return;}
    ui.brightness=d.light;ui.dev=d.dev;
    if(!saveDev()){Portal::complete(Result::Failed);return;}
    wakeScreen();mind.wake(ms());dimmed=false;Panel::brightness(activeBrightness());
    Portal::complete(Result::Saved);paint=true;return;
  }
  if(ev==Event::Desk){
    auto next=ui.desk;
    if(!Bin::patchDesk(Portal::patch,next)){Portal::complete(Result::Invalid);return;}
    bool moved=next.lat!=ui.desk.lat||next.lon!=ui.desk.lon||strcmp(next.city,ui.desk.city)!=0;
    ui.desk=next;
    if(!saveDesk()){Portal::complete(Result::Failed);return;}
    ui.nightActive=Bin::isNightHour(hour,ui.desk);
    if(moved){
      ++placeRevision;ui.weather={};ui.weatherFailed=false;nextWeather=ms()+1;
      requestWeather(ms());
    }
    Portal::complete(Result::Saved);paint=true;return;
  }
  if(ev==Event::Ai){
    auto next=ui.ai;
    if(!Bin::patchAi(Portal::patch,next)){Portal::complete(Result::Invalid);return;}
    ui.ai=next;
    if(!saveAi()){Portal::complete(Result::Failed);return;}
    Portal::complete(Result::Saved);paint=true;return;
  }
  if(ev==Event::Close){home();notify("Đã đóng sau 5 lần sai PIN");return;}
  if(ev==Event::Wifi){
    delay(300);closeWeb();
    connect(Portal::ssid,Portal::password);changing=true;nextTry=ms()+18500;
    to(Page::Progress);strlcpy(ui.notice,"Đang kết nối Wi-Fi",sizeof ui.notice);ui.progress=0;return;
  }
  if(ev==Event::Failed){home();notify(Portal::error,"Bản đang chạy vẫn được giữ lại");return;}
  if(ev==Event::Staged){
    delay(250);home();to(Page::Confirm);autoClose=ms()+120000;gest.consumed=true;
    ui.paired=Ota::paired;
    snprintf(ui.version,sizeof ui.version,"Bin  v%u.%u.%u",unsigned(Ota::incoming/10000),unsigned(Ota::incoming/100%100),unsigned(Ota::incoming%100));
    strlcpy(ui.digest,Ota::fingerprint,sizeof ui.digest);
  }
}
void connection(uint64_t now){
  bool connected=!ui.apOpen&&WiFi.isConnected();
  if(changing){
    if(connected){
      changing=false;
      strlcpy(saved.ssid,Portal::ssid,sizeof saved.ssid);strlcpy(saved.pass,Portal::password,sizeof saved.pass);
      memset(Portal::password,0,sizeof Portal::password);
      bool ok=ui.nvs&&prefs.putBytes("wifi",&saved,sizeof saved)==sizeof saved;
      notify("Đã kết nối Wi-Fi",ok?"Bin đang đồng bộ giờ":"Không lưu được cấu hình",3,ok?Expr::Happy:Expr::Sad);
    }else if(now>=nextTry){
      changing=false;WiFi.disconnect();memset(Portal::password,0,sizeof Portal::password);
      connect(saved.ssid,saved.pass);notify("Chưa kết nối được","Kiểm tra tên và mật khẩu Wi-Fi");
    }else{
      int n=100-int((nextTry-now)*100/18500);if(n-ui.progress>=5){ui.progress=n;paint=true;}
    }
  }
  if(ui.online!=connected){
    if(!connected&&ui.page==Page::Voice&&conversation.running){
      notify("Mất kết nối Wi-Fi","Đã kết thúc trò chuyện",3);
    }
    ui.online=connected;if(connected)configTzTime("ICT-7","pool.ntp.org","time.google.com","time.cloudflare.com");
    paint=true;
  }
  if(!connected&&!changing&&!ui.web&&!ui.apOpen&&saved.ssid[0]&&now>=nextTry)connect(saved.ssid,saved.pass);
}
void clockTick(uint64_t now){
  time_t cur=time(nullptr);tm local={};localtime_r(&cur,&local);
  bool valid=local.tm_year>=124&&local.tm_year<200;
  hour=valid?local.tm_hour:-1;
  minute=valid?local.tm_min:-1;
  yday=valid?local.tm_yday:-1;
  bool nightNow=Bin::isNightHour(hour,ui.desk);
  if(ui.nightActive!=nightNow){ui.nightActive=nightNow;paint=true;}
  int nextShift=valid?(local.tm_min%15):int((now/60000)%15);
  if(ui.shift!=nextShift){ui.shift=nextShift;if(lively(ui.page))paint=true;}
  if(valid){
    char b[10];strftime(b,sizeof b,"%H:%M",&local);
    if(strcmp(b,ui.clock)){
      strlcpy(ui.clock,b,sizeof ui.clock);const char *days[]={"Chủ nhật","Thứ hai","Thứ ba","Thứ tư","Thứ năm","Thứ sáu","Thứ bảy"};
      snprintf(ui.date,sizeof ui.date,"%s, %02d/%02d/%04d",days[local.tm_wday],local.tm_mday,local.tm_mon+1,local.tm_year+1900);
      auto lun=Bin::Lunar::convert(local.tm_mday,local.tm_mon+1,local.tm_year+1900);
      Bin::Lunar::formatShort(lun,ui.lunar,sizeof ui.lunar);
      paint=true;
    }
  }
  if(!ui.online)strlcpy(ui.status,"Mở Cài đặt để nối Wi-Fi",sizeof ui.status);
  else if(local.tm_year<124)strlcpy(ui.status,"Đang đồng bộ giờ",sizeof ui.status);
  else if(ui.latest[0])snprintf(ui.status,sizeof ui.status,"Có bản mới %s",ui.latest);
  else strlcpy(ui.status,"Giờ Việt Nam",sizeof ui.status);
  if(ui.online&&valid&&!ui.web&&!changing&&Portal::action==Event::Idle){
    if(!Weather::busy){
      if(!nextWeather)nextWeather=now+8000;
      else if(now>=nextWeather)requestWeather(now);
    }
    if(Github::state==Github::State::Idle){
      if(!nextGhCheck)nextGhCheck=now+15000;
      else if(now>=nextGhCheck){nextGhCheck=now+6ULL*3600*1000;Github::startCheck();}
    }
  }
  if(greetUntil&&now>=greetUntil){ui.greeting[0]=0;greetUntil=0;if(ui.page==Page::Home)paint=true;}
  if(ui.aiPrefs.greetOn&&valid&&!ui.nightActive){
    int slot=Bin::greetingSlot(hour);
    if(slot>=0&&slot!=lastGreetSlot){
      lastGreetSlot=slot;
      Bin::greetingFor(hour,ui.ai.persona,ui.greeting,sizeof ui.greeting);
      greetUntil=now+90000;
      if(lively(ui.page)&&!mind.asleep)mind.tap(now);
      if(ui.page==Page::Home)paint=true;
    }
  }
  if((ui.timer.running||ui.pomo.running)&&(ui.page==Page::Home||ui.page==Page::Tools))paint=true;
  ui.pomo.tick(now);ui.timer.tick(now);
  ui.alarm.check(valid?local.tm_year*400+yday:-1,hour,minute,ui.desk,now);
  // A busy page can delay delivery, but must never consume a pending alert.
  AlertKind kind=Bin::pendingAlert(ui.alarm,ui.timer,ui.pomo);
  // Preempt conversation even during HTTPS. Wait only for actual I2S use,
  // never for the whole remote response. The pending alert stays latched.
  if(kind!=AlertKind::None&&ui.page==Page::Voice)home();
  bool preempt=kind==AlertKind::Alarm&&activeAlert!=AlertKind::Alarm;
  bool blocked=ui.page==Page::Progress||ui.page==Page::Install||ui.page==Page::Confirm||
    ui.page==Page::Calibrate||ui.page==Page::Wash||ui.page==Page::Voice||Voice::audioBusy.load()||
    (ui.page==Page::Alert&&!preempt)||Portal::action!=Event::Idle||Github::state==Github::State::Downloading;
  if(!blocked){
    if(kind==AlertKind::Alarm){
      char at[24];snprintf(at,sizeof at,"Báo thức %02d:%02d",ui.desk.alarmHour,ui.desk.alarmMin);
      triggerAlert(at,"Chào ngày mới nhé!",Expr::Happy,2,kind);
    }else if(kind==AlertKind::Timer){
      triggerAlert("Hết giờ hẹn!","Đếm ngược đã hoàn thành",Expr::Surprised,1,kind);
    }else if(kind==AlertKind::Pomo){
      bool toBreak=ui.pomo.phase!=Bin::PomoState::Phase::Focus;
      triggerAlert(toBreak?"Hết giờ tập trung!":"Hết giờ nghỉ rồi!",
                   toBreak?"Nghỉ ngơi thư giãn một chút nhé":"Quay lại phiên tập trung nào",
                   toBreak?Expr::Happy:Expr::Surprised,1,kind);
    }else{
      auto rk=remind.tick(ui.desk,ui.nightActive,ui.pomo.running&&ui.pomo.phase==Bin::PomoState::Phase::Focus);
      if(rk==Bin::RemindKind::Water)triggerAlert("Đến giờ uống nước!","Uống một ngụm nước mát nhé",Expr::Happy,0,AlertKind::Water);
      else if(rk==Bin::RemindKind::Rest)triggerAlert("Nghỉ mắt chút nhé!","Nhìn xa 20 giây và vươn vai nào",Expr::Love,0,AlertKind::Rest);
    }
  }
  if(ui.web&&Portal::action==Event::Idle){
    if(ui.apOpen)ui.wifiCount=Portal::picker.count.load();
    if(now>=webEnd){if(ui.page==Page::Alert)closeWeb();else home();return;}
    ui.remain=(webEnd-now+999)/1000;paint=true;
  }
}
void begin(){
  Serial.begin(115200);pinMode(0,INPUT_PULLUP);
  setenv("TZ","ICT-7",1);tzset();
  isTestBoot=Ota::pending();
  Panel::initDisplay();
  ui.flash=ESP.getFlashChipSize()>>20;ui.mem=esp_psram_get_size()>>20;
  ui.g.buf=(uint16_t*)ps_malloc(480*320*2);
  ui.cache=(uint16_t*)ps_malloc(480*320*2);  // optional, speeds up animation frames
  customPrompt=(char*)ps_malloc(Bin::maxPersonaBytes+1);
  Portal::promptBuf=(char*)ps_malloc(Bin::maxPersonaBytes+1);
  Portal::memBuf=(char*)ps_malloc(Bin::MemoryStore::maxTotalBytes+1);
  if(customPrompt)customPrompt[0]=0;
  if(Portal::promptBuf)Portal::promptBuf[0]=0;
  if(Portal::memBuf)Portal::memBuf[0]=0;
  if(!ui.g.buf){
    Serial.println("Bin Desk: no PSRAM");
    if(isTestBoot)esp_ota_mark_app_invalid_rollback_and_reboot();
    for(;;){Panel::brightness(20);delay(200);Panel::brightness(0);delay(1000);}
  }
  ui.nvs=prefs.begin("bin-desk",false);
  if(ui.nvs){
    ui.flipped=prefs.getBool("flip",false);ui.brightness=Bin::clampInt(prefs.getUChar("light",65),10,100);
    mask=Bin::axisMask(prefs.getUChar("axes101",255),prefs.getUChar("axes",255));
    if(prefs.getBytesLength("wifi")==sizeof saved)prefs.getBytes("wifi",&saved,sizeof saved);
    saved.ssid[32]=saved.pass[63]=0;
    if(prefs.getBytesLength("pub")==32)prefs.getBytes("pub",Ota::known,32);
    if(prefs.getBytesLength("desk12")==sizeof ui.desk)prefs.getBytes("desk12",&ui.desk,sizeof ui.desk);
    Bin::clampSettings(ui.desk);
    Portal::desk=ui.desk;
    if(prefs.getBytesLength("dev13")==sizeof ui.dev)prefs.getBytes("dev13",&ui.dev,sizeof ui.dev);
    Bin::DisplaySettings d;
    if(prefs.getBytesLength("dev131")==sizeof d&&prefs.getBytes("dev131",&d,sizeof d)==sizeof d&&Bin::validDisplay(d)){
      ui.dev=d.dev;ui.brightness=d.light;
    }
    Bin::clampDevice(ui.dev);
    Sound::setVolume(ui.dev.volume);
    Portal::dev=ui.dev;
    Portal::brightness=ui.brightness;
    if(prefs.getBytesLength("ai20")==sizeof ui.ai)prefs.getBytes("ai20",&ui.ai,sizeof ui.ai);
    Bin::clampAi(ui.ai);
    Portal::ai=ui.ai;
    if(prefs.getBytesLength("ai23")==sizeof ui.aiPrefs)prefs.getBytes("ai23",&ui.aiPrefs,sizeof ui.aiPrefs);
    Bin::clampAiPrefs(ui.aiPrefs);
    Portal::aiPrefs=ui.aiPrefs;
  }
  ui.pose.open=0;draw();Panel::brightness(ui.brightness);
  ui.touchOk=Panel::initTouch();WiFi.persistent(false);WiFi.setHostname("bin");
  started=ms();checkAt=started+6500;retryAt=started+2200;
  Serial.printf("Bin Desk " BIN_VERSION " touch=%d NVS=%d PSRAM=%dMB flash=%u trial=%d\n",ui.touchOk,ui.nvs,ui.mem,(unsigned)ESP.getFlashChipSize(),isTestBoot);
  // Bin wakes up: open the eyes, then smile.
  for(int k=0;k<=100;k+=20){ui.pose.open=k;ui.draw();Panel::show(ui.g.buf,ui.flipped,120,360);delay(35);}
  delay(260);ui.pose=Bin::Pose();ui.pose.expr=Expr::Happy;draw();delay(380);
  mountPrompt();
  ui.pose=Bin::Pose();mind.start(ms(),esp_random());
  if(saved.ssid[0]){connect(saved.ssid,saved.pass);to(Page::Home);}
  else portal(true);
}
void bootCheck(){
  if(!isTestBoot)return;
  if(!ui.nvs||!ui.touchOk||!ui.g.buf||ui.mem<4||ESP.getFlashChipSize()!=16777216||(!saved.ssid[0]&&!setupWasReady)){
    Serial.println("Bin Desk diagnostics failed, rolling back");
    esp_ota_mark_app_invalid_rollback_and_reboot();return;
  }
  if(esp_ota_mark_app_valid_cancel_rollback()==ESP_OK){
    isTestBoot=false;
    if(prefs.getBytesLength("nextKey")==32){
      prefs.getBytes("nextKey",Ota::known,32);
      if(prefs.putBytes("pub",Ota::known,32)==32)prefs.remove("nextKey");
    }
  }
}
void tick(){
  networkEvent();
  uint64_t now=ms();
  if(now>=clockAt){clockAt=now+1000-now%1000;connection(now);clockTick(now);}
  if(!ui.touchOk&&now>retryAt&&ui.page!=Page::Test&&ui.page!=Page::Progress){
    Wire.end();ui.touchOk=Panel::initTouch();retryAt=ms()+3000;paint=true;
  }
  if(isTestBoot&&now>=checkAt){bootCheck();checkAt=now+2000;}
  if(autoClose&&now>=autoClose){Ota::target=nullptr;home();}
  if(!ui.web&&webEnd&&now>=webEnd&&ui.page!=Page::Alert)home();
  if(Portal::action==Event::Idle)pollInput(ms());
  now=ms();
  if(ui.page==Page::Wash){
    if(now>=washEnd)openTest();
    else if(now>=nextWash){Panel::washFrame(washStep++);nextWash=now+180;}
    delay(4);return;
  }
  if(ui.page==Page::Alert){
    if(alertEnd&&now>=alertEnd)finishAlert(false);
    else if(nextChime&&now>=nextChime){Sound::chime(alertChimeKind);nextChime=now+5000;}
  }
  if(ui.page!=Page::Voice){
    if(Sound::active&&ui.page!=Page::Test&&!Voice::audioBusy.load())Sound::stop();
    if(!Voice::active()&&Voice::cancelReq.load())Voice::reset();
  }
  if(ui.page==Page::Voice&&conversation.running){
    Voice::State vs=Voice::state.load();
    if(vs==Voice::State::Ended||vs==Voice::State::Idle){home();return;}
    if((vs==Voice::State::Thinking||vs==Voice::State::Speaking||vs==Voice::State::Done)&&Voice::cmdPending.exchange(false)){
      executeVoiceCommands(Voice::cmdText);
    }
    int mode=vs==Voice::State::Listening?1:vs==Voice::State::Thinking?2:
             vs==Voice::State::Speaking?3:vs==Voice::State::Done?4:
             vs==Voice::State::Failed?5:0;
    if(ui.voiceMode!=mode){
      ui.voiceMode=mode;
      if(mode==3||mode==4){
        strlcpy(ui.voiceReply,Voice::replyText,sizeof ui.voiceReply);
        strlcpy(ui.voiceUser,Voice::userText,sizeof ui.voiceUser);
        // The worker can still be updating the TTS status while speaking.
        if(mode==4)strlcpy(ui.voiceNote,Voice::stopReq.load()?"":Voice::ttsNote,sizeof ui.voiceNote);
        ui.pose=Bin::Pose();
        uint8_t re=Voice::replyExpr.load();
        ui.pose.expr=re<=uint8_t(Expr::Sleep)?Expr(re):Expr::Happy;
        if(mode==4){
          bool direct=!strcmp(ui.ai.url,"gemini");
          conversation.complete(now,direct?ui.voiceUser:"",ui.voiceReply);
        }
      }else if(mode==5){
        conversation.close();Sound::stop();
        strlcpy(ui.voiceReply,Voice::error,sizeof ui.voiceReply);
        ui.pose=Bin::Pose();ui.pose.expr=Expr::Sad;
      }else if(mode==1){
        ui.pose=Bin::Pose();ui.pose.expr=Expr::Listening;ui.voiceDetected=false;ui.voiceSec=30;autoClose=0;
      }else if(mode==2){
        ui.pose=Bin::Pose();ui.pose.expr=Expr::Thinking;autoClose=0;
      }
      paint=true;
    }
    if(mode==1&&now>=nextVoiceAnim){
      nextVoiceAnim=now+75;ui.voiceTick++;
      ui.voiceLevel=Voice::micLevel.load();
      ui.voiceEnergy=Voice::micEnergy.load();
      ui.voiceFloor=Voice::micFloor.load();
      int span=Voice::recMs.load();
      ui.voiceDetected=span>0;
      ui.voiceSec=span>0?(span+500)/1000:max(0,30+span/1000);
      paint=true;
    }else if(mode==2&&now>=nextVoiceAnim){
      nextVoiceAnim=now+160;ui.voiceTick++;
      ui.pose.gx=(ui.voiceTick%6<3)?4:-4;ui.pose.gy=-4;
      paint=true;
    }else if(mode==3&&now>=nextVoiceAnim){
      nextVoiceAnim=now+65;ui.voiceTick++;
      ui.pose.talk=Voice::speakLevel.load();
      uint8_t re=Voice::replyExpr.load();
      if(re<=uint8_t(Expr::Sleep))ui.pose.expr=Expr(re);
      if(strcmp(ui.voiceReply,Voice::replyText))strlcpy(ui.voiceReply,Voice::replyText,sizeof ui.voiceReply);
      paint=true;
    }else if(mode==4&&conversation.takeNext(now)){
      if(gest.down)gest.consumed=true;
      listenTurn();
    }
  }
  bool passive=lively(ui.page)||ui.page==Page::Weather||ui.page==Page::Tools||
    ui.page==Page::Care||ui.page==Page::Style||ui.page==Page::Menu;
  bool wantOff=passive&&ui.nightActive&&now-mind.lastTouch>=15*Bin::Engine::minute;
  if(wantOff&&!screenOff){screenOff=true;Panel::sleep(true);}
  else if(!wantOff&&screenOff)wakeScreen();
  if(lively(ui.page)){
    Bin::Pose p=mind.update(now,ui.nightActive,ui.online,saved.ssid[0]!=0);
    bool showFace=!(ui.page==Page::Home&&ui.dev.homeStyle==1);
    if(showFace&&p!=ui.pose&&(paint||now-lastFrame>=30)){ui.pose=p;facePaint=true;}
    // Dim the backlight while Bin sleeps; any touch restores it.
    if(!screenOff&&mind.asleep!=dimmed){
      dimmed=mind.asleep;Panel::brightness(activeBrightness());
    }
  }else if(!screenOff){
    if(dimmed){dimmed=false;Panel::brightness(activeBrightness());}
  }
  if(ui.page==Page::Test&&now>=nextMic){
    int n=Sound::level();ui.volume=max(n,ui.volume-8);nextMic=now+140;paint=true;
  }
  if(!screenOff){
    if(paint)draw();
    else if(facePaint)drawFace();
  }
  delay(4);
}
}
