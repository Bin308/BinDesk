#pragma once
#include "Version.h"
static const char PORTAL[] PROGMEM=R"HTML(<!doctype html>
<html lang="vi"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Bin Desk</title>
<style>
*{box-sizing:border-box}body{background:#11152b;color:#f2f5ff;margin:0 auto;padding:22px 16px 56px;max-width:540px;font:16px/1.5 system-ui,sans-serif}header{display:flex;align-items:center;gap:13px;margin:5px 2px 25px}header b{font-size:25px;letter-spacing:-1px}header small{margin-left:auto}small,p{color:#bdc7e8}i{display:block;position:relative;width:49px;height:45px;background:#242d49;border-radius:15px}i:before{content:'';position:absolute;left:12px;top:10px;width:7px;height:15px;background:#83f5d7;border-radius:8px;box-shadow:18px 0 #83f5d7}i:after{content:'';position:absolute;left:19px;top:24px;width:8px;height:5px;border:2px solid #83f5d7;border-top:none;border-radius:0 0 12px 12px}section{border-radius:22px;background:#202642;padding:20px;margin:0 0 15px}h2{font-size:20px;margin:0 0 12px}p{font-size:15px;margin:8px 0 14px}label{display:block;font-size:14px;margin:12px 0 6px}input,button{display:block;border:0;font:inherit;width:100%;border-radius:12px;padding:12px;color:inherit;background:#11172f}input:focus{outline:2px solid #7be4d2}button{background:#8cf2d8;color:#10182b;font-weight:650;cursor:pointer;margin:14px 0 0}button:disabled{opacity:.55;cursor:wait}input[type=file]{font-size:14px}summary{cursor:pointer}details{margin:15px 0 0}a,output{color:#95f7dd}output:not(:empty){position:sticky;display:block;bottom:10px;padding:14px 17px;border-radius:14px;background:#334266;box-shadow:0 4px 30px #1118;font-size:15px;overflow-wrap:anywhere}#code{letter-spacing:6px;text-align:center;font:550 22px monospace}#code::placeholder{color:#727d9c}progress{width:100%;accent-color:#81f0d1;margin:15px 0 0}button.secondary{background:#3c456b;color:white}footer{text-align:center;font-size:13px;color:#a6b4de} [hidden]{display:none!important}
</style>
<header><i></i><b>Bin Desk</b><small>v)HTML" BIN_VERSION R"HTML(</small></header>
<section><h2>Ghép với màn hình</h2><label for="code">Mã PIN đang hiện trên Bin</label><input id="code" placeholder="000000" inputmode="numeric" maxlength="6" autocomplete="off" pattern="[0-9]{6}"></section>
<section id="wifi" hidden><h2>Kết nối Wi-Fi</h2><p>Nhập mạng 2,4 GHz của bạn. Bin sẽ thử kết nối trước khi lưu.</p>
<form id="network"><label for="ssid">Tên Wi-Fi</label><input id="ssid" required maxlength="32" autocorrect="off" autocapitalize="none" spellcheck="false"><label for="pass">Mật khẩu Wi-Fi</label><input id="pass" type="password" maxlength="63" autocomplete="new-password">
<button>Kết nối</button></form></section>
<section><h2>Đồng hồ và màn hình</h2><p>Đặt giờ từ điện thoại khi chưa có Internet. Giờ hiển thị theo Việt Nam.</p>
<button id="clock" class="secondary">Đồng bộ giờ</button><button class="secondary" id="rotate">Xoay 180°</button></section>
<section><h2>Cập nhật qua Wi-Fi</h2>
<p>Dùng tệp có đuôi <b>_OTA.bin</b>. Giữ nguồn điện ổn định và xác nhận trên màn hình Bin.</p>
<input id="file" aria-label="Tệp cập nhật" type="file" accept=".bin"><button id="upload">Gửi bản cập nhật</button>
<progress hidden id="progress" max="100" value="0"></progress>
<details id="remote" hidden><summary>Cập nhật qua Internet</summary><p><a href="https://github.com/Bin308/BinDesk/releases/latest" target="_blank" rel="noopener noreferrer">Xem bản phát hành trên GitHub</a></p>
<p>Nếu đã cấu hình cổng tải riêng và ghép khóa, nhập đường dẫn HTTPS của cổng để Bin kiểm tra bản mới.</p>
<input type="password" autocomplete="off" id="feed" aria-label="Đường dẫn riêng" placeholder="https://…workers.dev/…"><button id="check" class="secondary">Kiểm tra bản mới</button></details></section>
<footer>Bin Desk · ES3C40P</footer><output id="msg" aria-live="polite"></output>
<script>
const el=id=>document.getElementById(id);
let busy=false;
function message(t){el('msg').textContent=t}
function send(path,body){
 if(busy)return;
 const code=el('code').value;
 if(!/^[0-9]{6}$/.test(code)){el('code').focus();return message('Nhập 6 chữ số trên màn hình Bin.')}
 busy=true;document.querySelectorAll('button').forEach(b=>b.disabled=true);
 const req=new XMLHttpRequest();req.open('POST','/'+path);req.setRequestHeader('X-Bin-Pin',code);req.timeout=150000;
 message('Đang gửi…');
 if(path==='ota'){el('progress').hidden=false;req.upload.onprogress=e=>{if(e.lengthComputable)el('progress').value=e.loaded/e.total*100}}
 req.onload=()=>{message(req.responseText);if(req.status===200&&path==='wifi')el('pass').value=''};
 req.onerror=req.ontimeout=()=>message('Kiểm tra màn hình Bin và mạng Wi-Fi, rồi thử lại nếu cần.');
 req.onloadend=()=>{busy=false;el('progress').hidden=true;document.querySelectorAll('button').forEach(b=>b.disabled=false)};
 req.send(body);
}
el('network').onsubmit=e=>{e.preventDefault();const ss=el('ssid').value,pw=el('pass').value;
 const n=s=>new TextEncoder().encode(s).length;
 if(n(ss)>32||n(pw)>63||(n(pw)&&n(pw)<8))return message('Tên mạng tối đa 32 byte. Mật khẩu từ 8 đến 63 byte hoặc để trống với mạng mở.');
 send('wifi',ss+'\n'+pw)};
el('rotate').onclick=()=>send('rotate','1');
el('clock').onclick=()=>send('clock',String(Math.floor(Date.now()/1000)));
el('upload').onclick=async()=>{
 let f=el('file').files[0];
 if(!f||f.size<1248||f.size>6291680||await f.slice(0,12).text()!=='BINDESK-S3P1')return message('Hãy chọn đúng gói Bin Desk _OTA.bin. Không dùng tệp USB.');
 send('ota',f)
};
el('check').onclick=()=>{const u=el('feed').value.trim();if(!u.startsWith('https://'))return message('Nhập đường dẫn HTTPS của cổng tải riêng.');send('check',u)};
fetch('/mode',{cache:'no-store'}).then(r=>r.text()).then(t=>{el('wifi').hidden=t!=='ap';el('remote').hidden=t!=='lan'}).catch(()=>message('Mở lại mục Wi-Fi trên Bin.'));
</script></html>)HTML";
