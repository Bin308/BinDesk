#pragma once
#include "Package.h"
#include <esp_ota_ops.h>
#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>
#include <atomic>
#ifndef CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
#error Bin Desk requires Arduino-ESP32 with rollback enabled
#endif
// Arduino's default hook marks an OTA valid before setup(). Delay until diagnostics.
extern "C" bool verifyRollbackLater(){return true;}
namespace Ota {
std::atomic<int> percent{0};
const esp_partition_t *target=nullptr;
uint8_t keyId[32]{},known[32]{};
char fingerprint[21]{};
uint32_t incoming=0;
bool paired=false;
inline bool hasKey(){
  for(uint8_t b:known)if(b)return true;
  return false;
}
inline bool pending(){
  esp_ota_img_states_t state;
  return esp_ota_get_state_partition(esp_ota_get_running_partition(),&state)==ESP_OK&&state==ESP_OTA_IMG_PENDING_VERIFY;
}
bool verify(const Package::Header &p){
  uint8_t hash[32];
  if(mbedtls_sha256(p.h,Package::signedSize,hash,0) ||
     mbedtls_sha256(p.key(),91,keyId,0))return false;
  mbedtls_pk_context ctx;mbedtls_pk_init(&ctx);
  bool ok=!mbedtls_pk_parse_public_key(&ctx,p.key(),91) &&
    mbedtls_pk_can_do(&ctx,MBEDTLS_PK_ECDSA) && mbedtls_pk_get_bitlen(&ctx)==256 &&
    !mbedtls_pk_verify(&ctx,MBEDTLS_MD_SHA256,hash,32,p.h+144,p.h[143]);
  mbedtls_pk_free(&ctx);return ok;
}
// A verified download is staged only. The active boot slot is changed solely
// by a separate, physical confirmation on the device.
template<class Read>
const char *stage(size_t total,Read read,bool internet){
  target=nullptr;percent=0;
  const esp_partition_t *slot=esp_ota_get_next_update_partition(nullptr);
  Package::Header p;
  if(!slot||pending())return "Chưa sẵn sàng cập nhật";
  if(total<=sizeof(p.h)||!read(p.h,sizeof(p.h))||!p.valid(total,slot->size))
    return "Sai gói hoặc phiên bản cũ";
  if(!verify(p))return "Chữ ký không hợp lệ";
  paired=memcmp(keyId,known,32)==0;
  if(internet&&!paired)return "Cần ghép khóa qua tệp OTA";
  if(internet&&p.release()==BIN_RELEASE)return "Bin đã ở phiên bản mới nhất";
  uint8_t *buf=(uint8_t*)malloc(4096);
  if(!buf)return "Thiếu bộ nhớ";
  esp_ota_handle_t handle=0;
  mbedtls_sha256_context sha;mbedtls_sha256_init(&sha);
  const char *error=nullptr;
  uint32_t used=0;uint8_t result[32];
  if(mbedtls_sha256_starts(&sha,0))error="Lỗi kiểm tra tệp";
  while(!error && used<p.length()){
    int n=min(uint32_t(4096),p.length()-used);
    if(!read(buf,n)){error="Gián đoạn tải tệp";break;}
    if(!used){
      if(buf[0]!=0xe9||buf[12]!=9||buf[13]!=0){error="Sai loại chip";break;}
      if(esp_ota_begin(slot,OTA_WITH_SEQUENTIAL_WRITES,&handle)!=ESP_OK){error="Lỗi mở vùng OTA";break;}
    }
    if(mbedtls_sha256_update(&sha,buf,n)||esp_ota_write(handle,buf,n)!=ESP_OK){error="Lỗi ghi OTA";break;}
    used+=n;percent=used*100/p.length();
  }
  if(!error&&(mbedtls_sha256_finish(&sha,result)||memcmp(result,p.digest(),32)))
    error="Nội dung tệp bị thay đổi";
  free(buf);mbedtls_sha256_free(&sha);
  if(error){if(handle)esp_ota_abort(handle);return error;}
  if(esp_ota_end(handle)!=ESP_OK)return "Ảnh ứng dụng không hợp lệ";
  // Bind physical consent to the application, version and new public key.
  if(mbedtls_sha256(p.h,Package::signedSize,result,0))return "Lỗi mã xác nhận";
  for(int i=0;i<10;i++)snprintf(fingerprint+i*2,3,"%02X",result[i]);
  incoming=p.release();target=slot;return nullptr;
}
}
