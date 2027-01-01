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
  errors=[];posted=[];scans=[]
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
    if self.path=="/mode":return self.answer(mode.encode())
    self.answer(page_src.encode(),"text/html")
   def do_POST(self):
    size=int(self.headers["Content-Length"])
    post=(self.path[1:],self.headers["X-Bin-Pin"],self.rfile.read(size))
    if self.path=='/scan':
     scans.append(post)
     if post[1]!='012346':return self.answer(b"Wrong PIN",status=403)
     return self.answer(b'' if len(scans)==3 else networks)
    posted.append(post)
    self.answer(b"OK")
  srv=ThreadingHTTPServer(("127.0.0.1",0),Handler)
  Thread(target=srv.serve_forever,daemon=True).start()
  page.goto("http://127.0.0.1:%d/"%srv.server_port)
  page.set_default_timeout(2500)
  page.wait_for_selector('#wifi' if mode=='ap' else '#remote')
  assert page.locator('#wifi').is_visible()==(mode=='ap')
  assert page.evaluate("document.documentElement.scrollWidth <= 360")
  page.click('#clock');assert not posted
  page.fill('#code','01234')
  if mode=='ap':
   page.click('#rescan');assert not scans
   page.fill('#code','012345')
   page.wait_for_function("document.querySelector('#scanNote').textContent.includes('PIN sai')")
   assert len(scans)==1 and not page.locator('#nets button').count()
  page.fill('#code','012346')
  if mode=='ap':
   page.wait_for_selector('#nets button')
   assert scans[-1]==('scan','012346',b'1') and len(scans)==2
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
   page.click('#rescan')
   page.wait_for_function("document.querySelector('#scanNote').textContent.includes('Chưa thấy')")
   assert not page.locator('#nets button').count()
   page.fill('#ssid','Wi-Fi ẩn');page.fill('#pass','abc12345')
   page.click('#rescan');page.wait_for_selector('#nets button')
   assert page.input_value('#ssid')=='Wi-Fi ẩn' and page.input_value('#pass')=='abc12345'
   page.click('#join')
   page.wait_for_function("document.querySelector('output').textContent==='OK'")
   assert posted.pop()==('wifi','012346','Wi-Fi ẩn\nabc12345'.encode())
   page.locator('#nets button').first.click();page.fill('#pass','abc12345');page.click('#join')
   page.wait_for_function("document.querySelector('output').textContent==='OK'")
   assert posted.pop()==('wifi','012346','Wi-Fi Bàn\nabc12345'.encode())
  page.set_input_files('#file',usb);page.click('#upload')
  page.wait_for_function("document.querySelector('output').textContent.includes('USB')")
  assert not posted
  page.set_input_files('#file',ota);page.click('#upload')
  page.wait_for_function("document.querySelector('output').textContent==='OK'")
  assert posted.pop()==('ota','012346',ota.read_bytes())
  assert len(scans)==(4 if mode=='ap' else 0)
  assert not errors,errors
  page.close();srv.shutdown();srv.server_close()
 browser.close()
 print("AP/LAN, PIN, auto scan, sorting, hostile SSID, refresh, hidden SSID, UTF-8 Wi-Fi and OTA passed.")
