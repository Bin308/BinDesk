"""Run offline with Playwright Chromium. Mock only HTTP replies, send real OTA bytes."""
from pathlib import Path
from playwright.sync_api import sync_playwright
import os,re
base=Path(__file__).resolve().parents[1]
src=(base/'firmware/BinDesk/Web.h').read_text()
ver=re.search(r'BIN_VERSION "(.*?)"',(base/'firmware/BinDesk/Version.h').read_text())[1]
page_src=src.split('R"HTML(',1)[1].rsplit(')HTML"',1)[0].replace(')HTML" BIN_VERSION R"HTML(',ver)
ota=next((base/'dist').glob('*_OTA.bin'))
usb=next((base/'dist').glob('*_USB.bin'))
with sync_playwright() as pw:
 browser=pw.chromium.launch(executable_path=os.environ.get('BROWSER_BIN'),args=['--no-sandbox','--disable-gpu','--disable-dev-shm-usage'])
 for mode in ['ap','lan']:
  page=browser.new_page(viewport={'width':360,'height':820})
  errors=[];posted=[]
  page.on("pageerror",lambda err: errors.append(str(err)))
  from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
  from threading import Thread
  class Handler(BaseHTTPRequestHandler):
   def log_message(self,*args):pass
   def answer(self,body,typ="text/plain"):
    self.send_response(200);self.send_header("Content-Type",typ+"; charset=utf-8")
    self.send_header("Content-Length",str(len(body)));self.end_headers()
    self.wfile.write(body)
   def do_GET(self):
    if self.path=="/mode":return self.answer(mode.encode())
    self.answer(page_src.encode(),"text/html")
   def do_POST(self):
    size=int(self.headers["Content-Length"])
    posted.append((self.path[1:],self.headers["X-Bin-Pin"],self.rfile.read(size)))
    self.answer(b"OK")
  srv=ThreadingHTTPServer(("127.0.0.1",0),Handler)
  Thread(target=srv.serve_forever,daemon=True).start()
  page.goto("http://127.0.0.1:%d/"%srv.server_port)
  page.set_default_timeout(2500)
  page.wait_for_selector('#wifi' if mode=='ap' else '#remote')
  assert page.locator('#wifi').is_visible()==(mode=='ap')
  assert page.evaluate("document.documentElement.scrollWidth <= 360")
  page.click('#clock');assert not posted
  page.fill('#code','012346')
  if mode=='ap':
   page.fill('#ssid','Wi-Fi Bàn');page.fill('#pass','abc12345');page.click('form button')
   page.wait_for_function("document.querySelector('output').textContent==='OK'")
   assert posted.pop()==('wifi','012346','Wi-Fi Bàn\nabc12345'.encode())
  page.set_input_files('#file',usb);page.click('#upload')
  page.wait_for_function("document.querySelector('output').textContent.includes('USB')")
  assert not posted
  page.set_input_files('#file',ota);page.click('#upload')
  page.wait_for_function("document.querySelector('output').textContent==='OK'")
  assert posted.pop()==('ota','012346',ota.read_bytes())
  assert not errors,errors
  page.close();srv.shutdown();srv.server_close()
 browser.close()
 print("Mobile page AP/LAN, PIN, UTF-8 Wi-Fi, USB rejection and OTA upload passed.")
