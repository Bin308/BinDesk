import assert from "node:assert/strict";
import worker from "../tools/relay.mjs";
const key="a".repeat(48), token="dummy", env={BIN_READ_KEY:key,GH_READ_TOKEN:token};
const address="https://example.test/"+key, file="BinDesk_ES3C40P_v1.0.0_OTA.bin";
const response=(url)=>worker.fetch(new Request(url),env);
const data=new Uint8Array(2048).fill(33);
let calls=0;
globalThis.fetch=async(url,opt)=>{
 calls++;
 if(url.startsWith("https://api.github.com/")){
  assert.equal(opt.headers.Authorization,"Bearer "+token);
  if(url.endsWith("/latest"))return Response.json({assets:[{id:12,name:file.replace("OTA","USB"),size:2048},{id:14,name:file,size:2048}]});
  assert(url.endsWith("/assets/14"));assert.equal(opt.redirect,"manual");
  return Response.redirect("https://release-assets.githubusercontent.com/asset",302);
 }
 assert.equal(opt.headers,undefined);return new Response(data);
};
assert.equal((await response(address+"test")).status,404);assert.equal(calls,0);
assert.deepEqual(new Uint8Array(await (await response(address)).arrayBuffer()),data);
assert.equal(calls,3);console.log('Private release relay mock passed');
