// Optional Cloudflare Worker. Set secrets BIN_READ_KEY (48 lowercase hex digits)
// and GH_READ_TOKEN (read-only contents access to Bin308/BinDesk, never on ESP).
export default {
 async fetch(request, env) {
  const u = new URL(request.url);
  const key = env.BIN_READ_KEY;
  const fail = () => new Response("Unavailable", {status:404,headers:{"Cache-Control":"no-store"}});
  if (request.method !== "GET" || !/^[a-f0-9]{48}$/.test(key || "") ||
      u.pathname !== "/" + key || !env.GH_READ_TOKEN) return fail();
  const api="https://api.github.com/repos/Bin308/BinDesk/releases/";
  const headers={Authorization:"Bearer "+env.GH_READ_TOKEN, Accept:"application/vnd.github+json", "User-Agent":"BinDesk-OTA"};
  const latest=await fetch(api+"latest", {headers,redirect:"manual"});
  if(!latest.ok)return fail();
  const release=await latest.json();
  const item=release.assets?.find(f=>/^BinDesk_ES3C40P_v\d+\.\d+\.\d+_OTA\.bin$/.test(f.name));
  if(!item||!Number.isSafeInteger(item.id)||item.size>6291680||item.size<1248)return fail();
  headers.Accept="application/octet-stream";
  let response=await fetch(api+"assets/"+item.id,{headers,redirect:"manual"});
  if(response.status===302){
    const dest=new URL(response.headers.get("Location"));
    if(dest.protocol!=="https:"||!dest.hostname.endsWith(".githubusercontent.com"))return fail();
    // Never forward Authorization to the signed redirect target.
    response=await fetch(dest.href,{redirect:"manual"});
  }
  if(!response.ok)return fail();
  const bytes=await response.arrayBuffer();
  if(bytes.byteLength!==item.size)return fail();
  return new Response(bytes,{headers:{"Content-Type":"application/octet-stream","Cache-Control":"private, no-store","Content-Encoding":"identity"}});
 }
}
