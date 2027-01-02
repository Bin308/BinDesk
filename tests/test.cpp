#include "../firmware/BinDesk/Conversation.h"
#include "../firmware/BinDesk/GeminiLive.h"
#include "../firmware/BinDesk/Xiaozhi.h"
#include "../firmware/BinDesk/Memory.h"
#include "../firmware/BinDesk/Screen.h"
#include "../firmware/BinDesk/Package.h"
#include "../firmware/BinDesk/Settings.h"
#include "../firmware/BinDesk/WifiPicker.h"
#include <string>
#include <cassert>
#include <algorithm>
#include <vector>
using namespace Bin;
// Independently model the panel as observed on the 1.0.0 setup page.
// With MX clear, native X=0 appears on the top edge, and native Y=0 on the left.
static Point glass(int col,int row,uint8_t madctl){
  assert((madctl&0xA0)==0 && (madctl&0x08));
  return {row,(madctl&0x40)?319-col:col};
}
// Exercise the same picker the HTTP server uses, with a scripted radio.
struct TestRadio {
  struct Record {std::string name;int rssi;int locked;};
  struct {
    struct {bool available=true;bool begin(bool connect){assert(!connect);return available;}} STA;
    std::vector<Record> records;
    int timeout=0,complete=-1;
    void setScanTimeout(int t){timeout=t;}
    int scanNetworks(bool async,bool hidden,bool passive,int duration){
      assert(!async&&!hidden&&!passive&&duration==160&&timeout==3500);
      return int(records.size());
    }
    void scanDelete(){records.clear();}
    int scanComplete(){return complete;}
    std::string SSID(uint8_t i){return records.at(i).name;}
    int RSSI(uint8_t i){return records.at(i).rssi;}
    int encryptionType(uint8_t i){return records.at(i).locked;}
  } wifi;
  uint32_t at=0;
  int starts=0,cancels=0,startResult=-1;
  bool passive=false;
  uint32_t now(){return at;}
  int startScan(bool listen){starts++;passive=listen;return startResult;}
  void cancelScan(){cancels++;}
};
static void testPicker(){
  using S=WifiPicker::Status;
  TestRadio r;WifiPicker p;
  r.at=UINT32_MAX-100;
  r.wifi.records={{"Bàn", -42,3},{"", -43,0},{"Bàn",-53,3},{"Khách",-62,0},{"bad\nname",-70,0}};
  p.prepare(r);r.at+=300;
  assert(p.request(r,false)==S::Ready&&r.starts==0&&p.count==2&&r.wifi.records.empty());
  assert(!strcmp(p.rows,"-42\t1\tBàn\n-62\t0\tKhách\n"));
  assert(p.request(r,true)==S::Pending&&r.starts==1&&!r.passive);
  assert(p.request(r,true)==S::Pending&&r.starts==1); // no overlapping scans
  r.wifi.complete=0;
  assert(p.request(r,false)==S::Pending);
  r.at+=449;assert(p.request(r,false)==S::Pending&&r.starts==1);
  r.at+=1;assert(p.request(r,false)==S::Pending&&r.starts==2&&r.passive);
  r.wifi.records={{"New",-37,0}};r.wifi.complete=1;
  assert(p.request(r,false)==S::Ready&&p.count==1&&!strcmp(p.rows,"-37\t0\tNew\n"));
  r.at+=WifiPicker::ttlMs;
  assert(p.request(r,false)==S::Pending&&r.starts==3);
  r.wifi.complete=-1;p.close(r);assert(r.cancels==1&&!p.rows[0]&&p.count==0);
  r.wifi.STA.available=false;p.prepare(r);assert(p.count==WifiPicker::failed);
  r.startResult=-2;assert(p.request(r,false)==S::Pending);
  r.at+=500;assert(p.request(r,false)==S::Failed);
  r.startResult=0;assert(p.request(r,true)==S::Pending);
  r.at+=500;assert(p.request(r,false)==S::Empty&&p.count==0);
  for(int i=0;i<90;i++)r.wifi.records.push_back({std::string(30,'a')+std::to_string(10+i),-100,1});
  assert(p.collect(r,90,r.at)==64&&strlen(p.rows)<sizeof p.rows);
  p.close(r);assert(!p.rows[0]);
  puts("Wi-Fi picker: initial scan, cache, refresh, passive retry, errors, cancellation and bounds passed.");
}
static void testConversation(){
  std::vector<int16_t> pcm(VoiceGate::maxSamples);
  int16_t block[VoiceGate::frame*2]{};
  VoiceGate gate;
  auto feed=[&](int amplitude){
    for(unsigned i=0;i<VoiceGate::frame;i++)block[2*i]=int16_t(42+(i%2?amplitude:-amplitude));
    return gate.push(block,pcm.data());
  };
  for(int i=0;i<1500;i++){
    assert(!feed(i==255?6000:i<400?0:i<800?80:800)); // silence, isolated click, hum
    assert(!gate.heard&&gate.used<=6400&&gate.uploadSamples()==0);
  }
  assert(!gate.expired(29999)&&gate.expired(30000));
  // Quiet enclosed mic speech (AC peak ~65..85) and noisy room speech must both trigger reliably
  gate={};
  for(int i=0;i<30;i++)assert(!feed(6));
  for(int i=0;i<4;i++)assert(!feed(i%2?85:65));
  assert(gate.heard&&gate.uploadSamples()>0);
  gate={};
  for(int i=0;i<80;i++)assert(!feed(180));
  for(int i=0;i<4;i++)assert(!feed(i%2?480:410));
  assert(gate.heard&&gate.uploadSamples()>0);
  // Manual forceStart triggers capture even during silence
  gate={};
  assert(!feed(0)&&!gate.heard);
  gate.forceStart();
  assert(!feed(0)&&gate.heard&&gate.uploadSamples()>0);
  gate={};
  for(int i=0;i<1480;i++)assert(!feed(20));
  for(int i=0;i<6;i++)assert(!feed(i%2?1200:800));
  assert(gate.heard&&!gate.expired(31000)&&gate.used<=VoiceGate::frame*25);
  assert(pcm[gate.used-6*VoiceGate::frame]==42-800); // leading syllable preserved
  for(int i=0;i<40;i++)assert(!feed(12)); // 0.8 s mid-sentence pause must NOT end turn
  assert(!feed(950)&&!feed(950)); // 40 ms speech resumption resets silence counter
  // Room noise + isolated 20 ms noise spike must NOT prevent end-of-speech cutoff
  for(int i=0;i<59;i++)assert(!feed(i==20?1200:35));
  assert(feed(35)&&gate.heard&&gate.quietMs==1200);
  assert(gate.uploadSamples()==gate.used-1040*16);
  gate={};
  for(unsigned i=0;i<600;i++)assert(feed(i%2?2200:1400)==(i==599));
  assert(gate.uploadSamples()==VoiceGate::maxSamples);
  assert(endConversation(" Dừng trò chuyện!")&&endConversation("Tạm biệt Bin.")&&endConversation("Thôi nghỉ đi."));
  assert(!endConversation("Đừng dừng trò chuyện")&&!endConversation("Tạm biệt Bin là gì?"));

  VoiceSession session;
  char out[VoiceSession::historyCap]{};
  session.open();
  session.complete(100,"Câu đầu","Câu trả lời");
  session.complete(110,"lặp","lặp");
  assert(!session.takeNext(449)&&session.takeNext(450)&&!session.takeNext(451)&&session.count==1);
  for(unsigned i=1;i<=4;i++){
    session.complete(1000*i,"Ở \"Huế\"?","Nắng.\nMưa\\gió.");
    assert(session.takeNext(1000*i+350));
  }
  assert(session.count==4&&session.serialize(out,sizeof out)&&!strstr(out,"Câu đầu"));
  assert(strstr(out,R"({"role":"user","parts":[{"text":"Ở \"Huế\"?"}]},{"role":"model","parts":[{"text":"Nắng.\nMưa\\gió."}]},)")==out);
  assert(!session.serialize(out,20));
  std::string q(256,'"'),a(512,'\\');
  for(int i=0;i<4;i++){
    session.complete(i,q.c_str(),a.c_str());
    assert(session.takeNext(500));
  }
  assert(session.serialize(out,sizeof out));
  session.complete(100,"x","y");
  session.close(); // exit, network loss or pending alarm during rearm
  session.complete(101,"late","reply");
  assert(!session.takeNext(600)&&!session.running&&session.count==0&&session.serialize(out,sizeof out)&&!out[0]);
  assert(session.turns[0].question[0]==0&&session.turns[3].answer[0]==0);
  puts("Voice: idle gate, onset, pause, cutoff, holdoff, bounded context, escaping and exit passed.");
}
static void testGeminiLive(){
  using namespace Bin::Live;
  // 1. RFC 6455 encode + masked/unmasked + fragmented + interleaved Ping + Close frame decoding
  uint8_t rx[2048]{}, msgBuf[2048]{}, frame[512]{};
  WsReader r;r.init(rx,sizeof rx,msgBuf,sizeof msgBuf);
  const uint8_t mask[4]={0x12,0x34,0x56,0x78};
  const char *hello="{\"setupComplete\":{}}";
  size_t flen=wsEncodeFrame(OP_TEXT,reinterpret_cast<const uint8_t*>(hello),strlen(hello),mask,frame,sizeof frame);
  assert(flen==strlen(hello)+6);
  // Feed split across two reads to verify streaming boundary handling
  assert(r.append(frame,5));
  WsMessage out;assert(r.next(out)==0);
  assert(r.append(frame+5,flen-5)&&r.next(out)==1);
  assert(out.opcode==OP_TEXT&&out.len==strlen(hello)&&!memcmp(out.data,hello,out.len));

  // Unmasked fragmented server binary JSON with an interleaved Ping control frame
  const char *part1="{\"serverContent\":{\"turn";
  const char *part2="Complete\":true}}";
  uint8_t f1[64]{0x02,uint8_t(strlen(part1))}; // FIN=0, OP_BIN
  memcpy(f1+2,part1,strlen(part1));
  uint8_t ping[6]{0x89,4,'p','i','n','g'};     // FIN=1, OP_PING
  uint8_t f2[64]{0x80,uint8_t(strlen(part2))}; // FIN=1, OP_CONT
  memcpy(f2+2,part2,strlen(part2));
  uint8_t closeF[8]{0x88,6,0x03,0xF0,'b','a','d','!'}; // 1008 + "bad!"
  assert(r.append(f1,2+strlen(part1))&&r.append(ping,sizeof ping)&&r.append(f2,2+strlen(part2))&&r.append(closeF,sizeof closeF));
  assert(r.next(out)==1&&out.opcode==OP_PING&&out.len==4&&!memcmp(out.data,"ping",4));
  assert(r.next(out)==1&&out.opcode==OP_BIN&&!strcmp(reinterpret_cast<const char*>(out.data),"{\"serverContent\":{\"turnComplete\":true}}"));
  assert(r.next(out)==1&&out.opcode==OP_CLOSE&&out.closeCode==1008&&!strcmp(reinterpret_cast<const char*>(out.data),"bad!"));
  assert(r.next(out)==0);

  // 2. Gemini Live setup, audio chunk, audioStreamEnd, toolResponse builders + 6 voices + softGain limiter
  AiSettings ai;
  char livePatch[]="gemini-live\tAIzaLiveKey\t1\t2\t";
  assert(patchAi(livePatch,ai)&&!strcmp(ai.url,"gemini-live")&&isGeminiUrl(ai.url)&&aiConfigured(ai)&&ai.voice==2);
  std::vector<char> setup(8192),sys(2048),esc(4096);
  size_t slen=buildLiveSetup("gemini-live-1",ai,"Lầy lội \"vui tính\"\nthích in 3D","Gio 18:00",
                             setup.data(),setup.size(),sys.data(),sys.size(),esc.data(),esc.size());
  assert(slen>200&&strstr(setup.data(),"models/gemini-live-1")&&strstr(setup.data(),"\"voiceName\":\"Fenrir\"")
         &&strstr(setup.data(),"\"bin_cmd\"")&&strstr(setup.data(),"\"outputAudioTranscription\"")
         &&strstr(setup.data(),"\"automaticActivityDetection\":{\"disabled\":true}"));
  assert(softGain(10000)==15000&&softGain(-10000)==-15000&&softGain(32000)==27000&&softGain(-32768)>=-30000);
  uint8_t rawPcm[6]={1,2,3,4,5,6};
  char jbuf[512]{};
  assert(buildActivityStart(jbuf,sizeof jbuf)>0&&strstr(jbuf,"\"activityStart\":{}"));
  assert(buildAudioChunk(rawPcm,sizeof rawPcm,jbuf,sizeof jbuf)>0
         &&strstr(jbuf,"\"audio\":{\"mimeType\":\"audio/pcm;rate=16000\",\"data\":\"AQIDBAUG\"}"));
  assert(buildActivityEnd(jbuf,sizeof jbuf)>0&&strstr(jbuf,"\"activityEnd\":{}"));
  assert(buildToolResponse("call_1","bin_cmd",true,jbuf,sizeof jbuf)>0
         &&strstr(jbuf,"\"id\":\"call_1\"")&&strstr(jbuf,"\"result\":\"ok\""));

  // 3. Incoming serverContent + audio inlineData + transcriptions + toolCall parsing
  const char *srvMsg=
    "{\"serverContent\":{\"modelTurn\":{\"parts\":["
    "{\"inlineData\":{\"mimeType\":\"audio/pcm;rate=24000\",\"data\":\"AQIDBA==\"}},"
    "{\"inlineData\":{\"mimeType\":\"audio/pcm;rate=24000\",\"data\":\"BQYHCA==\"}}"
    "]},\"inputTranscription\":{\"text\":\"B\\u1eadt \\u0111\\u00e8n\"},"
    "\"outputTranscription\":{\"text\":\"Ok lu\\u00f4n!\"},\"turnComplete\":true},"
    "\"toolCall\":{\"functionCalls\":[{\"id\":\"tc_9\",\"name\":\"bin_cmd\",\"args\":{\"cmd\":\"bright:80\"}}]}}";
  LiveEvent ev;uint8_t pcmOut[32]{};
  parseLiveEvent(srvMsg,ev,pcmOut,sizeof pcmOut);
  assert(ev.turnComplete&&!ev.interrupted&&ev.pcmBytes==8&&pcmOut[0]==1&&pcmOut[7]==8);
  assert(!strcmp(ev.inputText,"Bật đèn")&&!strcmp(ev.outputText,"Ok luôn!"));
  assert(ev.hasToolCall&&!strcmp(ev.toolId,"tc_9")&&!strcmp(ev.toolName,"bin_cmd")&&!strcmp(ev.toolCmd,"bright:80"));
  char sub[16]{};
  appendTranscript(sub,sizeof sub,"Xin chào ");
  appendTranscript(sub,sizeof sub,"Việt Nam!");
  assert(strstr(sub,"Xin chào")&&strlen(sub)<sizeof sub);
  puts("Gemini Live: RFC 6455 framing, fragments, ping/close, setup, PCM chunks, transcripts and toolCall passed.");
}
static void testMemoryAndPrefs(){
  AiPrefs ap;
  char p1[]="0\t2\t1\t0";
  assert(patchAiPrefs(p1,ap)&&ap.memoryOn==0&&ap.micSens==2&&ap.micMute==1&&ap.greetOn==0);
  char pBad[]="1\t5\t0\t1";
  assert(!patchAiPrefs(pBad,ap)&&ap.micSens==2);
  ap.micSens=9;clampAiPrefs(ap);assert(ap.micSens==1);

  MemoryStore ms;
  assert(ms.add("Tên chủ nhân là Bin")&&!ms.add("Tên chủ nhân là Bin")); // dedup
  assert(ms.add("- Thích in 3D Bambu Lab  \n")&&ms.count==2);
  char buf[512]{}, pr[512]{};
  assert(ms.serialize(buf,sizeof buf)>0&&strstr(buf,"Thích in 3D Bambu Lab")!=nullptr);
  assert(ms.formatPrompt(pr,sizeof pr)>0&&strstr(pr,"- Tên chủ nhân là Bin\n")!=nullptr);
  MemoryStore ms2;ms2.load(buf);
  assert(ms2.count==2&&!strcmp(ms2.items[1],"Thích in 3D Bambu Lab"));
  assert(ms2.removeMatching("bambu")==1&&ms2.count==1);
  for(int i=0;i<40;i++){char line[32];snprintf(line,sizeof line,"Mục %d",i);ms2.add(line);}
  assert(ms2.count==MemoryStore::maxItems&&!strcmp(ms2.items[MemoryStore::maxItems-1],"Mục 39"));
  ms2.clear();assert(ms2.count==0);

  VoiceAction va;
  assert(parseVoiceCommand("mem:add:Thích uống cà phê sữa",va)&&va.kind==VoiceAction::Kind::MemAdd
         &&!strcmp(va.text,"Thích uống cà phê sữa"));
  assert(parseVoiceCommand("mem:del:cà phê",va)&&va.kind==VoiceAction::Kind::MemDel);
  assert(parseVoiceCommand("mem:clear",va)&&va.kind==VoiceAction::Kind::MemClear);
  assert(parseVoiceCommand("expr:love",va)&&va.kind==VoiceAction::Kind::ExprSet&&!strcmp(va.text,"love"));
  assert(!parseVoiceCommand("expr:invalid",va)&&!parseVoiceCommand("mem:add:   ",va));

  char gr[96]{};
  assert(greetingSlot(7)==0&&greetingSlot(12)==1&&greetingSlot(15)==2&&greetingSlot(20)==3&&greetingSlot(23)==4&&greetingSlot(2)==4);
  assert(greetingFor(8,1,gr,sizeof gr)==Expr::Happy&&strstr(gr,"sếp")!=nullptr);
  assert(greetingFor(23,0,gr,sizeof gr)==Expr::Sleepy&&gr[0]!=0);
  assert(inferExpr("Xin lỗi bạn nhé!")==Expr::Sad);
  assert(inferExpr("Cảm ơn sếp nhiều, thương quá!")==Expr::Love);
  assert(inferExpr("Trời ơi thật luôn hả?")==Expr::Surprised);
  assert(inferExpr("Chúc ngủ ngon nhé!")==Expr::Sleepy);

  // Verify memories inject cleanly into both Live setup and REST system prompt
  AiSettings ai;strcpy(ai.url,"gemini-live");strcpy(ai.token,"AIzaTest");
  std::vector<char> setup(8192),sys(2048),esc(4096);
  size_t slen=Bin::Live::buildLiveSetup("gemini-live-1",ai,"","Gio 09:00",
    setup.data(),setup.size(),sys.data(),sys.size(),esc.data(),esc.size(),pr,true);
  assert(slen>200&&strstr(setup.data(),"mem:add:")&&strstr(setup.data(),"Bambu Lab"));
  buildPersonaPrompt(ai,"","Gio 09:00",sys.data(),sys.size(),pr,true);
  assert(strstr(sys.data(),"Bambu Lab")&&strstr(sys.data(),"mem:add:"));

  // Verify mic sensitivity (high sens=2 picks up quieter voice; low sens=0 rejects moderate noise)
  std::vector<int16_t> pcm(VoiceGate::maxSamples);
  int16_t blk[VoiceGate::frame*2]{};
  auto runFeed=[&](VoiceGate &g,int amp){
    for(unsigned i=0;i<VoiceGate::frame;i++)blk[2*i]=int16_t(i%2?amp:-amp);
    return g.push(blk,pcm.data());
  };
  VoiceGate gHigh;gHigh.sens=2;
  for(int i=0;i<25;i++)runFeed(gHigh,4);
  for(int i=0;i<4;i++)runFeed(gHigh,i%2?55:48);
  assert(gHigh.heard);
  VoiceGate gLow;gLow.sens=0;
  for(int i=0;i<25;i++)runFeed(gLow,15);
  for(int i=0;i<6;i++)runFeed(gLow,i%2?85:70);
  assert(!gLow.heard);
  puts("Memory, AiPrefs, greetings, contextual expressions and mic sensitivity passed.");
}
static void testXiaozhi(){
  using namespace Bin::Xiaozhi;
  // 1. MAC & deterministic UUID + URL parser
  char mac[18]{}, uuid[37]{};
  formatMac(0x0000112233445566ULL,mac);
  formatUuid(0x0000112233445566ULL,uuid);
  assert(!strcmp(mac,"66:55:44:33:22:11")&&strlen(uuid)==36&&uuid[14]=='4');
  bool tls=false;int port=0;char host[64]{}, path[64]{};
  assert(parseWsUrl("wss://api.tenclass.net/xiaozhi/v1/",tls,host,sizeof host,port,path,sizeof path)
         &&tls&&port==443&&!strcmp(host,"api.tenclass.net")&&!strcmp(path,"/xiaozhi/v1/"));
  assert(parseWsUrl("ws://192.168.1.25:8000/xiaozhi/v1/",tls,host,sizeof host,port,path,sizeof path)
         &&!tls&&port==8000&&!strcmp(host,"192.168.1.25")&&!strcmp(path,"/xiaozhi/v1/"));
  assert(!parseWsUrl("https://bad",tls,host,sizeof host,port,path,sizeof path));

  // 2. OTA activation code & websocket config parsing
  OtaInfo ota;
  assert(parseOtaReply("{\"activation\":{\"code\":\"654321\",\"message\":\"Bind device\"}}",ota)
         &&ota.hasActivation&&!strcmp(ota.code,"654321")&&!ota.hasWebsocket);
  assert(parseOtaReply("{\"websocket\":{\"url\":\"wss://api.tenclass.net/xiaozhi/v1/\",\"token\":\"tok99\",\"version\":3}}",ota)
         &&!ota.hasActivation&&ota.hasWebsocket&&!strcmp(ota.wsToken,"tok99")&&ota.wsVersion==3);

  // 3. BinaryProtocol v1/v2/v3 Opus frame pack & unpack
  const uint8_t sampleOpus[5]={0xAA,0xBB,0xCC,0xDD,0xEE};
  uint8_t wire[32]{};
  const uint8_t *outPtr=nullptr;size_t outLen=0;
  for(int ver:{1,2,3}){
    size_t wlen=packAudioFrame(ver,sampleOpus,sizeof sampleOpus,wire,sizeof wire);
    assert(wlen>0&&unpackAudioFrame(ver,wire,wlen,outPtr,outLen)&&outLen==5&&!memcmp(outPtr,sampleOpus,5));
  }

  // 4. Server JSON messages (hello, stt, llm emotion, tts, mcp) + JSON-RPC 2.0 MCP replies
  ServerMsg m;
  parseServerMsg("{\"type\":\"hello\",\"transport\":\"websocket\",\"session_id\":\"s-42\",\"audio_params\":{\"sample_rate\":16000}}",m);
  assert(m.type==MsgType::Hello&&!strcmp(m.sessionId,"s-42")&&m.sampleRate==16000);
  parseServerMsg("{\"type\":\"llm\",\"emotion\":\"loving\"}",m);
  assert(m.type==MsgType::Llm&&mapEmotion(m.emotion)==Expr::Love);
  parseServerMsg("{\"type\":\"tts\",\"state\":\"sentence_start\",\"text\":\"Xin chào sếp!\"}",m);
  assert(m.type==MsgType::Tts&&!strcmp(m.state,"sentence_start")&&!strcmp(m.text,"Xin chào sếp!"));
  parseServerMsg("{\"type\":\"mcp\",\"payload\":{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"tools/call\",\"params\":{\"name\":\"self.bin.command\",\"arguments\":{\"cmd\":\"alarm:on:07:00\"}}}}",m);
  assert(m.type==MsgType::Mcp&&m.mcpHasId&&m.mcpId==7&&!strcmp(m.mcpCmd,"alarm:on:07:00"));
  char reply[1024]{};
  assert(buildMcpReply("s-42",m,true,true,reply,sizeof reply)>0&&strstr(reply,"\"id\":7")&&strstr(reply,"\"isError\":false"));
  parseServerMsg("{\"type\":\"mcp\",\"payload\":{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/list\"}}",m);
  assert(buildMcpReply("s-42",m,true,true,reply,sizeof reply)>0&&strstr(reply,"self.bin.command"));

  // 5. AiSettings accepts "xiaozhi" with no API key required
  AiSettings ai;
  char xzPatch[]="xiaozhi\t\t\t\t";
  assert(patchAi(xzPatch,ai)&&isXiaozhiUrl(ai.url)&&aiConfigured(ai));
  puts("Xiaozhi: MAC/UUID, WS URL, OTA activation, BinaryProtocol v1-v3, emotions and MCP passed.");
}
int main(){
  testXiaozhi();
  testMemoryAndPrefs();
  testGeminiLive();
  testConversation();
  testPicker();
  assert(axisMask(255,255)==0);
  for(bool flipped:{false,true}){
    for(int row=0;row<480;++row)for(int col=0;col<320;++col){
      auto src=logical(col,row,flipped);
      auto old=glass(col,row,0x08),fixed=glass(col,row,displayMadctl);
      int x=flipped?479-src.x:src.x, y=flipped?319-src.y:src.y;
      assert(old.x==x && old.y==319-y);
      assert(fixed.x==x && fixed.y==y);
    }
  }
  for(bool flip:{false,true})for(int m=0;m<4;m++){
    assert(axisMask(255,m^1)==m);
    assert(axisMask(m,m)==m);
    Point raw[4];
    for(int i=0;i<4;i++){
      Point t=targets[i],p=native(t.x,t.y,flip);
      raw[i]={m&1?319-p.x:p.x,m&2?479-p.y:p.y};
    }
    assert(detect(raw,flip)==m);
    raw[0]=raw[1];assert(detect(raw,flip)==-1);
    for(int y=0;y<320;y++)for(int x=0;x<480;x++){
      Point p=native(x,y,flip),q=touch(m&1?319-p.x:p.x,m&2?479-p.y:p.y,flip,m);
      assert(x==q.x&&y==q.y);
    }
  }
  Package::Header h;
  static_assert(sizeof h==224);
  assert(!h.valid(1248,2000));
  memcpy(h.h,"BINDESK-S3P1",12);uint32_t version=BIN_RELEASE;
  memcpy(h.h+12,&version,4);h.h[17]=4;h.h[143]=72;
  assert(h.valid(1248,1024));assert(!h.valid(1249,1024));assert(!h.valid(1248,1023));
  h.h[0]=0xe9;assert(!h.valid(1248,1024));
  // GitHub release tag and redirect URL validation
  {
    uint32_t rel=0;char tag[20]{};
    assert(Package::parseTag("https://github.com/Bin308/BinDesk/releases/tag/v1.2.3",rel,tag,sizeof tag));
    assert(rel==10203&&strcmp(tag,"v1.2.3")==0);
    assert(Package::parseTag("/Bin308/BinDesk/releases/tag/v12.0.99?foo=1",rel,tag,sizeof tag));
    assert(rel==120099&&strcmp(tag,"v12.0.99")==0);
    assert(!Package::parseTag("https://github.com/Bin308/BinDesk/releases/tag/v01.2.3",rel,tag,sizeof tag));
    assert(!Package::parseTag("https://github.com/Bin308/BinDesk/releases/tag/v1.2.3-rc1",rel,tag,sizeof tag));
    assert(!Package::parseTag("https://github.com/Bin308/BinDesk/releases",rel,tag,sizeof tag));
    assert(Package::validAssetUrl("https://github.com/Bin308/BinDesk/releases/download/v1.1.1/BinDesk_ES3C40P_v1.1.1_OTA.bin"));
    assert(Package::validAssetUrl("https://objects.githubusercontent.com/github-production-release-asset/123?sig=abc"));
    assert(Package::validAssetUrl("https://release-assets.githubusercontent.com/a/b"));
    assert(!Package::validAssetUrl("http://github.com/a/b"));
    assert(!Package::validAssetUrl("https://evilgithub.com/a/b"));
    assert(!Package::validAssetUrl("https://github.com@evil.com/a/b"));
    assert(!Package::validAssetUrl("https://.githubusercontent.com/a/b"));
    assert(!Package::validAssetUrl("https://github.com/a b"));
  }
  Ui ui;
  std::vector<Color> frame(480*320+2,0x7bde);ui.g.buf=&frame[1];
  auto run=[&](Page p,const char *file){
    ui.page=p;ui.draw();assert(frame.front()==0x7bde&&frame.back()==0x7bde);
    if(!file)return;
    FILE *out=fopen(file,"wb");assert(out);fprintf(out,"P6\n480 320\n255\n");
    for(int i=0;i<480*320;i++){
      Color c=ui.g.buf[i];fputc((c>>11)*255/31,out);fputc(((c>>5)&63)*255/63,out);fputc((c&31)*255/31,out);
    } fclose(out);
  };
  run(Page::Boot,"boot.ppm");run(Page::Home,"offline.ppm");
  ui.online=ui.web=ui.touchOk=ui.nvs=ui.codec=true;ui.volume=65;ui.mem=8;
  strcpy(ui.clock,"09:41");strcpy(ui.date,"Thứ bảy, 02/01/2027");strcpy(ui.status,"Giờ Việt Nam");
  run(Page::Home,"home.ppm");run(Page::Face,"face.ppm");run(Page::Test,"test.ppm");
  strcpy(ui.ip,"192.168.100.200");strcpy(ui.pin,"123456");ui.remain=600;
  run(Page::Manage,"manage.ppm");ui.apOpen=true;strcpy(ui.ap,"Bin-9F65");strcpy(ui.password,"TEST123456");
  for(int count:{-2,-1,0,64}){ui.wifiCount=count;run(Page::Network,nullptr);}
  ui.progress=-1;run(Page::Progress,nullptr);ui.progress=0;ui.wifiCount=7;
  run(Page::Network,"wifi.ppm");run(Page::Calibrate,nullptr);run(Page::Progress,nullptr);
  strcpy(ui.digest,"DB9F6A33C454A6555234");strcpy(ui.version,"Bin v" BIN_VERSION);run(Page::Confirm,"confirm.ppm");
  run(Page::Notice,nullptr);run(Page::Install,nullptr);
  run(Page::Menu,"menu.ppm");
  // Menu hit areas
  assert(menuTile(15,100)==-1&&menuTile(16,70)==0&&menuTile(159,157)==0&&menuTile(160,100)==-1);
  assert(menuTile(168,100)==1&&menuTile(463,257)==5&&menuTile(464,200)==-1&&menuTile(100,258)==-1);
  assert(menuTile(100,170)==3&&menuTile(250,200)==4&&menuTile(300,60)==-1);
  // Every expression, gaze, blink and breathing offset stays inside the columns sent
  // by the partial redraw, so the rest of the panel never goes stale.
  std::vector<Pose> poses;
  for(int e=0;e<11;e++)for(int gx:{-10,10})for(int gy:{-6,6})for(int bob:{-2,2})for(int open:{0,8,30,50,100}){
    Pose p;p.expr=Expr(e);p.gx=gx;p.gy=gy;p.bob=bob;p.open=open;
    if(p.expr==Expr::Speaking)p.talk=75;
    poses.push_back(p);
    if(p.expr==Expr::Sleep&&open==100)for(int z=0;z<30;z++){p.zz=z;poses.push_back(p);}
  }
  std::vector<Color> ref(480*320);
  for(Page page:{Page::Home,Page::Face,Page::Boot}){
    Span c=page==Page::Boot?Span{120,360}:faceColumns(page);
    for(int sh:{0,8,14}){
      ui.shift=sh;
      ui.pose=Pose();ui.page=page;ui.draw();std::copy(ui.g.buf,ui.g.buf+480*320,ref.begin());
      for(const Pose &p:poses){
        ui.pose=p;ui.draw();assert(frame.front()==0x7bde&&frame.back()==0x7bde);
        for(int y=0;y<320;y++)for(int x=0;x<480;x++)if(x<c.left||x>c.right)assert(ui.g.buf[y*480+x]==ref[y*480+x]);
      }
    }
  }
  ui.shift=0;
  run(Page::Wash,nullptr);
  for(int s=0;s<15;s++){auto o=shiftOffset(s);assert(abs(o.x)<=4&&abs(o.y)<=3);}
  // Vietnamese lunar calendar (UTC+7): Tet 2025..2028 and 2025 leap month 6
  {
    auto l=Lunar::convert(29,1,2025);assert(l.day==1&&l.month==1&&l.year==2025&&!l.leap);
    char cc[20];Lunar::canChiYear(l.year,cc,sizeof cc);assert(strcmp(cc,"Ất Tỵ")==0);
    l=Lunar::convert(25,7,2025);assert(l.day==1&&l.month==6&&l.year==2025&&l.leap);
    l=Lunar::convert(17,2,2026);assert(l.day==1&&l.month==1&&l.year==2026&&!l.leap);
    Lunar::canChiYear(l.year,cc,sizeof cc);assert(strcmp(cc,"Bính Ngọ")==0);
    l=Lunar::convert(6,2,2027);assert(l.day==1&&l.month==1&&l.year==2027&&!l.leap);
    Lunar::canChiYear(l.year,cc,sizeof cc);assert(strcmp(cc,"Đinh Mùi")==0);
    l=Lunar::convert(26,1,2028);assert(l.day==1&&l.month==1&&l.year==2028&&!l.leap);
  }
  // Lunar day continuity around the two former day-zero boundaries.
  for(int y:{2054,2062}){
    int m=y==2054?5:4,d=y==2054?7:9;
    auto day=Lunar::convert(d,m,y).day;
    assert(day>=29&&day<=30&&Lunar::convert(d-1,m,y).day==day-1&&Lunar::convert(d+1,m,y).day==1);
  }
  {
    DeskSettings desk;desk.alarmOn=true;desk.alarmMin=3;
    char partial[]="Test\t0\t0\t\t\t\t\t45\t\t\t\t";
    assert(patchDesk(partial,desk)&&desk.lat==0&&desk.lon==0&&desk.alarmOn&&desk.alarmMin==3&&desk.restMins==45);
    char invalid[]="New\t0\t1\t\t\t256\t\t\t\t\t\t";
    char badGeo[]="\tnan\t\t\t\t\t\t\t\t\t\t";
    assert(!patchDesk(invalid,desk)&&!patchDesk(badGeo,desk)&&!strcmp(desk.city,"Test")&&desk.lon==0);
    DisplaySettings disp;disp.dev.volume=30;
    char theme[]="\t\t3\t",malformed[]="0\t1\t2\t3",missing[]="70\t2\t2";
    assert(patchDisplay(theme,disp)&&disp.dev.theme==3&&disp.dev.volume==30&&disp.light==65);
    assert(!patchDisplay(malformed,disp)&&!patchDisplay(missing,disp)&&disp.light==65);
    TimerState timer;timer.adjust(-240);timer.toggle(0);
    timer.toggle(1250);timer.toggle(3000); // paused for 1750 ms
    assert(!timer.tick(61749)&&timer.remainSec==1&&timer.tick(61750)&&!timer.tick(62750));
    PomoState pomo;pomo.toggle(0);assert(pomo.tick(1510000)&&pomo.completed==1);
    AlarmState alarm;assert(alarm.check(15,7,3,desk,1510000));
    for(auto kind:{AlertKind::Alarm,AlertKind::Timer,AlertKind::Pomo}){
      assert(pendingAlert(alarm,timer,pomo)==kind);
      dismiss(kind,alarm,timer,pomo,kind==AlertKind::Alarm,1510000);
    }
    assert(pendingAlert(alarm,timer,pomo)==AlertKind::None);
    assert(!alarm.check(15,7,7,desk,1809999)&&alarm.check(15,7,8,desk,1810000));
  }
  // Desk utilities: night mode, timer, Pomodoro, alarm, reminders, Open-Meteo JSON, care tiles
  {
    DeskSettings s;clampSettings(s);
    assert(isNightHour(22,s)&&isNightHour(0,s)&&isNightHour(5,s)&&!isNightHour(6,s)&&!isNightHour(12,s));
    s.nightOn=false;assert(!isNightHour(23,s));
    s.nightOn=true;s.nightStart=1;s.nightEnd=5;
    assert(isNightHour(2,s)&&!isNightHour(0,s)&&!isNightHour(5,s));
    TimerState tm;tm.adjust(-240);assert(tm.remainSec==60);
    tm.toggle(0);bool rang=false;
    for(int i=0;i<60;i++)if(tm.tick((i+1)*1000))rang=true;
    assert(rang&&tm.ringing&&!tm.running&&tm.remainSec==0);
    PomoState pm;
    for(int c=0;c<4;c++){
      pm.ringing=false;pm.remainSec=1;pm.toggle(0);assert(pm.tick(1000)&&pm.completed==c+1);
      assert(pm.phase==(c==3?PomoState::Phase::LongBreak:PomoState::Phase::ShortBreak));
      pm.ringing=false;pm.remainSec=1;pm.toggle(0);assert(pm.tick(1000)&&pm.phase==PomoState::Phase::Focus);
    }
    AlarmState al;s.alarmOn=true;s.alarmHour=7;s.alarmMin=30;
    assert(al.check(10,7,30,s,0)&&al.ringing);
    assert(!al.check(10,7,30,s,0));
    al.snooze(0);assert(!al.ringing&&al.snoozeAt==300000);
    bool snoozed=false;for(int i=0;i<300;i++)if(al.check(10,7,35,s,(i+1)*1000))snoozed=true;
    assert(snoozed&&al.ringing);al.stop();assert(!al.ringing);
    ReminderState rm;s.waterMins=1;s.restMins=2;
    assert(rm.tick(s,true,false)==RemindKind::None);
    RemindKind got=RemindKind::None;
    for(int i=0;i<60;i++)got=rm.tick(s,false,false);
    assert(got==RemindKind::Water);
    WeatherData wd;
    const char *sample=
      "{\"current_units\":{\"temperature_2m\":\"°C\",\"relative_humidity_2m\":\"%\",\"weather_code\":\"wmo\"},"
      "\"current\":{\"temperature_2m\":26.6,\"relative_humidity_2m\":74,\"weather_code\":2},"
      "\"daily_units\":{\"temperature_2m_max\":\"°C\",\"temperature_2m_min\":\"°C\"},"
      "\"daily\":{\"temperature_2m_max\":[29.4],\"temperature_2m_min\":[21.2]}}";
    assert(parseOpenMeteo(sample,wd)&&wd.valid&&wd.temp==27&&wd.hi==29&&wd.lo==21&&wd.humidity==74);
    assert(wd.icon==WeatherIcon::Partly&&strcmp(wd.desc,"Ít mây")==0);
    assert(!parseOpenMeteo("{\"error\":true}",wd));
    assert(careTile(20,80)==0&&careTile(300,80)==1&&careTile(20,180)==2&&careTile(300,180)==3);
    assert(careTile(235,80)==-1&&careTile(20,160)==-1);
    ui.weather=wd;Lunar::formatShort(Lunar::convert(6,2,2027),ui.lunar,sizeof ui.lunar);
    run(Page::Weather,"weather.ppm");
    for(int tab=0;tab<3;tab++){ui.toolTab=tab;run(Page::Tools,tab==0?"tools.ppm":nullptr);}
    run(Page::Care,"care.ppm");
    strcpy(ui.alertTitle,"Đến giờ uống nước!");strcpy(ui.alertSub,"Uống một ngụm nước mát nhé");
    ui.alertIsAlarm=false;run(Page::Alert,nullptr);
    ui.alertIsAlarm=true;run(Page::Alert,nullptr);
    // Themes, home layouts, Page::Style and background cache theme invalidation
    DevicePrefs dv;dv.volume=250;dv.theme=99;dv.homeStyle=9;clampDevice(dv);
    assert(dv.volume==70&&dv.theme==0&&dv.homeStyle==0);
    std::vector<Color> bgCache(480*320),prev(480*320);
    ui.cache=bgCache.data();
    for(int th=0;th<themeCount;th++){
      ui.dev.theme=uint8_t(th);
      ui.dev.homeStyle=uint8_t(th%styleCount);
      run(Page::Home,nullptr);
      if(th>0)assert(!std::equal(prev.begin(),prev.end(),ui.g.buf));
      std::copy(ui.g.buf,ui.g.buf+480*320,prev.begin());
      run(Page::Style,th==0?"style.ppm":nullptr);
    }
    ui.dev={};ui.cache=nullptr;
    // Voice assistant protocol (v2.0): AiSettings patch, BINV1 header, WAV, base64, commands, Page::Voice
    AiSettings ai;
    char aiPatch[]="http://192.168.1.9:8787/\tsecret99\t1\t1\tLầy lội vui tính";
    assert(patchAi(aiPatch,ai)&&!strcmp(ai.url,"http://192.168.1.9:8787")&&!strcmp(ai.token,"secret99"));
    assert(ai.persona==1&&ai.voice==1&&!strcmp(ai.custom,"Lầy lội vui tính"));
    char aiClearTok[]="\t-\t4\t\t";
    assert(patchAi(aiClearTok,ai)&&!ai.token[0]&&ai.persona==4&&!strcmp(ai.url,"http://192.168.1.9:8787"));
    char aiBadUrl[]="ftp://bad\t\t\t\t";
    assert(!patchAi(aiBadUrl,ai));
    char aiGem[]="gemini\tAIzaFreeTestKey\t\t\t";
    assert(patchAi(aiGem,ai)&&!strcmp(ai.url,"gemini")&&aiConfigured(ai));
    ai.token[0]=0;assert(!aiConfigured(ai));
    // Gemini JSON escape/parse, in-place base64 decode and 24k->16k resampler
    char esc[64]{};jsonEscape("Hi \"Bin\"\nOK",esc,sizeof esc);assert(!strcmp(esc,"Hi \\\"Bin\\\"\\nOK"));
    const char *gemResp=
      "{\"candidates\":[{\"content\":{\"parts\":[{\"text\":"
      "\"{\\\"user_text\\\":\\\"\\u0110\\u1eb7t h\\u1eb9n gi\\u1edd 5 ph\\u00fat\\\","
      "\\\"reply\\\":\\\"Ok lu\\u00f4n s\\u1ebfp \\u01a1i!\\\",\\\"expr\\\":\\\"love\\\","
      "\\\"commands\\\":[\\\"timer:300\\\",\\\"bad:cmd\\\",\\\"theme:1\\\"]}\"}]}}]}";
    Expr gex=Expr::Neutral;char gu[128]{},gr[128]{},gc[128]{};
    assert(parseGeminiReply(gemResp,gex,gu,sizeof gu,gr,sizeof gr,gc,sizeof gc));
    assert(gex==Expr::Love&&!strcmp(gu,"Đặt hẹn giờ 5 phút")&&!strcmp(gr,"Ok luôn sếp ơi!")&&!strcmp(gc,"timer:300\ntheme:1"));
    // Gemini 3.x thinking part before JSON text part must be skipped cleanly
    const char *gemThink=
      "{\"candidates\":[{\"content\":{\"parts\":["
      "{\"thought\":true,\"text\":\"Thinking about user request...\"},"
      "{\"text\":\"{\\\"user_text\\\":\\\"Ch\\u00e0o Bin\\\",\\\"reply\\\":\\\"Ch\\u00e0o b\\u1ea1n!\\\",\\\"expr\\\":\\\"happy\\\",\\\"commands\\\":[]}\"}"
      "]}}]}";
    gex=Expr::Neutral;gu[0]=gr[0]=gc[0]=0;
    assert(parseGeminiReply(gemThink,gex,gu,sizeof gu,gr,sizeof gr,gc,sizeof gc));
    assert(gex==Expr::Happy&&!strcmp(gu,"Chào Bin")&&!strcmp(gr,"Chào bạn!")&&!gc[0]);
    uint8_t ipb[32];memcpy(ipb,"SGVsbG8=",8);
    assert(base64Decode((const char*)ipb,8,ipb,sizeof ipb)==5&&!memcmp(ipb,"Hello",5));
    int16_t in24[6]={0,100,200,300,400,500},out16[6]{};
    assert(resample24kTo16k(in24,6,out16,4)==4&&out16[0]==0&&out16[1]==150&&out16[2]==300&&out16[3]==450);
    assert(resampleTo16k(in24,6,16000,out16,6)==6&&out16[2]==200);
    assert(resampleTo16k(in24,6,24000,out16,6)==4&&out16[1]==150);
    // WAV container (Gemini 3.8 TTS) and headerless raw PCM extraction
    uint8_t wav24[56]{};writeWavHeader(wav24,12,24000);memcpy(wav24+44,in24,12);
    size_t pOff=0,pLen=0;uint32_t pRate=0;
    assert(extractPcmAudio(wav24,sizeof wav24,pOff,pLen,pRate)&&pOff==44&&pLen==12&&pRate==24000);
    assert(extractPcmAudio(reinterpret_cast<const uint8_t*>(in24),sizeof in24,pOff,pLen,pRate)&&pOff==0&&pLen==12&&pRate==24000);
    // Long multi-line persona (~2000 words / up to 16 KB) sanitization and UTF-8 safe trimming
    std::string longRole;
    for(int i=0;i<500;i++)longRole+="Lầy lội vui vẻ\n";
    std::vector<char> san(maxPersonaBytes+1);
    size_t sanLen=sanitizePersona(longRole.c_str(),san.data(),san.size());
    assert(sanLen>5000&&sanLen<=maxPersonaBytes&&strchr(san.data(),'\n')!=nullptr);
    char tiny5[5]{},tiny4[4]{};
    assert(sanitizePersona("Đà Nẵng",tiny5,sizeof tiny5)==4&&!strcmp(tiny5,"Đà"));
    assert(sanitizePersona("Đà Nẵng",tiny4,sizeof tiny4)==2&&!strcmp(tiny4,"Đ"));
    std::vector<char> sys(sanLen+1536);
    buildPersonaPrompt(ai,san.data(),"Gio 11:00",sys.data(),sys.size());
    assert(strstr(sys.data(),"Lầy lội vui vẻ")!=nullptr&&strstr(sys.data(),"Gio 11:00")!=nullptr);
    char b64[32]{};base64Encode((const uint8_t*)"Bin",3,b64,sizeof b64);assert(!strcmp(b64,"Qmlu"));
    uint8_t wav[44]{};writeWavHeader(wav,3200,16000);
    assert(!memcmp(wav,"RIFF",4)&&!memcmp(wav+8,"WAVEfmt ",8)&&!memcmp(wav+36,"data",4));
    uint8_t bh[18]={'B','I','N','V','1',0, 4,0, 12,0, 24,0, 9,0, 0x40,0x1f,0,0};
    VoiceHeader vh;assert(vh.parse(bh)&&vh.expr==Expr::Love&&vh.userLen==12&&vh.replyLen==24&&vh.cmdLen==9&&vh.pcmBytes==8000);
    bh[14]=1;assert(!vh.parse(bh)); // odd PCM byte count rejected
    VoiceAction va;
    assert(parseVoiceCommand("timer:300",va)&&va.kind==VoiceAction::Kind::TimerSet&&va.a==300);
    assert(parseVoiceCommand("alarm:on:6:30",va)&&va.kind==VoiceAction::Kind::AlarmOn&&va.a==6&&va.b==30);
    assert(parseVoiceCommand("pomo:start",va)&&va.kind==VoiceAction::Kind::PomoStart);
    assert(parseVoiceCommand("bright:45",va)&&va.kind==VoiceAction::Kind::Bright&&va.a==45);
    assert(parseVoiceCommand("vol:0",va)&&va.kind==VoiceAction::Kind::Volume&&va.a==0);
    assert(parseVoiceCommand("theme:3",va)&&va.kind==VoiceAction::Kind::Theme&&va.a==3);
    assert(parseVoiceCommand("style:2",va)&&va.kind==VoiceAction::Kind::Style&&va.a==2);
    assert(parseVoiceCommand("night:on",va)&&va.kind==VoiceAction::Kind::NightOn);
    assert(parseVoiceCommand("water:45",va)&&va.kind==VoiceAction::Kind::Water&&va.a==45);
    assert(parseVoiceCommand("weather:refresh",va)&&va.kind==VoiceAction::Kind::WeatherRefresh);
    assert(!parseVoiceCommand("timer:10",va)&&!parseVoiceCommand("alarm:on:25:00",va)&&!parseVoiceCommand("exec:rm",va));
    ui.ai=ai;strcpy(ui.voiceReply,"Ok luôn sếp ơi! Mình đã đặt hẹn giờ 5 phút và đổi màu biển sâu rồi nhé.");
    for(int vm=0;vm<=5;vm++){
      ui.voiceMode=vm;ui.voiceLevel=65;ui.voiceSec=3;ui.voiceTick=vm;
      ui.pose=Pose();ui.pose.expr=vm==1?Expr::Listening:vm==2?Expr::Thinking:vm==3?Expr::Happy:Expr::Neutral;
      ui.pose.talk=vm==3?70:0;
      run(Page::Voice,vm==3?"voice.ppm":vm==1?"voice-next.ppm":nullptr);
      if(vm==1){
        ui.voiceDetected=true;
        run(Page::Voice,"voice-record.ppm");
        ui.voiceDetected=false;
      }
    }
    ui.ai={};
  }
  const char *names[]={"neutral","happy","sad","surprised","love","yawn","sleepy","sleep"};
  for(int e=0;e<8;e++){
    char file[40];snprintf(file,sizeof file,"face_%s.ppm",names[e]);
    ui.pose=Pose();ui.pose.expr=Expr(e);if(ui.pose.expr==Expr::Sleep)ui.pose.zz=12;
    run(Page::Face,file);
  }
  // Background cache gives identical frames.
  std::vector<Color> spare(480*320);
  ui.pose=Pose();ui.page=Page::Home;ui.draw();std::copy(ui.g.buf,ui.g.buf+480*320,ref.begin());
  ui.cache=spare.data();ui.draw();ui.draw();
  assert(std::equal(ref.begin(),ref.end(),ui.g.buf));
  ui.page=Page::Test;ui.draw();ui.page=Page::Home;ui.draw();
  assert(std::equal(ref.begin(),ref.end(),ui.g.buf));
  ui.cache=nullptr;
  // Face engine behaviour, deterministic seed, simulated 20 ms frames.
  {
    Engine m;uint64_t t=1000;m.start(t,7);
    bool blinked=false,looked=false;
    for(;t<61000;t+=20){
      Pose p=m.update(t,false,true,true);
      assert(p.open>=0&&p.open<=100&&abs(p.gx)<=10&&abs(p.gy)<=6&&abs(p.bob)<=2&&p.zz==-1);
      assert(p.expr==Expr::Neutral);
      if(p.open<50)blinked=true;
      if(abs(p.gx)>=3)looked=true;
    }
    assert(blinked&&looked);
    m.tap(t);assert(m.update(t,false,true,true).expr==Expr::Happy);
    t+=1200;assert(m.update(t,false,true,true).expr==Expr::Neutral);
    for(int i=0;i<4;i++){t+=150;m.tap(t);}
    assert(m.update(t,false,true,true).expr==Expr::Surprised);
    t+=1500;m.pet(t);assert(m.update(t,false,true,true).expr==Expr::Love);
    t+=3000;m.upset(t);assert(m.update(t,false,true,true).expr==Expr::Sad);
    // Daytime: drowsy after 3 minutes, yawns, asleep after 20.
    t+=4000;m.wake(t);uint64_t from=t;bool yawned=false,drowsy=false;
    for(;t<from+19*Engine::minute;t+=20){
      Expr e=m.update(t,false,true,true).expr;
      if(t<from+2*Engine::minute)assert(e!=Expr::Sleepy&&e!=Expr::Sleep);
      if(e==Expr::Sleepy)drowsy=true;
      if(e==Expr::Yawn)yawned=true;
      assert(e!=Expr::Sleep);
    }
    assert(drowsy&&yawned);
    for(;t<from+21*Engine::minute;t+=20)m.update(t,false,true,true);
    Pose p=m.update(t,false,true,true);
    assert(m.asleep&&p.expr==Expr::Sleep&&p.zz>=0&&p.zz<30&&p.gx==0&&p.gy==0);
    m.wake(t);assert(!m.asleep&&m.update(t,false,true,true).expr==Expr::Surprised);
    // Night: asleep after 5 minutes.
    t+=1000;m.wake(t);from=t;
    for(;t<from+4*Engine::minute;t+=20)assert(m.update(t,true,true,true).expr!=Expr::Sleep);
    for(;t<from+6*Engine::minute;t+=20)m.update(t,true,true,true);
    assert(m.asleep);
    m.tap(t);assert(!m.asleep&&m.update(t,true,true,true).expr==Expr::Surprised);
    // Offline with a saved network: an occasional sad look, never when unconfigured.
    Engine a,b;a.start(0,3);b.start(0,3);bool sad=false;
    for(uint64_t u=0;u<100000;u+=20){
      a.lastTouch=b.lastTouch=u;
      if(a.update(u,false,false,true).expr==Expr::Sad)sad=true;
      assert(b.update(u,false,false,false).expr!=Expr::Sad);
    }
    assert(sad);
    // Looking at a touch point is clamped.
    a.lookAt(5,-5,200000);assert(a.tx==1&&a.ty<-0.59f);
  }
  puts("UI bounds, partial redraw columns, face engine, 1,228,800 transformed touch points, calibration and OTA header checks passed.");
}
