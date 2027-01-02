"""Run offline with Playwright Chromium. Mock only HTTP replies, send real OTA bytes."""
from pathlib import Path
from playwright.sync_api import sync_playwright
import os,re
base=Path(__file__).resolve().parents[1]
src=(base/'firmware/BinDesk/Web.h').read_text()
ver=re.search(r'BIN_VERSION "(.*?)"',(base/'firmware/BinDesk/Version.h').read_text())[1]
page_src=src.split('R"HTML(',1)[1].rsplit(')HTML"',1)[0].replace(')HTML" BIN_VERSION R"HTML(',ver)
ota=base/'dist'/f'BinDesk_ES3C40P_v{ver}_OTA.bin'
usb=base/'dist'/f'BinDesk_ES3C40P_v{ver}_USB.bin'
networks=("-83\t1\tWi-Fi Bàn\n-62\t0\tKhách\n-40\t1\tWi-Fi Bàn\n"
          "-75\t1\t<img src=x onerror=alert(1)>\n-70\t1\t"+"a"*32+"\n").encode()
with sync_playwright() as pw:
 browser=pw.chromium.launch(executable_path=os.environ.get('BROWSER_BIN'),args=['--no-sandbox','--disable-gpu','--disable-dev-shm-usage'])
 for mode in ['ap','lan']:
  page=browser.new_page(viewport={'width':360,'height':820})
  errors=[];posted=[];scans=[];reads=[];fail_save=[True]
  page.on("pageerror",lambda err: errors.append(str(err)))
  from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
  from threading import Thread
  class Handler(BaseHTTPRequestHandler):
   def log_message(self,*args):pass
   def answer(self,body,typ="text/plain",status=200):
    self.send_response(status);self.send_header("Content-Type",typ+"; charset=utf-8")
    self.send_header("Content-Length",str(len(body)));self.end_headers()
    self.wfile.write(body)
   def do_GET(self):
    if self.path=="/settings":
     reads.append(self.headers.get("X-Bin-Pin"))
     if reads[-1]!='012346':return self.answer(b"Wrong PIN",status=403)
     if len(reads)==2:return self.answer(b"Unavailable",status=503)
     if len(reads)==3:return self.answer(b"DESK\ttruncated")
     return self.answer(("DESK\tHuế\t16.4637\t107.5909\t1\t6\t3\t45\t60\t1\t20\t6\t8\n"
                         "DISP\t75\t30\t2\t1\tES3C40P\n"
                         "AI\thttp://192.168.1.9:8787\t1\t1\t0\tLầy lội bạn thân\ndòng thừa của bản xem trước cũ\n"
                         "PREF\t1\t1\t0\t1").encode())
    if self.path=="/prompt":
     if self.headers.get("X-Bin-Pin")!='012346':return self.answer(b"Wrong PIN",status=403)
     return self.answer("Dòng 1: Lầy lội\nDòng 2: Thích in 3D".encode())
    if self.path=="/memory":
     if self.headers.get("X-Bin-Pin")!='012346':return self.answer(b"Wrong PIN",status=403)
     return self.answer("Tên tôi là Bin\nThích in 3D Bambu Lab".encode())
    if self.path in ("/display","/desk"):errors.append("legacy config read")
    if self.path=="/mode":return self.answer(mode.encode())
    self.answer(page_src.encode(),"text/html")
   def do_POST(self):
    size=int(self.headers["Content-Length"])
    post=(self.path[1:],self.headers["X-Bin-Pin"],self.rfile.read(size))
    if self.path=='/scan':
     scans.append(post)
     if post[1]!='012346':return self.answer(b"Wrong PIN",status=403)
     if len(scans) in (1,2,4):return self.answer(b'busy',status=202)
     if len(scans)==5:return self.answer(b'')
     if len(scans)==6:return self.answer(b'busy',status=409)
     if len(scans)==7:return self.answer(b'Network unavailable',status=503)
     return self.answer(networks)
    posted.append(post)
    if self.path=='/display' and fail_save:
     fail_save.pop()
     return self.answer(b"NVS error",status=500)
    if self.path=='/prompt':return self.answer(b"PROMPT_OK")
    if self.path=='/memory':return self.answer(b"MEM_OK")
    if self.path=='/aiprefs':return self.answer(b"PREF_OK")
    self.answer(b"OK")
  srv=ThreadingHTTPServer(("127.0.0.1",0),Handler)
  Thread(target=srv.serve_forever,daemon=True).start()
  page.goto("http://127.0.0.1:%d/"%srv.server_port)
  page.set_default_timeout(6000)
  page.wait_for_selector('#wifi' if mode=='ap' else '#remote')
  assert page.locator('#wifi').is_visible()==(mode=='ap')
  assert page.evaluate("document.documentElement.scrollWidth <= 360")
  page.click('#clock');assert not posted
  page.fill('#code','01234')
  assert not reads and page.is_disabled('#saveDesk') and page.is_disabled('#saveDisp') and page.is_disabled('#saveAi')
  if mode=='ap':
   page.click('#rescan');assert not scans
  page.fill('#code','012345')
  page.wait_for_function("document.querySelector('#settingsNote').textContent.includes('PIN sai')")
  assert not scans and not page.locator('#nets button').count()
  page.fill('#code','012346')
  for count in [2,3]:
   page.wait_for_selector('#retry')
   assert len(reads)==count and page.is_disabled('#saveDesk') and page.is_disabled('#saveDisp')
   if mode=='ap' and count==2:
    # A 503 reading settings must not block the independent, PIN-checked picker.
    page.wait_for_selector('#nets button')
    assert [s[2] for s in scans]==[b'auto',b'poll',b'poll']
    page.click('#rescan')
    page.wait_for_function("document.querySelector('#scanNote').textContent.includes('Chưa thấy')")
    assert not page.locator('#nets button').count() and scans[-1][2]==b'poll'
   if mode=='ap' and count==3:
    # The second settings reply was truncated. Dò lại must still reach the device.
    page.click('#rescan')
    page.wait_for_function("document.querySelector('#scanNote').textContent==='Network unavailable'")
    assert page.is_disabled('#saveDesk')
    page.click('#rescan')
    page.wait_for_selector('#nets button')
   page.click('#retry')
  page.wait_for_function("document.querySelector('#saveDesk').matches(':enabled')")
  assert reads==['012345','012346','012346','012346']
  assert page.input_value('#alarmTime')=='06:03' and page.is_checked('#alarmOn')
  assert page.input_value('#vol')=='30' and page.input_value('#bright')=='75'
  assert page.input_value('#aiUrl')=='http://192.168.1.9:8787' and page.input_value('#aiTok')==''
  assert page.locator('#aiTokNote').text_content()=='Đã lưu mã'
  assert page.input_value('#aiPersona')=='1'
  page.wait_for_function("document.querySelector('#aiCustom').value.includes('Dòng 2')")
  if mode=='ap':
   page.wait_for_selector('#nets button')
   assert scans[-1]==('scan','012346',b'refresh') and len(scans)==8
   assert page.locator('#nets bdi').all_text_contents()==['Wi-Fi Bàn','Khách','a'*32,'<img src=x onerror=alert(1)>']
   assert not page.locator('#nets img').count()
   assert page.evaluate("document.documentElement.scrollWidth <= 360")
   if os.environ.get('BIN_TEST_CAPTURE'):
    page.screenshot(path=str(base/'build/test/scan.png'),full_page=True)
   page.locator('#nets button').first.click()
   assert page.input_value('#ssid')=='Wi-Fi Bàn'
   page.click('#join');assert not posted
   page.fill('#pass','abc12345');page.locator('#nets button').nth(1).click()
   assert page.input_value('#ssid')=='Khách' and page.input_value('#pass')==''
   page.fill('#ssid','Wi-Fi ẩn');page.fill('#pass','abc12345')
   page.click('#rescan');page.wait_for_function("!document.querySelector('#rescan').disabled")
   assert page.input_value('#ssid')=='Wi-Fi ẩn' and page.input_value('#pass')=='abc12345'
   page.click('#join')
   page.wait_for_function("document.querySelector('output').textContent==='OK'")
   assert posted.pop()==('wifi','012346','Wi-Fi ẩn\nabc12345'.encode())
   page.locator('#nets button').first.click();page.fill('#pass','abc12345');page.click('#join')
   page.wait_for_function("document.querySelector('output').textContent==='OK'")
   assert posted.pop()==('wifi','012346','Wi-Fi Bàn\nabc12345'.encode())
  def expect_post(button,path,body,expected="OK"):
   page.click('#'+button)
   page.wait_for_function("document.querySelector('output').textContent==='"+expected+"'")
   assert posted.pop()==(path,'012346',body)
  page.select_option('#restM','30')
  expect_post('saveDesk','desk',b'\t'*7+b'30'+b'\t'*4)
  page.select_option('#themeSel','4')
  expect_post('saveDisp','display',b'\t\t4\t',"NVS error")
  expect_post('saveDisp','display',b'\t\t4\t')
  page.select_option('#citySel','')
  page.fill('#lat','');page.fill('#lon','0')
  page.click('#saveDesk');assert not posted
  page.fill('#lat','0')
  expect_post('saveDesk','desk',b'\t0\t0'+b'\t'*9)
  for volume in ['90','0']:
   page.locator('#vol').evaluate("(el,v)=>{el.value=v; el.dispatchEvent(new Event('input'))}",volume)
   expect_post('beepBtn','beep',volume.encode())
  long_role=("Bin là bạn thân siêu lầy lội thích in 3D.\n"*200).strip()
  page.select_option('#aiPersona','4');page.fill('#aiCustom',long_role);page.fill('#aiTok','-')
  page.click('#saveAi')
  page.wait_for_function("document.querySelector('output').textContent==='PROMPT_OK'")
  assert posted[-2]==('ai','012346',b'\t-\t4\t\t') and posted[-1]==('prompt','012346',long_role.encode())
  posted.pop();posted.pop()
  assert page.locator('#aiTokNote').text_content()=='Chưa đặt' and '2000 từ' in page.locator('#aiCount').text_content()
  page.select_option('#aiMode','gemini-live')
  assert not page.locator('#aiUrlBox').is_visible()
  page.select_option('#aiVoice','2')
  page.fill('#aiTok','AIzaFreeKey999')
  expect_post('saveAi','ai',b'gemini-live\tAIzaFreeKey999\t\t2\t')
  assert page.locator('#aiTokNote').text_content()=='Đã lưu mã' and page.input_value('#aiTok')==''
  page.select_option('#aiMode','xiaozhi')
  assert not page.locator('#aiUrlBox').is_visible()
  expect_post('saveAi','ai',b'xiaozhi\t\t\t\t')
  page.select_option('#aiMode','gemini')
  expect_post('saveAi','ai',b'gemini\t\t\t\t')
  page.wait_for_function("document.querySelector('#memCount').textContent==='2 / 32'")
  page.select_option('#micSens','0');page.check('#micMute')
  expect_post('savePrefs','aiprefs',b'\t0\t1\t','PREF_OK')
  page.fill('#memInput','Uống cà phê sáng')
  expect_post('memAdd','memory','Tên tôi là Bin\nThích in 3D Bambu Lab\nUống cà phê sáng'.encode(),'MEM_OK')
  assert page.locator('#memCount').text_content()=='3 / 32'
  page.locator('#memList button').first.click()
  page.wait_for_function("document.querySelector('#memCount').textContent==='2 / 32'")
  assert posted.pop()==('memory','012346','Thích in 3D Bambu Lab\nUống cà phê sáng'.encode())
  page.click('#memClear')
  page.wait_for_function("document.querySelector('#memCount').textContent==='0 / 32'")
  assert posted.pop()==('memory','012346',b'')
  assert page.evaluate("document.documentElement.scrollWidth <= 360")
  if mode=='lan':
   page.click('#remote summary')
   expect_post('check','check',b'github')
  page.set_input_files('#file',usb);page.click('#upload')
  page.wait_for_function("document.querySelector('output').textContent.includes('USB')")
  assert not posted
  page.set_input_files('#file',ota);page.click('#upload')
  page.wait_for_function("document.querySelector('output').textContent==='OK'")
  assert posted.pop()==('ota','012346',ota.read_bytes())
  assert len(scans)==(9 if mode=='ap' else 0)
  assert not errors,errors
  page.close();srv.shutdown();srv.server_close()
 browser.close()
 print("AP/LAN, PIN, scan despite settings failure, async poll, empty list, busy retry, partial save, NVS failure, zero coordinates, speaker preview, auto scan, sorting, hostile SSID, refresh, hidden SSID, UTF-8 Wi-Fi and OTA passed.")
