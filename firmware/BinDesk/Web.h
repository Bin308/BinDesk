#pragma once
#include "Version.h"
static const char PORTAL[] PROGMEM=R"HTML(<!doctype html>
<html lang="vi"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Bin Desk</title>
<style>
*{box-sizing:border-box}body{background:#11152b;color:#f2f5ff;margin:0 auto;padding:22px 16px 56px;max-width:540px;font:16px/1.5 system-ui,sans-serif}header{display:flex;align-items:center;gap:13px;margin:5px 2px 25px}header b{font-size:25px;letter-spacing:-1px}header small{margin-left:auto}small,p{color:#bdc7e8}i{display:block;position:relative;width:49px;height:45px;background:#242d49;border-radius:15px}i:before{content:'';position:absolute;left:12px;top:10px;width:7px;height:15px;background:#83f5d7;border-radius:8px;box-shadow:18px 0 #83f5d7}i:after{content:'';position:absolute;left:19px;top:24px;width:8px;height:5px;border:2px solid #83f5d7;border-top:none;border-radius:0 0 12px 12px}section{border-radius:22px;background:#202642;padding:20px;margin:0 0 15px}h2{font-size:20px;margin:0 0 12px}p{font-size:15px;margin:8px 0 14px}label{display:block;font-size:14px;margin:12px 0 6px}input,button{display:block;border:0;font:inherit;width:100%;border-radius:12px;padding:12px;color:inherit;background:#11172f}input:focus{outline:2px solid #7be4d2}button{background:#8cf2d8;color:#10182b;font-weight:650;cursor:pointer;margin:14px 0 0}button:disabled{opacity:.55;cursor:wait}input[type=file]{font-size:14px}summary{cursor:pointer}details{margin:15px 0 0}a,output{color:#95f7dd}output:not(:empty){position:sticky;display:block;bottom:10px;padding:14px 17px;border-radius:14px;background:#334266;box-shadow:0 4px 30px #1118;font-size:15px;overflow-wrap:anywhere}#code{letter-spacing:6px;text-align:center;font:550 22px monospace}#code::placeholder{color:#727d9c}progress{width:100%;accent-color:#81f0d1;margin:15px 0 0}button.secondary{background:#3c456b;color:white}footer{text-align:center;font-size:13px;color:#a6b4de} [hidden]{display:none!important}
.row{display:flex;align-items:center;justify-content:space-between;gap:8px;flex-wrap:wrap}
.row h2{margin:0}.row button{width:auto;margin:0;padding:9px 13px;font-size:14px;color:#95f7dd;background:#2d3a55}
#scanNote{margin:9px 0 12px;font-size:14px}
#nets{max-height:174px;overflow-y:auto;background:#151c35;border-radius:14px}
#nets button{display:flex;align-items:center;gap:10px;margin:0;padding:14px 12px;text-align:left;background:none;color:#f2f5ff;font-weight:500;border-radius:0}
#nets button+button{border-top:1px solid #2c3450}
#nets button[aria-pressed=true]{background:#24434a;color:#9df8e3}
#nets bdi{flex:1;overflow-wrap:anywhere;white-space:pre-wrap}
#nets small{font-size:12px;color:#bdc7e8}
.bars{display:flex;align-items:flex-end;gap:2px;flex:none}
.bars span{width:3px;background:#8cf2d8;border-radius:2px}
</style>
<header><i></i><b>Bin Desk</b><small>v)HTML" BIN_VERSION R"HTML(</small></header>
<section><h2>Ghép với màn hình</h2><label for="code">Mã PIN đang hiện trên Bin</label><input id="code" placeholder="000000" inputmode="numeric" maxlength="6" autocomplete="off" pattern="[0-9]{6}"></section>
<section id="wifi" hidden><div class="row"><h2>Kết nối Wi-Fi</h2><button type="button" id="rescan">Dò lại</button></div>
<p id="scanNote" role="status">Nhập đủ 6 số PIN để Bin tự dò Wi-Fi 2,4 GHz.</p>
<div id="nets" role="group" aria-label="Mạng Wi-Fi 2,4 GHz"></div>
<form id="network"><label for="ssid">Tên Wi-Fi</label><input id="ssid" required maxlength="32" placeholder="Hoặc nhập tên mạng ẩn" autocomplete="off" autocorrect="off" autocapitalize="none" spellcheck="false"><label for="pass">Mật khẩu Wi-Fi</label><input id="pass" type="password" maxlength="63" autocomplete="new-password">
<button id="join">Kết nối</button></form></section>
<section><h2>Đồng hồ và màn hình</h2><p>Đặt giờ từ điện thoại khi chưa có Internet. Giờ hiển thị theo Việt Nam.</p>
<button id="clock" class="secondary">Đồng bộ giờ</button><button class="secondary" id="rotate">Xoay 180°</button></section>
<section><h2>Cập nhật qua Wi-Fi</h2>
<p>Dùng tệp có đuôi <b>_OTA.bin</b>. Giữ nguồn điện ổn định và xác nhận trên màn hình Bin.</p>
<input id="file" aria-label="Tệp cập nhật" type="file" accept=".bin"><button id="upload">Gửi bản cập nhật</button>
<progress hidden id="progress" max="100" value="0"></progress>
<details id="remote" hidden><summary>Cập nhật từ GitHub</summary><p><a href="https://github.com/Bin308/BinDesk/releases/latest" target="_blank" rel="noopener noreferrer">Xem bản phát hành trên GitHub</a></p>
<p>Tải trực tiếp bản mới từ GitHub (cần ghép khóa 1 lần qua tệp _OTA.bin). Để trống ô bên dưới để dùng GitHub, hoặc nhập cổng tải riêng.</p>
<input type="password" autocomplete="off" id="feed" aria-label="Đường dẫn riêng" placeholder="Để trống = GitHub (hoặc https://…workers.dev/…)"><button id="check" class="secondary">Kiểm tra bản mới</button></details></section>
<footer>Bin Desk · ES3C40P</footer><output id="msg" aria-live="polite"></output>
<script>
const el=id=>document.getElementById(id);
let busy=false;
function message(t){el('msg').textContent=t}
const note=el('scanNote'),nets=el('nets'),initial=note.textContent;
let scanning=null,scanTimer;
function showNetworks(text){
 const found=new Map();
 for(const line of text.split('\n')){
  const [power,locked,name]=line.split('\t');
  if(!name||name.includes('\uFFFD')||!Number.isFinite(+power)||!['0','1'].includes(locked))continue;
  if(!found.has(name)||found.get(name).power<+power)found.set(name,{name,power:+power,locked:locked==='1'});
 }
 nets.replaceChildren();
 note.textContent=found.size?'Chạm để chọn mạng 2,4 GHz. Sóng mạnh ở trên.':'Chưa thấy Wi-Fi 2,4 GHz. Dò lại hoặc nhập tên mạng.';
 for(const item of [...found.values()].sort((a,b)=>b.power-a.power)){
  const row=document.createElement('button'),name=document.createElement('bdi'),bars=document.createElement('span');
  row.type='button';name.textContent=item.name;
  row.setAttribute('aria-pressed',String(el('ssid').value===item.name));
  bars.className='bars';bars.setAttribute('aria-hidden','true');
  const level=item.power>=-55?4:item.power>=-67?3:item.power>=-75?2:1;
  for(let i=0;i<4;i++){
   const bar=document.createElement('span');bar.style.height=(5+i*4)+'px';bar.style.opacity=i<level?1:.2;bars.append(bar)
  }
  row.setAttribute('aria-label',item.name+', sóng '+level+'/4'+(item.locked?', có mật khẩu':', mạng mở'));
  row.append(bars,name);
  if(!item.locked){const open=document.createElement('small');open.textContent='Mạng mở';row.append(open)}
  row.onclick=()=>{
   if(el('ssid').value!==item.name||!item.locked)el('pass').value='';
   el('ssid').value=item.name;
   el('pass').required=item.locked;
   for(const b of nets.children)b.setAttribute('aria-pressed',String(b===row));
   el(item.locked?'pass':'join').focus()
  };
  nets.append(row)
 }
 nets.scrollTop=0;
}
function scan(){
 clearTimeout(scanTimer);
 if(el('wifi').hidden||busy||scanning)return;
 const pin=el('code').value;
 if(!/^[0-9]{6}$/.test(pin)){note.textContent=initial;el('code').focus();return}
 el('code').blur();message('');
 const req=scanning=new XMLHttpRequest();
 req.open('POST','/scan');req.setRequestHeader('X-Bin-Pin',pin);req.timeout=12000;
 note.textContent='Đang dò Wi-Fi 2,4 GHz…';el('rescan').disabled=true;
 req.onload=()=>{
  if(req!==scanning||pin!==el('code').value)return;
  if(req.status===200)showNetworks(req.responseText);
  else note.textContent=req.status===403?'PIN sai hoặc đã hết hạn. Kiểm tra lại trên Bin.':'Chưa dò được Wi-Fi. Dò lại hoặc nhập tên mạng.'
 };
 req.onerror=req.ontimeout=()=>{note.textContent='Kiểm tra kết nối với Bin, rồi dò lại hoặc nhập tên mạng.'};
 req.onloadend=()=>{if(scanning===req){scanning=null;el('rescan').disabled=busy}};
 req.send('1')
}
function autoScan(){
 clearTimeout(scanTimer);
 if(scanning)scanning.abort();
 nets.replaceChildren();note.textContent=initial;
 if(!el('wifi').hidden&&/^[0-9]{6}$/.test(el('code').value))scanTimer=setTimeout(scan,350)
}
el('code').oninput=autoScan;
el('rescan').onclick=scan;
el('ssid').oninput=()=>{el('pass').required=false;for(const b of nets.children)b.setAttribute('aria-pressed','false')};
function send(path,body){
 if(busy)return;
 const code=el('code').value;
 if(!/^[0-9]{6}$/.test(code)){el('code').focus();return message('Nhập 6 chữ số trên màn hình Bin.')}
 clearTimeout(scanTimer);
 if(scanning){scanning.abort();note.textContent='Chọn Dò lại để tìm mạng.'}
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
el('check').onclick=()=>{const u=el('feed').value.trim();if(u&&!u.startsWith('https://'))return message('Nhập đường dẫn HTTPS hoặc để trống để tải từ GitHub.');send('check',u||'github')};
fetch('/mode',{cache:'no-store'}).then(r=>r.text()).then(t=>{el('wifi').hidden=t!=='ap';el('remote').hidden=t!=='lan';if(t==='ap')autoScan()}).catch(()=>message('Mở lại mục Wi-Fi trên Bin.'));
</script></html>)HTML";
