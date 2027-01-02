#pragma once
#include "Version.h"
static const char PORTAL[] PROGMEM=R"HTML(<!doctype html>
<html lang="vi"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Bin Desk</title>
<style>
*{box-sizing:border-box}body{background:#11152b;color:#f2f5ff;margin:0 auto;padding:22px 16px 56px;max-width:540px;font:16px/1.5 system-ui,sans-serif}header{display:flex;align-items:center;gap:13px;margin:5px 2px 25px}header b{font-size:25px;letter-spacing:-1px}header small{margin-left:auto}small,p{color:#bdc7e8}i{display:block;position:relative;width:49px;height:45px;background:#242d49;border-radius:15px}i:before{content:'';position:absolute;left:12px;top:10px;width:7px;height:15px;background:#83f5d7;border-radius:8px;box-shadow:18px 0 #83f5d7}i:after{content:'';position:absolute;left:19px;top:24px;width:8px;height:5px;border:2px solid #83f5d7;border-top:none;border-radius:0 0 12px 12px}section{border-radius:22px;background:#202642;padding:20px;margin:0 0 15px}h2{font-size:20px;margin:0 0 12px}p{font-size:15px;margin:8px 0 14px}label{display:block;font-size:14px;margin:12px 0 6px}input,select,textarea,button{display:block;border:0;font:inherit;width:100%;border-radius:12px;padding:12px;color:inherit;background:#11172f}textarea{resize:vertical;min-height:68px}input[type=checkbox]{width:20px;height:20px;margin:0;flex:none;accent-color:#8cf2d8}input[type=range]{padding:0;background:none;accent-color:#8cf2d8}input:focus,select:focus,textarea:focus{outline:2px solid #7be4d2}.pair{display:flex;gap:8px}.pair>*{flex:1;min-width:0}.chk{display:flex;align-items:center;gap:10px;margin:12px 0 6px;font-size:15px}.sw{display:flex;gap:8px;margin:8px 0 4px}.sw button{margin:0;padding:8px 6px;font-size:13px;border-radius:10px;background:#151c35;color:#f2f5ff;border:2px solid transparent}.sw button[aria-pressed=true]{border-color:#8cf2d8}button{background:#8cf2d8;color:#10182b;font-weight:650;cursor:pointer;margin:14px 0 0}button:disabled{opacity:.55;cursor:wait}input[type=file]{font-size:14px}summary{cursor:pointer}details{margin:15px 0 0}a,output{color:#95f7dd}output:not(:empty){position:sticky;display:block;bottom:10px;padding:14px 17px;border-radius:14px;background:#334266;box-shadow:0 4px 30px #1118;font-size:15px;overflow-wrap:anywhere}#code{letter-spacing:6px;text-align:center;font:550 22px monospace}#code::placeholder{color:#727d9c}progress{width:100%;accent-color:#81f0d1;margin:15px 0 0}button.secondary{background:#3c456b;color:white}footer{text-align:center;font-size:13px;color:#a6b4de} [hidden]{display:none!important}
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
.mems{display:flex;flex-direction:column;gap:8px;margin:10px 0}
.mem{display:flex;align-items:center;gap:8px;background:#151c35;padding:10px 12px;border-radius:12px}
.mem span{flex:1;min-width:0;overflow-wrap:anywhere;font-size:14px}
.mem button{width:auto;margin:0;padding:6px 11px;font-size:14px;background:#3c456b;color:#fff}
fieldset{border:0;padding:0;margin:0;min-width:0}fieldset:disabled{display:none}
</style>
<header><i></i><b>Bin Desk</b><small>v)HTML" BIN_VERSION R"HTML(</small></header>
<section><h2>Ghép với màn hình</h2><label for="code">Mã PIN đang hiện trên Bin</label><input id="code" placeholder="000000" inputmode="numeric" maxlength="6" autocomplete="off" pattern="[0-9]{6}">
<p id="settingsNote" role="status">Nhập mã để tải cài đặt đã lưu.</p>
<button id="retry" class="secondary" hidden>Tải lại cài đặt</button></section>
<section id="wifi" hidden><div class="row"><h2>Kết nối Wi-Fi</h2><button type="button" id="rescan">Dò lại</button></div>
<p id="scanNote" role="status">Nhập đủ 6 số PIN để Bin tự dò Wi-Fi 2,4 GHz.</p>
<div id="nets" role="group" aria-label="Mạng Wi-Fi 2,4 GHz"></div>
<form id="network"><label for="ssid">Tên Wi-Fi</label><input id="ssid" required maxlength="32" placeholder="Hoặc nhập tên mạng ẩn" autocomplete="off" autocorrect="off" autocapitalize="none" spellcheck="false"><label for="pass">Mật khẩu Wi-Fi</label><input id="pass" type="password" maxlength="63" autocomplete="new-password">
<button id="join">Kết nối</button></form></section>
<section id="displaySec"><h2>Hiển thị &amp; Âm thanh</h2>
<fieldset id="displayFields" disabled><label for="bright">Độ sáng màn hình: <b id="brightVal">65%</b></label>
<input id="bright" type="range" min="10" max="100" step="1" value="65">
<label for="vol">Âm lượng loa: <b id="volVal">70%</b></label>
<input id="vol" type="range" min="0" max="100" step="1" value="70">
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
<div class="pair"><button id="saveDisp">Áp dụng</button><button id="beepBtn" class="secondary">Thử loa</button></div></fieldset>
<div class="pair"><button id="clock" class="secondary">Đồng bộ giờ</button><button id="rotate" class="secondary">Xoay 180°</button></div></section>
<section id="deskSec"><h2>Tiện ích để bàn</h2>
<fieldset id="deskFields" disabled><label for="citySel">Thành phố thời tiết</label>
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
<button id="saveDesk" class="secondary">Lưu tiện ích</button></fieldset></section>
<section id="aiSec"><h2>Trợ lý AI &amp; Tính cách</h2>
<fieldset id="aiFields" disabled>
<label for="aiMode">Chế độ kết nối</label>
<select id="aiMode"><option value="gemini-live">Gemini Live (Nhanh 1–2s · Miễn phí)</option><option value="xiaozhi">Xiaozhi Cloud (xiaozhi.me · Opus WebSocket)</option><option value="gemini">Gemini chuẩn (Ổn định · Miễn phí)</option><option value="server">Máy chủ riêng (bin_server.py)</option></select>
<div id="aiUrlBox" hidden><label for="aiUrl">Địa chỉ máy chủ AI</label>
<input id="aiUrl" maxlength="95" placeholder="http://192.168.1.x:8787" autocomplete="off" autocorrect="off" autocapitalize="none" spellcheck="false"></div>
<label for="aiTok"><span id="aiTokLbl">Gemini API Key (miễn phí tại aistudio.google.com/apikey)</span> · <small id="aiTokNote">Chưa đặt</small></label>
<input id="aiTok" type="password" maxlength="63" placeholder="Dán khóa AIza... (để trống = giữ nguyên, nhập - để xóa)" autocomplete="off">
<div class="pair"><div><label for="aiPersona">Vai trò / Tính cách</label><select id="aiPersona"><option value="0">Ngoan hiền</option><option value="1">Lầy lội</option><option value="2">Trợ lý gọn</option><option value="3">Động viên</option><option value="4">Tùy chỉnh</option></select></div>
<div><label for="aiVoice">Giọng đọc</label><select id="aiVoice"><option value="0">Nữ rõ ràng (Kore)</option><option value="1">Nam lầy, sôi nổi (Puck)</option><option value="2">Nam tăng động, cực lầy (Fenrir)</option><option value="3">Nữ trẻ trung, nhí nhảnh (Leda)</option><option value="4">Nữ tự nhiên, vui tươi (Aoede)</option><option value="5">Nữ tươi sáng, biểu cảm (Zephyr)</option></select></div></div>
<label for="aiCustom">Mô tả tính cách chi tiết · <small id="aiCount">0 từ · 0 / 16.000 byte</small></label>
<textarea id="aiCustom" rows="7" placeholder="Thoải mái viết chi tiết nhân vật (tới ~2.500 từ tiếng Việt): cách xưng hô, tính cách lầy lội/ngoan hiền, sở thích, ví dụ cách trả lời..."></textarea>
<button id="saveAi" class="secondary">Lưu trợ lý AI</button></fieldset></section>
<section id="memSec"><h2>Ký ức &amp; Riêng tư</h2>
<fieldset id="memFields" disabled>
<label class="chk"><input type="checkbox" id="memOn" checked>Cho phép Bin ghi nhớ thông tin về bạn</label>
<label class="chk"><input type="checkbox" id="greetOn" checked>Chủ động chào hỏi theo khung giờ</label>
<label for="micSens">Độ nhạy micro</label>
<select id="micSens"><option value="0">Thấp (phòng nhiều tiếng ồn)</option><option value="1" selected>Vừa (mặc định)</option><option value="2">Cao (nói nhỏ / ngồi xa)</option></select>
<label class="chk"><input type="checkbox" id="micMute">Tắt micro (chế độ riêng tư)</label>
<button id="savePrefs" class="secondary">Lưu tùy chọn</button>
<label for="memInput">Ký ức Bin đang nhớ · <small id="memCount">0 / 32</small></label>
<div id="memList" class="mems"></div>
<div class="pair"><input id="memInput" maxlength="118" placeholder="Thêm ký ức (vd: Tên tôi là Bin, thích in 3D)"><button id="memAdd" style="flex:0 0 auto;width:auto;margin:0">Thêm</button></div>
<button id="memClear" class="secondary">Xóa tất cả ký ức</button></fieldset></section>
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
let scanning=null,loadTimer,loading,baseline=null,scanAllowed=false;
function showNetworks(text){
 const found=new Map();
 for(const line of text.split('\n')){
  const [power,locked,name]=line.split('\t');
  if(!name||name.includes('\uFFFD')||!Number.isFinite(+power)||!['0','1'].includes(locked))continue;
  if(!found.has(name)||found.get(name).power<+power)found.set(name,{name,power:+power,locked:locked==='1'});
 }
 nets.replaceChildren();
 note.textContent=found.size?'Tìm thấy '+found.size+' mạng 2,4 GHz. Chạm để chọn.':'Chưa thấy mạng 2,4 GHz sau hai lượt dò. Bấm Dò lại hoặc nhập tên mạng ẩn.';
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
function stopScan(){
 if(scanning){scanning.abort();scanning=null}
 el('rescan').disabled=busy
}
async function scan(command='auto'){
 if(el('wifi').hidden||busy||scanning)return;
 const pin=el('code').value;
 if(!/^[0-9]{6}$/.test(pin)){note.textContent=initial;el('code').focus();return}
 const req=scanning=new AbortController();
 const timeout=setTimeout(()=>req.abort(),16000);
 note.textContent='Đang dò Wi-Fi 2,4 GHz…';el('rescan').disabled=true;
 let tries=0;
 try{
  while(scanning===req&&!req.signal.aborted){
   const res=await fetch('/scan',{method:'POST',body:command,headers:{'X-Bin-Pin':pin},signal:req.signal,cache:'no-store'});
   const text=await res.text();
   if(req!==scanning||pin!==el('code').value)return;
   if(res.status===200){showNetworks(text);return}
   if(res.status===403){scanAllowed=false;note.textContent='PIN sai hoặc đã hết hạn. Kiểm tra lại trên Bin.';return}
   if(res.status===202)command='poll';
   else if(res.status!==409||++tries>2){
    note.textContent=(res.status===503&&text)?text:'Bin đang bận. Chờ vài giây rồi bấm Dò lại.';
    return
   }
   await new Promise(resolve=>setTimeout(resolve,450))
  }
  if(req===scanning)note.textContent='Dò quá giờ. Bấm Dò lại hoặc nhập tên mạng.'
 }catch(e){
  if(req===scanning)note.textContent='Kiểm tra kết nối với Wi-Fi của Bin rồi bấm Dò lại.'
 }finally{
  clearTimeout(timeout);
  if(req===scanning)stopScan()
 }
}
function permitScan(){
 if(scanAllowed)return;
 scanAllowed=true;
 if(!el('wifi').hidden)scan()
}
function lockSettings(){
 baseline=null;el('deskFields').disabled=el('displayFields').disabled=el('aiFields').disabled=el('memFields').disabled=true;
 el('foot').textContent='Bin Desk · ES3C40P';
}
el('code').oninput=()=>{
 clearTimeout(loadTimer);
 if(loading){loading.abort();loading=null}
 stopScan();scanAllowed=false;
 lockSettings();nets.replaceChildren();note.textContent=initial;message('');
 el('retry').hidden=true;el('settingsNote').textContent='Nhập mã để tải cài đặt đã lưu.';
 if(/^[0-9]{6}$/.test(el('code').value))loadTimer=setTimeout(loadSettings,350)
};
el('retry').onclick=loadSettings;
el('rescan').onclick=()=>scan('refresh');
el('ssid').oninput=()=>{el('pass').required=false;for(const b of nets.children)b.setAttribute('aria-pressed','false')};
function send(path,body,done){
 if(busy)return;
 const code=el('code').value;
 if(!/^[0-9]{6}$/.test(code)){el('code').focus();return message('Nhập 6 chữ số trên màn hình Bin.')}
 if(scanning){stopScan();note.textContent='Chọn Dò lại để tìm mạng.'}
 busy=true;el('code').readOnly=true;document.querySelectorAll('button').forEach(b=>b.disabled=true);
 const req=new XMLHttpRequest();req.open('POST','/'+path);req.setRequestHeader('X-Bin-Pin',code);req.timeout=150000;
 message('Đang gửi…');
 if(path==='ota'){el('progress').hidden=false;req.upload.onprogress=e=>{if(e.lengthComputable)el('progress').value=e.loaded/e.total*100}}
 req.onload=()=>{message(req.responseText);if(req.status===200){if(path==='wifi')el('pass').value='';if(done)done()}};
 req.onerror=req.ontimeout=()=>message('Kiểm tra màn hình Bin và mạng Wi-Fi, rồi thử lại nếu cần.');
 req.onloadend=()=>{busy=false;el('code').readOnly=false;el('progress').hidden=true;document.querySelectorAll('button').forEach(b=>b.disabled=false)};
 req.send(body);
}
el('network').onsubmit=e=>{e.preventDefault();const ss=el('ssid').value,pw=el('pass').value;
 const n=s=>new TextEncoder().encode(s).length;
 if(n(ss)>32||n(pw)>63||(n(pw)&&n(pw)<8))return message('Tên mạng tối đa 32 byte. Mật khẩu từ 8 đến 63 byte hoặc để trống với mạng mở.');
 send('wifi',ss+'\n'+pw)};
el('rotate').onclick=()=>send('rotate','1');
el('beepBtn').onclick=()=>send('beep',el('vol').value);
const syncDispLabels=()=>{el('brightVal').textContent=el('bright').value+'%';el('volVal').textContent=+el('vol').value===0?'Đang tắt':el('vol').value+'%'};
el('bright').oninput=el('vol').oninput=syncDispLabels;syncDispLabels();
const displayValues=()=>['bright','vol','themeSel','styleSel'].map(id=>el(id).value);
el('saveDisp').onclick=()=>savePatch('display',displayValues());
el('clock').onclick=()=>send('clock',String(Math.floor(Date.now()/1000)));
el('upload').onclick=async()=>{
 let f=el('file').files[0];
 if(!f||f.size<1248||f.size>6291680||await f.slice(0,12).text()!=='BINDESK-S3P1')return message('Hãy chọn đúng gói Bin Desk _OTA.bin. Không dùng tệp USB.');
 send('ota',f)
};
el('check').onclick=()=>{const u=el('feed').value.trim();if(u&&!u.startsWith('https://'))return message('Nhập đường dẫn HTTPS hoặc để trống để tải từ GitHub.');send('check',u||'github')};
el('citySel').onchange=()=>{const v=el('citySel').value;el('customGeo').hidden=!!v;if(v){const [c,la,lo]=v.split('|');el('city').value=c;el('lat').value=la;el('lon').value=lo}};
el('citySel').onchange();
function deskValues(){
 const c=el('city').value.trim().replace(/[\t\r\n]/g,' ');
 const la=el('lat').valueAsNumber,lo=el('lon').valueAsNumber;
 if(!c||new TextEncoder().encode(c).length>31||!Number.isFinite(la)||!Number.isFinite(lo)||Math.abs(la)>90||Math.abs(lo)>180)
  throw Error('Kiểm tra tên thành phố (tối đa 31 byte), vĩ độ và kinh độ.');
 if(!el('alarmTime').value||['nStart','nEnd','nLight'].some(id=>!el(id).value||!el(id).checkValidity()))
  throw Error('Kiểm tra giờ báo thức và chế độ ban đêm.');
 const [ah,am]=el('alarmTime').value.split(':').map(Number);
 return [c,la,lo,+el('alarmOn').checked,ah,am,el('waterM').value,el('restM').value,
  +el('nightOn').checked,el('nStart').value,el('nEnd').value,el('nLight').value].map(String)
}
function savePatch(path,values){
 if(!baseline)return message('Cần tải cài đặt trước khi lưu.');
 const changes=values.map((v,i)=>v===baseline[path][i]?'':v);
 if(!changes.some(Boolean))return message('Chưa có thay đổi.');
 send(path,changes.join('\t'),()=>{baseline[path]=values})
}
el('saveDesk').onclick=()=>{try{savePatch('desk',deskValues())}catch(e){message(e.message)}};
const syncAiMode=()=>{
 const m=el('aiMode').value,gm=m==='gemini'||m==='gemini-live',xz=m==='xiaozhi';
 el('aiUrlBox').hidden=gm||xz;
 el('aiTokLbl').textContent=gm?'Gemini API Key (miễn phí tại aistudio.google.com/apikey)':
  xz?'Cổng Xiaozhi riêng (để trống = xiaozhi.me chính thức)':'Mã truy cập máy chủ (tùy chọn)';
 el('aiTok').placeholder=gm?'Dán khóa AIza... (để trống = giữ nguyên, nhập - để xóa)':
  xz?'Để trống = xiaozhi.me (hoặc nhập ws://... / https://.../ota/)':'Để trống = giữ nguyên, nhập - để xóa';
};
el('aiMode').onchange=syncAiMode;syncAiMode();
const syncAiCount=()=>{
 const t=el('aiCustom').value.replace(/\r/g,'');
 const words=t.trim()?t.trim().split(/\s+/).length:0;
 const bytes=new TextEncoder().encode(t).length;
 el('aiCount').textContent=words+' từ · '+bytes+' / 16.000 byte';
};
el('aiCustom').oninput=syncAiCount;syncAiCount();
function aiValues(){
 const m=el('aiMode').value,builtin=m==='gemini'||m==='gemini-live'||m==='xiaozhi';
 const u=builtin?m:el('aiUrl').value.trim().replace(/\/+$/,'');
 if(!builtin&&u&&!/^https?:\/\/[^/\s:]+/.test(u))throw Error('Địa chỉ máy chủ AI phải bắt đầu bằng http:// hoặc https://');
 return [u,el('aiTok').value.trim(),el('aiPersona').value,el('aiVoice').value,'']
}
el('saveAi').onclick=()=>{
 if(!baseline||!baseline.ai)return message('Cần tải cài đặt trước khi lưu.');
 try{
  const cur=aiValues(),base=baseline.ai;
  const promptText=el('aiCustom').value.replace(/\r/g,'');
  if(new TextEncoder().encode(promptText).length>16000)throw Error('Mô tả tính cách tối đa 16.000 byte (~2.500 từ tiếng Việt).');
  const ch=[
   cur[0]===base[0]?'':(cur[0]||'-'),
   cur[1],
   cur[2]===base[2]?'':cur[2],
   cur[3]===base[3]?'':cur[3],
   ''
  ];
  const aiChanged=ch.some(Boolean);
  const promptChanged=promptText!==baseline.prompt;
  if(!aiChanged&&!promptChanged)return message('Chưa có thay đổi.');
  const sendPrompt=()=>send('prompt',promptText,()=>{baseline.prompt=promptText;syncAiCount()});
  if(aiChanged){
   send('ai',ch.join('\t'),()=>{
    const hasTok=cur[1]==='-'?false:(cur[1]?true:baseline.aiHasTok);
    baseline.ai=[cur[0],'',cur[2],cur[3],''];
    baseline.aiHasTok=hasTok;
    el('aiTok').value='';el('aiTokNote').textContent=hasTok?'Đã lưu mã':'Chưa đặt';
    if(promptChanged)setTimeout(sendPrompt,0);
   })
  }else sendPrompt();
 }catch(e){message(e.message)}
};
const prefValues=()=>[+el('memOn').checked,el('micSens').value,+el('micMute').checked,+el('greetOn').checked].map(String);
el('savePrefs').onclick=()=>savePatch('aiprefs',prefValues());
let memItems=[];
function renderMemories(){
 const box=el('memList');box.replaceChildren();
 el('memCount').textContent=memItems.length+' / 32';
 if(!memItems.length){const p=document.createElement('small');p.textContent='Chưa có ký ức nào. Bạn có thể nói "Nhớ giúp mình..." hoặc thêm bên dưới.';box.append(p);return}
 memItems.forEach((item,idx)=>{
  const row=document.createElement('div');row.className='mem';
  const sp=document.createElement('span');sp.textContent=item;
  const del=document.createElement('button');del.type='button';del.textContent='Xóa';
  del.onclick=()=>{const next=memItems.filter((_,i)=>i!==idx);send('memory',next.join('\n'),()=>{memItems=next;renderMemories()})};
  row.append(sp,del);box.append(row);
 });
}
el('memAdd').onclick=()=>{
 const v=el('memInput').value.trim().replace(/[\r\n\t]+/g,' ');
 if(!v)return;
 if(memItems.length>=32)return message('Đã đủ tối đa 32 ký ức. Hãy xóa bớt trước khi thêm.');
 const next=[...memItems,v];
 send('memory',next.join('\n'),()=>{memItems=next;el('memInput').value='';renderMemories()});
};
el('memClear').onclick=()=>{
 if(!memItems.length)return message('Chưa có ký ức nào để xóa.');
 send('memory','',()=>{memItems=[];renderMemories()});
};
function fillSettings(text){
 const lines=text.split('\n');
 const pick=p=>lines.find(l=>l.startsWith(p+'\t'))||'';
 const f=pick('DESK').split('\t'),d=pick('DISP').split('\t');
 const limits=[[0,1],[0,23],[0,59],[0,180],[0,180],[0,1],[0,23],[0,23],[5,50],[10,100],[0,100],[0,4],[0,2]];
 if(f.length!==13||d.length!==6||f[0]!=='DESK'||d[0]!=='DISP'||
    [...f.slice(4),...d.slice(1,5)].some((v,i)=>!/^\d+$/.test(v)||+v<limits[i][0]||+v>limits[i][1]))throw Error();
 // The AI block is optional and never blocks the other settings from loading.
 let aiBase=['','','0','0',''],aiHasTok=false;
 const a=pick('AI').split('\t');
 if(a.length>=6&&/^[01]$/.test(a[2])&&/^[0-4]$/.test(a[3])&&/^[0-5]$/.test(a[4])){
  const isSrv=a[1].startsWith('http://')||a[1].startsWith('https://');
  el('aiMode').value=isSrv?'server':(a[1]==='gemini-live'||a[1]==='xiaozhi'?a[1]:'gemini');
  el('aiUrl').value=isSrv?a[1]:'';
  el('aiTok').value='';
  aiHasTok=a[2]==='1';
  el('aiPersona').value=a[3];el('aiVoice').value=a[4];
  aiBase=[a[1],'',a[3],a[4],''];
 }else{
  el('aiMode').value='gemini-live';el('aiUrl').value='';el('aiTok').value='';
  el('aiPersona').value='0';el('aiVoice').value='0';
 }
 syncAiMode();
 el('aiTokNote').textContent=aiHasTok?'Đã lưu mã':'Chưa đặt';
 el('aiCustom').value='';syncAiCount();
 el('city').value=f[1];el('lat').value=f[2];el('lon').value=f[3];
 const match=[...el('citySel').options].find(o=>{
  const [city,lat,lon]=o.value.split('|');
  return city===f[1]&&Math.abs(lat-f[2])<0.00005&&Math.abs(lon-f[3])<0.00005
 });
 el('citySel').value=match?match.value:'';el('customGeo').hidden=!!match;
 el('alarmOn').checked=f[4]==='1';
 el('alarmTime').value=f[5].padStart(2,'0')+':'+f[6].padStart(2,'0');
 for(const [id,val] of [['waterM',f[7]],['restM',f[8]]]){
  if(![...el(id).options].some(o=>o.value===val))el(id).add(new Option(val+' phút',val));
  el(id).value=val
 }
 el('nightOn').checked=f[9]==='1';el('nStart').value=f[10];el('nEnd').value=f[11];el('nLight').value=f[12];
 el('bright').value=d[1];el('vol').value=d[2];el('themeSel').value=d[3];el('styleSel').value=d[4];
 const pr=pick('PREF').split('\t');
 if(pr.length>=5&&/^[01]$/.test(pr[1])&&/^[0-2]$/.test(pr[2])&&/^[01]$/.test(pr[3])&&/^[01]$/.test(pr[4])){
  el('memOn').checked=pr[1]==='1';el('micSens').value=pr[2];el('micMute').checked=pr[3]==='1';el('greetOn').checked=pr[4]==='1';
 }else{
  el('memOn').checked=true;el('micSens').value='1';el('micMute').checked=false;el('greetOn').checked=true;
 }
 syncDispLabels();
 baseline={desk:deskValues(),display:displayValues(),ai:aiBase,aiHasTok,prompt:el('aiCustom').value,aiprefs:prefValues()};
 el('foot').textContent='Bin Desk · '+d[5];
 el('deskFields').disabled=el('displayFields').disabled=false;
 el('aiFields').disabled=el('memFields').disabled=false
}
async function loadSettings(){
 const pin=el('code').value,req=loading=new AbortController(),status=el('settingsNote');
 lockSettings();el('retry').hidden=true;status.textContent='Đang tải cài đặt…';
 const timeout=setTimeout(()=>req.abort(),15000);
 let denied=false,error='Chưa tải được cài đặt. Kiểm tra kết nối rồi thử lại.';
 try{
  const res=await fetch('/settings',{cache:'no-store',headers:{'X-Bin-Pin':pin},signal:req.signal});
  if(req!==loading||pin!==el('code').value)return;
  if(res.status===403){
   denied=true;error='PIN sai hoặc đã hết hạn. Kiểm tra lại trên Bin.';
   note.textContent=error;scanAllowed=false
  }
  // Scan has its own PIN check and does not depend on parsing all settings.
  if(res.ok||res.status===503||res.status===409)permitScan();
  if(!res.ok)throw Error();
  const text=await res.text();
  if(req!==loading||pin!==el('code').value)return;
  fillSettings(text);status.textContent='Đã tải cài đặt của Bin.';
  if(baseline&&baseline.ai){
   try{
    const pr=await fetch('/prompt',{cache:'no-store',headers:{'X-Bin-Pin':pin},signal:req.signal});
    if(pr.ok&&req===loading&&pin===el('code').value){
     const pt=(await pr.text()).replace(/\r/g,'');
     el('aiCustom').value=pt;baseline.prompt=pt;syncAiCount();
    }
    const mr=await fetch('/memory',{cache:'no-store',headers:{'X-Bin-Pin':pin},signal:req.signal});
    if(mr.ok&&req===loading&&pin===el('code').value){
     const mt=(await mr.text()).replace(/\r/g,'').trim();
     memItems=mt?mt.split('\n').filter(Boolean):[];renderMemories();
    }
   }catch(_){}
  }
 }catch(e){
  if(req===loading&&pin===el('code').value){
   lockSettings();status.textContent=error;el('retry').hidden=false;
   if(!scanAllowed&&!scanning&&!nets.children.length)note.textContent=denied?error:'Chưa tải được cài đặt. Bạn vẫn có thể bấm Dò lại.'
  }
 }finally{clearTimeout(timeout);if(loading===req)loading=null}
}
fetch('/mode',{cache:'no-store'}).then(r=>r.text()).then(t=>{
 el('wifi').hidden=t!=='ap';el('remote').hidden=t!=='lan';if(t==='ap'&&scanAllowed)scan()
}).catch(()=>message('Mở lại mục Wi-Fi trên Bin.'));
</script></html>)HTML";
