#pragma once
#include <ESP_I2S.h>
#include <Wire.h>
namespace Sound {
// Schematic U5. I2S_DO is the ES8311 ADC output (ESP RX), I2S_DI its DAC input.
I2SClass stream;
uint8_t addr=0;
bool active=false;
int volume=70;  // 0..100 master speaker volume
bool writeReg(uint8_t r, uint8_t v){
  Wire.beginTransmission(addr); Wire.write(r); Wire.write(v);
  return Wire.endTransmission()==0;
}
bool setVolume(int v){
  volume=v<0?0:v>100?100:v;
  if(active&&addr){
    // ES8311 reg 0x32: 0xBF = 0 dB, 0.5 dB/step. Map 1..100% -> 0x98 (-19.5 dB) .. 0xC7 (+4 dB, clean headroom).
    uint8_t dac=volume==0?0x00:uint8_t(0x98+volume*0x2f/100);
    return writeReg(0x32,dac);
  }
  return true;
}
int readReg(uint8_t r){
  Wire.beginTransmission(addr);Wire.write(r);
  if(Wire.endTransmission(false)||Wire.requestFrom(addr,size_t(1))!=1)return -1;
  return Wire.read();
}
void stop(){
  digitalWrite(1,HIGH);
  if(active){writeReg(0x31,0x60);writeReg(0x0d,0xfc);writeReg(0x00,0x1f);stream.end();}
  active=false;
}
bool begin(){
  if(active)return true;
  digitalWrite(1,HIGH);
  for(int a:{0x18,0x19}){
    addr=a;
    if(readReg(0xfd)==0x83 && readReg(0xfe)==0x11)break;
    addr=0;
  }
  if(!addr)return false;
  stream.setPins(5,7,8,6,4);
  active=stream.begin(I2S_MODE_STD,16000,I2S_DATA_BIT_WIDTH_16BIT,I2S_SLOT_MODE_STEREO);
  if(!active)return false;
  // MCLK=256fs, slave, Philips I2S 16-bit, analog microphone, DAC initially muted by GPIO1.
  const uint8_t regs[][2]={
   {0x00,0x1f},{0x00,0x00},{0x00,0x80},{0x01,0x3f},{0x02,0},{0x03,0x10},{0x04,0x10},
   {0x05,0},{0x06,3},{0x07,0},{0x08,0xff},{0x09,0x0c},{0x0a,0x0c},
   {0x0b,0},{0x0c,0},{0x0d,0x01},{0x0e,0x02},{0x12,0x00},{0x13,0x10},{0x14,0x1a},
   {0x15,0x40},{0x16,0x24},{0x17,0xcf},{0x1c,0x6a},{0x31,0x00},{0x32,0xb9},
   {0x37,0x08},{0x44,0x58}
  };
  for(auto& pair:regs){
    if(!writeReg(pair[0],pair[1])){stop();return false;}
    if(pair[0]==0 || pair[0]==13)delay(12);
  }
  if(!setVolume(volume)){stop();return false;}
  return true;
}
int level(){
  if(!active)return 0;
  int16_t data[480];size_t n=0;int largest=0;
  for(int i=0;i<6;i++){
    if(i2s_channel_read(stream.rxChan(),data,sizeof(data),&n,0)!=ESP_OK||n<4)break;
    for(size_t j=0;j<n/2;j++)largest=max(largest,abs((int)data[j]));
  }
  return min(100,int(24*log10f(1+largest)));
}
bool test(){
  if(!active)return false;
  if(volume<=0)return true;
  int16_t block[320]={};
  int amp=min(7500,max(600,4300*volume/70));
  digitalWrite(1,LOW);delay(15);
  bool ok=true;
  for(int i=0;i<40;i++){
    for(int j=0;j<160;j++){
      int u=(i%18)*160+j;
      float env=i>=36?0:min(1.f,min(u,2879-u)/300.f);
      int16_t v=int16_t(amp*env*sinf(6.2831853f*(i<18?523.25f:659.25f)*u/16000));
      block[2*j]=block[2*j+1]=v;
    }
    size_t written=0;
    if(i2s_channel_write(stream.txChan(),block,sizeof(block),&written,100)!=ESP_OK||written!=sizeof(block)){ok=false;break;}
  }
  delay(90);digitalWrite(1,HIGH);return ok;
}
bool playNotes(const float *freqs,int count,int noteMs,int amp){
  if(volume<=0)return true;
  bool wasActive=active;
  if(!wasActive&&!begin())return false;
  int scaled=min(8500,max(500,amp*volume/70));
  int16_t block[320]={};
  int blocksPerNote=max(1,noteMs/10);
  int samplesPerNote=blocksPerNote*160;
  digitalWrite(1,LOW);delay(15);
  bool ok=true;
  for(int n=0;n<count&&ok;n++){
    float f=freqs[n];
    for(int b=0;b<blocksPerNote;b++){
      for(int j=0;j<160;j++){
        int u=b*160+j;
        float env=min(1.f,min(u,samplesPerNote-1-u)/240.f);
        int16_t v=int16_t(scaled*env*sinf(6.2831853f*f*u/16000.f));
        block[2*j]=block[2*j+1]=v;
      }
      size_t written=0;
      if(i2s_channel_write(stream.txChan(),block,sizeof(block),&written,100)!=ESP_OK||written!=sizeof(block)){ok=false;break;}
    }
  }
  memset(block,0,sizeof(block));
  for(int i=0;i<4&&ok;i++){size_t w=0;i2s_channel_write(stream.txChan(),block,sizeof(block),&w,50);}
  delay(60);digitalWrite(1,HIGH);
  if(!wasActive)stop();
  return ok;
}
// 0 = gentle reminder, 1 = Pomodoro / timer done, 2 = alarm
bool chime(int kind){
  static const float remind[]={587.33f,880.0f};
  static const float done[]={523.25f,659.25f,783.99f};
  static const float alarm[]={659.25f,783.99f,1046.5f,783.99f};
  if(kind==0)return playNotes(remind,2,180,3000);
  if(kind==1)return playNotes(done,3,170,4200);
  return playNotes(alarm,4,170,5200);
}
bool preview(int value){
  if(value<=0)return false;
  int prev=volume;
  bool ok=setVolume(value)&&chime(0);
  return setVolume(prev)&&ok;
}
}
