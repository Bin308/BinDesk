#pragma once
// Lightweight non-blocking TLS/TCP WebSocket client on ESP-IDF esp_tls + lwIP sockets
// with PSRAM frame buffers for Gemini Live (wss) and Xiaozhi Cloud (wss/ws).
#include <esp_tls.h>
#include <esp_crt_bundle.h>
#include <esp_psram.h>
#include <esp_random.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <atomic>
#include <stdio.h>
#include <string.h>
#include "GeminiLive.h"

namespace LiveWs {

struct Client {
  static constexpr size_t rxCap=192*1024;
  static constexpr size_t msgCap=192*1024;
  static constexpr size_t txCap=24*1024;
  esp_tls_t *tls=nullptr;
  int rawSock=-1;
  uint8_t *rxBuf=nullptr;
  uint8_t *msgBuf=nullptr;
  uint8_t *txBuf=nullptr;
  Bin::Live::WsReader reader;
  int httpStatus=0;
  uint16_t closeCode=0;
  char closeReason[96]{};

  ~Client(){close(false);releaseBuffers();}

  bool isOpen() const { return tls!=nullptr || rawSock>=0; }

  bool alloc(){
    if(!rxBuf)rxBuf=(uint8_t*)ps_malloc(rxCap);
    if(!msgBuf)msgBuf=(uint8_t*)ps_malloc(msgCap);
    if(!txBuf)txBuf=(uint8_t*)ps_malloc(txCap);
    if(!rxBuf||!msgBuf||!txBuf)return false;
    reader.init(rxBuf,rxCap,msgBuf,msgCap);
    return true;
  }

  void releaseBuffers(){
    free(rxBuf);rxBuf=nullptr;
    free(msgBuf);msgBuf=nullptr;
    free(txBuf);txBuf=nullptr;
  }

  ssize_t sockRead(void *dst,size_t n){
    if(tls)return esp_tls_conn_read(tls,dst,n);
    if(rawSock>=0){
      ssize_t r=::recv(rawSock,dst,n,0);
      if(r<0&&(errno==EAGAIN||errno==EWOULDBLOCK))return ESP_TLS_ERR_SSL_WANT_READ;
      return r;
    }
    return -1;
  }

  ssize_t sockWrite(const void *src,size_t n){
    if(tls)return esp_tls_conn_write(tls,src,n);
    if(rawSock>=0){
      ssize_t w=::send(rawSock,src,n,0);
      if(w<0&&(errno==EAGAIN||errno==EWOULDBLOCK))return ESP_TLS_ERR_SSL_WANT_WRITE;
      return w;
    }
    return -1;
  }

  bool writeRaw(const uint8_t *data,size_t len,const std::atomic<bool> &abortFlag,int timeoutMs=8000){
    if(!isOpen())return false;
    size_t sent=0;
    uint64_t deadline=esp_timer_get_time()+uint64_t(timeoutMs)*1000ULL;
    while(sent<len&&!abortFlag.load()){
      ssize_t w=sockWrite(data+sent,len-sent);
      if(w>0){sent+=size_t(w);continue;}
      if(w==ESP_TLS_ERR_SSL_WANT_WRITE||w==ESP_TLS_ERR_SSL_WANT_READ){
        if(esp_timer_get_time()>=deadline)return false;
        vTaskDelay(pdMS_TO_TICKS(2));
        continue;
      }
      return false;
    }
    return sent==len&&!abortFlag.load();
  }

  bool sendFrame(uint8_t opcode,const uint8_t *payload,size_t len,const std::atomic<bool> &abortFlag){
    if(!isOpen()||!txBuf)return false;
    uint8_t mask[4];
    esp_fill_random(mask,sizeof mask);
    size_t need=len+14;
    uint8_t *dst=txBuf;
    size_t dstCap=txCap;
    uint8_t *dyn=nullptr;
    if(need>txCap){
      dyn=(uint8_t*)ps_malloc(need);
      if(!dyn)return false;
      dst=dyn;dstCap=need;
    }
    size_t frameLen=Bin::Live::wsEncodeFrame(opcode,payload,len,mask,dst,dstCap);
    bool ok=frameLen>0&&writeRaw(dst,frameLen,abortFlag);
    if(dyn)free(dyn);
    return ok;
  }

  bool sendText(const char *json,size_t len,const std::atomic<bool> &abortFlag){
    return sendFrame(Bin::Live::OP_TEXT,reinterpret_cast<const uint8_t*>(json),len,abortFlag);
  }

  bool sendBinary(const uint8_t *data,size_t len,const std::atomic<bool> &abortFlag){
    return sendFrame(Bin::Live::OP_BIN,data,len,abortFlag);
  }

