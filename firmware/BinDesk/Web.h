#pragma once
#include "Version.h"
static const char PORTAL[] PROGMEM=R"HTML(<!doctype html>
<html lang="vi"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Bin Desk</title>
<style>
*{box-sizing:border-box}body{background:#11152b;color:#f2f5ff;margin:0 auto;padding:22px 16px 56px;max-width:540px;font:16px/1.5 system-ui,sans-serif}header{display:flex;align-items:center;gap:13px;margin:5px 2px 25px}header b{font-size:25px;letter-spacing:-1px}header small{margin-left:auto}small,p{color:#bdc7e8}i{display:block;position:relative;width:49px;height:45px;background:#242d49;border-radius:15px}i:before{content:'';position:absolute;left:12px;top:10px;width:7px;height:15px;background:#83f5d7;border-radius:8px;box-shadow:18px 0 #83f5d7}i:after{content:'';position:absolute;left:19px;top:24px;width:8px;height:5px;border:2px solid #83f5d7;border-top:none;border-radius:0 0 12px 12px}section{border-radius:22px;background:#202642;padding:20px;margin:0 0 15px}h2{font-size:20px;margin:0 0 12px}p{font-size:15px;margin:8px 0 14px}label{display:block;font-size:14px;margin:12px 0 6px}input,select,button{display:block;border:0;font:inherit;width:100%;border-radius:12px;padding:12px;color:inherit;background:#11172f}input[type=checkbox]{width:20px;height:20px;margin:0;flex:none;accent-color:#8cf2d8}input[type=range]{padding:0;background:none;accent-color:#8cf2d8}input:focus,select:focus{outline:2px solid #7be4d2}.pair{display:flex;gap:8px}.pair>*{flex:1;min-width:0}.chk{display:flex;align-items:center;gap:10px;margin:12px 0 6px;font-size:15px}.sw{display:flex;gap:8px;margin:8px 0 4px}.sw button{margin:0;padding:8px 6px;font-size:13px;border-radius:10px;background:#151c35;color:#f2f5ff;border:2px solid transparent}.sw button[aria-pressed=true]{border-color:#8cf2d8}button{background:#8cf2d8;color:#10182b;font-weight:650;cursor:pointer;margin:14px 0 0}button:disabled{opacity:.55;cursor:wait}input[type=file]{font-size:14px}summary{cursor:pointer}details{margin:15px 0 0}a,output{color:#95f7dd}output:not(:empty){position:sticky;display:block;bottom:10px;padding:14px 17px;border-radius:14px;background:#334266;box-shadow:0 4px 30px #1118;font-size:15px;overflow-wrap:anywhere}#code{letter-spacing:6px;text-align:center;font:550 22px monospace}#code::placeholder{color:#727d9c}progress{width:100%;accent-color:#81f0d1;margin:15px 0 0}button.secondary{background:#3c456b;color:white}footer{text-align:center;font-size:13px;color:#a6b4de} [hidden]{display:none!important}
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
<section id="displaySec"><h2>Hiển thị &amp; Âm thanh</h2>
<label for="bright">Độ sáng màn hình: <b id="brightVal">65%</b></label>
<input id="bright" type="range" min="10" max="100" step="5" value="65">
<label for="vol">Âm lượng loa: <b id="volVal">70%</b></label>
<input id="vol" type="range" min="0" max="100" step="10" value="70">
<label for="themeSel">Bảng màu giao diện</label>
<select id="themeSel">
<option value="0">Đêm tím (Mặc định)</option>
<option value="1">Biển sâu</option>
<option value="2">Rừng thông</option>
<option value="3">Hoàng hôn</option>
<option value="4">Tối giản</option>
</select>
<label for="styleSel">Bố cục trang chính</label>
<select id="styleSel">
<option value="0">Cân bằng (Mặt Bin + Đồng hồ)</option>
<option value="1">Đồng hồ lớn (Căn giữa)</option>
<option value="2">Tối giản (Không nền núi)</option>
</select>
<div class="pair"><button id="saveDisp">Áp dụng</button><button id="beepBtn" class="secondary">Thử loa</button></div>
<div class="pair"><button id="clock" class="secondary">Đồng bộ giờ</button><button id="rotate" class="secondary">Xoay 180°</button></div></section>
<section id="deskSec"><h2>Tiện ích để bàn</h2>
<label for="citySel">Thành phố thời tiết</label>
<select id="citySel">
<option value="Hà Nội|21.0285|105.8542">Hà Nội</option>
<option value="TP. Hồ Chí Minh|10.8231|106.6297">TP. Hồ Chí Minh</option>
<option value="Đà Nẵng|16.0544|108.2022">Đà Nẵng</option>
<option value="Hải Phòng|20.8449|106.6881">Hải Phòng</option>
<option value="Cần Thơ|10.0452|105.7469">Cần Thơ</option>
<option value="Huế|16.4637|107.5909">Huế</option>
<option value="Nha Trang|12.2388|109.1967">Nha Trang</option>
<option value="Đà Lạt|11.9404|108.4583">Đà Lạt</option>
<option value="">Tùy chỉnh tọa độ…</option>
</select>
<div id="customGeo" class="pair" hidden style="margin-top:8px"><input id="city" maxlength="30" placeholder="Tên thành phố"><input id="lat" type="number" step="0.0001" placeholder="Vĩ độ"><input id="lon" type="number" step="0.0001" placeholder="Kinh độ"></div>
<label class="chk"><input type="checkbox" id="alarmOn">Bật báo thức hằng ngày</label>
<input id="alarmTime" type="time" value="07:00">
<div class="pair"><div><label for="waterM">Nhắc uống nước</label><select id="waterM"><option value="0">Tắt</option><option value="30">30 phút</option><option value="45">45 phút</option><option value="60" selected>60 phút</option><option value="90">90 phút</option><option value="120">120 phút</option></select></div>
<div><label for="restM">Nhắc nghỉ mắt</label><select id="restM"><option value="0">Tắt</option><option value="30">30 phút</option><option value="45">45 phút</option><option value="60" selected>60 phút</option><option value="90">90 phút</option></select></div></div>
<label class="chk"><input type="checkbox" id="nightOn" checked>Chế độ ban đêm (giảm sáng &amp; tắt nhắc)</label>
<div class="pair"><div><label for="nStart">Từ (giờ)</label><input id="nStart" type="number" min="0" max="23" value="22"></div>
<div><label for="nEnd">Đến (giờ)</label><input id="nEnd" type="number" min="0" max="23" value="6"></div>
<div><label for="nLight">Sáng (%)</label><input id="nLight" type="number" min="5" max="50" value="12"></div></div>
<button id="saveDesk" class="secondary">Lưu tiện ích</button></section>
<section><h2>Cập nhật qua Wi-Fi</h2>
<p>Dùng tệp có đuôi <b>_OTA.bin</b>. Giữ nguồn điện ổn định và xác nhận trên màn hình Bin.</p>
<input id="file" aria-label="Tệp cập nhật" type="file" accept=".bin"><button id="upload">Gửi bản cập nhật</button>
<progress hidden id="progress" max="100" value="0"></progress>
<details id="remote" hidden><summary>Cập nhật từ GitHub</summary><p><a href="https://github.com/Bin308/BinDesk/releases/latest" target="_blank" rel="noopener noreferrer">Xem bản phát hành trên GitHub</a></p>
<p>Tải trực tiếp bản mới từ GitHub (cần ghép khóa 1 lần qua tệp _OTA.bin). Để trống ô bên dưới để dùng GitHub, hoặc nhập cổng tải riêng.</p>
<input type="password" autocomplete="off" id="feed" aria-label="Đường dẫn riêng" placeholder="Để trống = GitHub (hoặc https://…workers.dev/…)"><button id="check" class="secondary">Kiểm tra bản mới</button></details></section>
<footer id="foot">Bin Desk · ES3C40P</footer><output id="msg" aria-live="polite"></output>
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
el('beepBtn').onclick=()=>send('beep','1');
const syncDispLabels=()=>{el('brightVal').textContent=el('bright').value+'%';el('volVal').textContent=+el('vol').value===0?'Đang tắt':el('vol').value+'%'};
el('bright').oninput=el('vol').oninput=syncDispLabels;syncDispLabels();
el('saveDisp').onclick=()=>send('display',[el('bright').value,el('vol').value,el('themeSel').value,el('styleSel').value].join('\t'));
el('clock').onclick=()=>send('clock',String(Math.floor(Date.now()/1000)));
el('upload').onclick=async()=>{
 let f=el('file').files[0];
 if(!f||f.size<1248||f.size>6291680||await f.slice(0,12).text()!=='BINDESK-S3P1')return message('Hãy chọn đúng gói Bin Desk _OTA.bin. Không dùng tệp USB.');
 send('ota',f)
};
el('check').onclick=()=>{const u=el('feed').value.trim();if(u&&!u.startsWith('https://'))return message('Nhập đường dẫn HTTPS hoặc để trống để tải từ GitHub.');send('check',u||'github')};
el('citySel').onchange=()=>{const v=el('citySel').value;el('customGeo').hidden=!!v;if(v){const [c,la,lo]=v.split('|');el('city').value=c;el('lat').value=la;el('lon').value=lo}};
el('citySel').onchange();
el('saveDesk').onclick=()=>{
 const c=(el('city').value.trim()||'Hà Nội').replace(/[\t\r\n]/g,' ');
 const la=parseFloat(el('lat').value)||21.0285,lo=parseFloat(el('lon').value)||105.8542;
 const [ah,am]=(el('alarmTime').value||'07:00').split(':').map(x=>parseInt(x,10)||0);
 const body=[c,la.toFixed(4),lo.toFixed(4),el('alarmOn').checked?1:0,ah,am,el('waterM').value,el('restM').value,el('nightOn').checked?1:0,el('nStart').value,el('nEnd').value,el('nLight').value].join('\t');
 send('desk',body);
};
fetch('/desk',{cache:'no-store'}).then(r=>r.text()).then(t=>{
 if(!t.startsWith('DESK\t'))return;
 const f=t.split('\t');if(f.length<13)return;
 el('city').value=f[1];el('lat').value=f[2];el('lon').value=f[3];
 const match=[...el('citySel').options].find(o=>o.value.startsWith(f[1]+'|'));
 el('citySel').value=match?match.value:'';el('customGeo').hidden=!!match;
 el('alarmOn').checked=f[4]==='1';
 el('alarmTime').value=String(f[5]).padStart(2,'0')+':'+String(f[6]).padStart(2,'0');
 el('waterM').value=f[7];el('restM').value=f[8];
 el('nightOn').checked=f[9]==='1';el('nStart').value=f[10];el('nEnd').value=f[11];el('nLight').value=f[12];
}).catch(()=>{});
fetch('/display',{cache:'no-store'}).then(r=>r.text()).then(t=>{
 if(!t.startsWith('DISP\t'))return;
 const f=t.split('\t');if(f.length<5)return;
 el('bright').value=f[1];el('vol').value=f[2];el('themeSel').value=f[3];el('styleSel').value=f[4];
 syncDispLabels();
 if(f[5])el('foot').textContent='Bin Desk · '+f[5];
}).catch(()=>{});
fetch('/mode',{cache:'no-store'}).then(r=>r.text()).then(t=>{el('wifi').hidden=t!=='ap';el('remote').hidden=t!=='lan';if(t==='ap')autoScan()}).catch(()=>message('Mở lại mục Wi-Fi trên Bin.'));
</script></html>)HTML";
