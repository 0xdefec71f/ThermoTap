#pragma once

static const char DASHBOARD[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>ThermoTap</title>
<style>
*{box-sizing:border-box}
body{margin:0;background: #101519;color: #f5f6ef;font:16px/1.5 system-ui,sans-serif}
main{max-width:480px;margin:auto;padding:clamp(20px,5vh,52px) 20px}
header,section,dl div{display:flex;align-items:center;justify-content:space-between;gap:12px}
h1{font-size:30px;letter-spacing:-1.3px;margin:0}
h1 span{color: #aa0000 }
small,dt,footer{color: #aab8bf}
section{margin:22px 0 12px;justify-content:flex-start;gap:20px;font-size:14px}
section span:before{content:"";display:inline-block;width:9px;height:9px;border-radius:50%;margin-right:7px;background: #83919a }
span[data-up=true]:before{background: #69deb0 }
span[data-up=false]:before{background: #aa0000 }
dl{background: #1b242a;border:1px solid #303c43;border-radius:16px;padding:4px 18px;margin:0 0 20px}
dl div{padding:12px 0;border-bottom:1px solid #303c43}
dl div:last-child{border:0}
dd{margin:0;text-align:right;overflow-wrap:anywhere;font:14px/1.6 monospace}
button{width:100%;border:0;border-radius:12px;padding:16px;background: #aa0000;color: #251607;font:bold 17px system-ui;cursor:pointer}
button:disabled{background: #344149;color: #bac6cb;cursor:default}
button:focus-visible{outline:3px solid white;outline-offset:3px}
p,footer{text-align:center;font-size:14px;margin:12px 0}
</style></head>
<body><main>
<header><h1>Thermo<span>Tap</span></h1><small id="fw_version"></small></header>
<section><span id="wifi">Wi-Fi</span><span id="alive">MQTT</span></section>
<dl>
<div><dt>IP address</dt><dd id="ip">—</dd></div>
<div><dt>MAC address</dt><dd id="mac">—</dd></div>
<div><dt>Signal</dt><dd id="rssi">—</dd></div>
<div><dt>MQTT broker</dt><dd id="mqtt_host">—</dd></div>
<div><dt>Uptime</dt><dd id="uptime">—</dd></div>
<div><dt>Reset reason</dt><dd id="restart_reason">—</dd></div>
<div><dt>Servo</dt><dd id="servo">—</dd></div>
</dl>
<button id="trigger" disabled>Trigger heater</button>
<p id="message" role="status">Connecting…</p>
<footer>Runs the remote's button sequence. Heater state is unknown.</footer>
</main>
<script>
const el=id=>document.getElementById(id), button=el('trigger'), message=el('message');
let timer, generation=0, result='';
async function request(path,options={}){
  const controller=new AbortController();
  const timeout=setTimeout(()=>controller.abort(),4500);
  try{return await fetch('/api/'+path,{...options,signal:controller.signal,cache:'no-store'})}
  finally{clearTimeout(timeout)}
}
async function refresh(){
  const current=++generation;
  try{
    const response=await request('status');
    if(!response.ok)throw Error();
    const data=await response.json();
    if(current!==generation)return;
    for(const id of ['ip','mac','mqtt_host','uptime','restart_reason','servo'])el(id).textContent=data[id];
    el('rssi').textContent=data.rssi+' dBm';
    el('fw_version').textContent='v'+data.fw_version;
    for(const id of ['wifi','alive']){
      el(id).dataset.up=data[id];
      el(id).textContent=(id==='wifi'?'Wi-Fi':'MQTT')+(data[id]?' online':' offline');
    }
    button.disabled=data.servo!=='idle'||!data.wifi;
    message.textContent=button.disabled?'Servo busy':result;
    result='';
  }catch{
    if(current!==generation)return;
    button.disabled=true;
    message.textContent='Device unreachable. Retrying…';
    for(const id of ['wifi','alive']){
      delete el(id).dataset.up;
      el(id).textContent=id==='wifi'?'Wi-Fi unknown':'MQTT unknown';
    }
    for(const cell of document.querySelectorAll('dd'))cell.textContent='—';
  }finally{if(current===generation)timer=setTimeout(refresh,2000)}
}
button.onclick=async()=>{
  if(button.disabled)return;
  button.disabled=true;
  clearTimeout(timer);
  ++generation;
  message.textContent='Sending…';
  try{
    const response=await request('trigger',{method:'POST',headers:{'X-ThermoTap':'trigger'}});
    result=response.status===202?'Sequence accepted':response.status===409?'Servo busy':'Command rejected';
  }catch{result='No confirmation. Check the remote.'}
  message.textContent=result;
  refresh();
};
refresh();
</script></body></html>)HTML";