  // Open TLS (wss://) or TCP (ws://) + WebSocket Upgrade handshake.
  bool connect(const char *host,int port,const char *path,const std::atomic<bool> &abortFlag,
               bool useTls=true,const char *extraHeaders=nullptr){
    close(false);
    httpStatus=0;closeCode=0;closeReason[0]=0;
    if(!alloc())return false;

    if(useTls){
      esp_tls_cfg_t cfg={};
      cfg.crt_bundle_attach=esp_crt_bundle_attach;
      cfg.timeout_ms=10000;
      cfg.non_block=false;
      tls=esp_tls_init();
      if(!tls)return false;
      if(esp_tls_conn_new_sync(host,int(strlen(host)),port,&cfg,tls)!=1){
        close(false);return false;
      }
    }else{
      struct addrinfo hints{}, *res=nullptr;
      hints.ai_family=AF_INET;hints.ai_socktype=SOCK_STREAM;
      char portStr[8];snprintf(portStr,sizeof portStr,"%d",port);
      if(getaddrinfo(host,portStr,&hints,&res)!=0||!res)return false;
      rawSock=::socket(res->ai_family,res->ai_socktype,res->ai_protocol);
      if(rawSock<0){freeaddrinfo(res);return false;}
      struct timeval tv{8,0};
      setsockopt(rawSock,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv);
      setsockopt(rawSock,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv);
      if(::connect(rawSock,res->ai_addr,res->ai_addrlen)!=0){
        freeaddrinfo(res);close(false);return false;
      }
      freeaddrinfo(res);
    }

    uint8_t nonce[16];
    esp_fill_random(nonce,sizeof nonce);
    char wsKey[32]{};
    Bin::base64Encode(nonce,sizeof nonce,wsKey,sizeof wsKey);

    char req[1024];
    int reqLen=snprintf(req,sizeof req,
      "GET %s HTTP/1.1\r\n"
      "Host: %s\r\n"
      "Upgrade: websocket\r\n"
      "Connection: Upgrade\r\n"
      "Sec-WebSocket-Key: %s\r\n"
      "Sec-WebSocket-Version: 13\r\n"
      "%s"
      "User-Agent: BinDesk/2.4\r\n\r\n",
      path,host,wsKey,extraHeaders?extraHeaders:"");
    if(reqLen<=0||size_t(reqLen)>=sizeof req||!writeRaw(reinterpret_cast<const uint8_t*>(req),size_t(reqLen),abortFlag)){
      close(false);return false;
    }

    // Read HTTP 101 Switching Protocols response headers.
    char hdr[1024]{};
    size_t hdrLen=0;
    const char *endHdr=nullptr;
    uint64_t deadline=esp_timer_get_time()+10000ULL*1000ULL;
    while(hdrLen+1<sizeof hdr&&!abortFlag.load()&&esp_timer_get_time()<deadline){
      ssize_t r=sockRead(hdr+hdrLen,sizeof(hdr)-1-hdrLen);
      if(r>0){
        hdrLen+=size_t(r);
        hdr[hdrLen]=0;
        endHdr=strstr(hdr,"\r\n\r\n");
        if(endHdr)break;
      }else if(r==ESP_TLS_ERR_SSL_WANT_READ||r==ESP_TLS_ERR_SSL_WANT_WRITE){
        vTaskDelay(pdMS_TO_TICKS(5));
      }else{
        break;
      }
    }
    if(!endHdr){close(false);return false;}
    sscanf(hdr,"HTTP/%*s %d",&httpStatus);
    if(httpStatus!=101){
      Serial.printf("LiveWS handshake HTTP %d\n",httpStatus);
      close(false);return false;
    }
    // Switch underlying socket to non-blocking for full-speed streaming I/O.
    int sockfd=rawSock;
    if(tls)esp_tls_get_conn_sockfd(tls,&sockfd);
    if(sockfd>=0){
      int flags=fcntl(sockfd,F_GETFL,0);
      if(flags>=0)fcntl(sockfd,F_SETFL,flags|O_NONBLOCK);
    }
    size_t bodyOff=size_t((endHdr+4)-hdr);
    if(bodyOff<hdrLen){
      reader.append(reinterpret_cast<const uint8_t*>(hdr+bodyOff),hdrLen-bodyOff);
    }
    return true;
  }

  // Non-blocking poll for next WebSocket message.
  // Returns: 1 = Text/Binary message ready in `out`, 0 = no complete message yet, -1 = closed/error.
  int poll(Bin::Live::WsMessage &out,const std::atomic<bool> &abortFlag){
    if(!isOpen())return -1;
    while(!abortFlag.load()){
      int res=reader.next(out);
      if(res<0)return -1;
      if(res==1){
        if(out.opcode==Bin::Live::OP_PING){
          sendFrame(Bin::Live::OP_PONG,out.data,out.len,abortFlag);
          continue;
        }
        if(out.opcode==Bin::Live::OP_PONG)continue;
        if(out.opcode==Bin::Live::OP_CLOSE){
          closeCode=out.closeCode;
          size_t n=min(out.len,sizeof(closeReason)-1);
          if(n)memcpy(closeReason,out.data,n);
          closeReason[n]=0;
          Serial.printf("LiveWS closed (%u): %s\n",unsigned(closeCode),closeReason);
          return -1;
        }
        return 1;
      }
      if(reader.rxLen>=rxCap)return -1;
      size_t space=min(size_t(8192),rxCap-reader.rxLen);
      ssize_t r=sockRead(rxBuf+reader.rxLen,space);
      if(r>0){
        reader.rxLen+=size_t(r);
        continue;
      }
      if(r==ESP_TLS_ERR_SSL_WANT_READ||r==ESP_TLS_ERR_SSL_WANT_WRITE)return 0;
      return -1;
    }
    return -1;
  }

  void close(bool sendClose=true){
    if(isOpen()){
      if(sendClose&&txBuf){
        std::atomic<bool> noAbort{false};
        uint8_t code[2]={0x03,0xE8}; // 1000 Normal Closure
        sendFrame(Bin::Live::OP_CLOSE,code,2,noAbort);
      }
      if(tls){esp_tls_conn_destroy(tls);tls=nullptr;}
      if(rawSock>=0){::close(rawSock);rawSock=-1;}
    }
    reader.reset();
  }
};

} // namespace LiveWs
