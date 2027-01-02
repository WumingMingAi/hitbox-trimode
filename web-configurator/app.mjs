import {effectsEditor} from './editor.mjs';
import {oledEditor} from './oled_editor.mjs';
import {defaultKeyPos} from './oled.mjs';
import {scanPage,pins,actions,defaults,validate,Link,BleLink,liveReport,networkBytes,slotStats} from './model.mjs';
const $=id=>document.getElementById(id);
let config=defaults(), tab=0, key=0, device=null, ble=null, link=null, busy=false;
let oledEd=null, lastLive=null, shownOled=null;
const xy=[[9,34],[19,30],[30,31],[40,36],[46,63],[62,33],[71,30],[81,28],[91,30],
          [62,53],[72,48],[81,48],[91,48],[56,9],[65,9],[73,9],[82,9],[91,9]];
const setStatus=text=>{$('status').textContent=text;};
const renderEffects=effectsEditor(()=>config.effects,()=>setStatus('当前编辑尚未保存到设备。'));
let maintenance=false, recommendation=0, lastLock=null;
let role=0, shownEffects=null;
const roleNames=['未连接','单板 Hitbox','PC 迷你接收器','主机盒无线桥','外挂发射端'];
const hex=bytes=>Array.from(bytes,b=>b.toString(16).padStart(2,'0')).join('').toUpperCase();
function elements() {
  for(let i=2;i<=80;i++) $('channel').add(new Option(i+' · '+(2400+i)+' MHz',i));
  $('channel').value=40;
  for(let i=1;i<=4;i++) $('slots').add(new Option(String(i),i));
  for (const [i,name] of actions.entries()) $('mapping').add(new Option(name,i));
  for (const [i,[x,y]] of xy.entries()) {
    const b=document.createElement('button');
    b.className='key'+(i>=13?' small':''); b.style.left=x+'%'; b.style.top=y+'%';
    $('pad').append(b);
  }
  /* The pad doubles as the layout editor: drag a key to move it, the slider
     below sizes it; both mirror into config.keyPos/keyR and the OLED preview. */
  let dragStart=null, moved=false;
  Array.from($('pad').children).forEach((b,i)=>{
    b.addEventListener('pointerdown',e=>{
      key=i; moved=false; dragStart=[e.clientX,e.clientY];
      b.setPointerCapture(e.pointerId);
    });
    b.addEventListener('pointermove',e=>{
      if (!dragStart) return;
      const dx=e.clientX-dragStart[0], dy=e.clientY-dragStart[1];
      if (!moved && Math.hypot(dx,dy)<6) return;
      moved=true;
      const r=$('pad').getBoundingClientRect();
      const x=Math.max(0,Math.min(127,Math.round((e.clientX-r.left)/r.width*128)));
      const y=Math.max(0,Math.min(63,Math.round((e.clientY-r.top)/r.height*64)));
      if (!config.keyPos) config.keyPos=defaultKeyPos.map(p=>[...p]);
      config.keyPos[i]=[Math.max(0,Math.min(127,x-4)),Math.max(0,Math.min(63,y-3))];
      b.style.left=config.keyPos[i][0]/128*100+'%';
      b.style.top=config.keyPos[i][1]/64*100+'%';
      dirty();
    });
    b.addEventListener('pointerup',()=>{dragStart=null; if(moved)render();});
    b.addEventListener('click',()=>{if(!moved){key=i;render();}});
  });
  $('keysize').oninput=()=>{
    if (!config.keyR) config.keyR=Array(18).fill(3);
    config.keyR[key]=+$('keysize').value;
    $('sizeval').textContent=config.keyR[key];
    dirty();
  };
  for(let i=0;i<4;i++) {
    const b=document.createElement('button'); b.textContent='0'+(i+1);
    b.onclick=()=>{tab=i;render();}; $('profiles').append(b);
  }
}
function render() {
  const p=config.profiles[tab];
  const editing=!device || role===1 || role===2 || role===-1;
  document.querySelector('.workspace').hidden=!editing;
  document.querySelector('.workspace').style.display=editing?'':'none';
  const showEffects=editing && config.schema===2;
  $('extensions').hidden=!showEffects;
  $('fx-fields').disabled=busy;
  $('save-fx').disabled=busy || !link;
  if (showEffects && shownEffects!==config.effects) {renderEffects(config.effects); shownEffects=config.effects;}
  for (const option of $('mapping').options) option.disabled=option.index>=20 && config.schema===1;
  $('role').textContent=roleNames[role]??'旧版 Hitbox';
  $('rules').hidden=!editing || !config.rules;
  $('rules').disabled=busy;
  if(config.rules) ['eager','locked','neutral'].forEach((id,i)=>$(id).checked=!!config.rules[i]);
  $('maintenance').hidden=!device || !maintenance;
  $('maintenance').disabled=busy;
  $('adopt').disabled=!recommendation;
  $('rf-fields').disabled=busy || !(role>0);
  $('stats').hidden=role!==2;
  $('slots').disabled=role===3;
  $('slot-label').textContent=role===2?'启用槽位数':'发射槽位';
  const locks=busy;
  Array.from($('pad').children).forEach((b,i)=>{
    b.textContent=actions[p.map[i]]; b.title=pins[i]+' · '+b.textContent;
    b.setAttribute('aria-label',b.title); b.setAttribute('aria-pressed',i===key); b.disabled=locks;
    if (config.keyPos?.[i]) {
      b.style.left=config.keyPos[i][0]/128*100+'%';
      b.style.top=config.keyPos[i][1]/64*100+'%';
    }
  });
  if (config.keyR) { $('keysize').value=config.keyR[key]; $('sizeval').textContent=config.keyR[key]; }
  Array.from($('profiles').children).forEach((b,i)=>{ b.setAttribute('aria-pressed',i===tab); b.disabled=locks; });
  $('keyname').textContent='按键 '+String(key+1).padStart(2,'0')+' · '+pins[key]; $('mapping').value=p.map[key];
  $('socd').selectedIndex=p.socd; $('output').selectedIndex=p.output;
  $('debounce').value=p.debounce; $('debval').textContent=p.debounce+' ms';
  $('active').selectedIndex=config.active; $('divider').value=config.divider/10;
  $('connect').textContent=device?'断开设备':'连接设备'; $('connect').disabled=busy;
  $('connect-ble').textContent=ble?'断开蓝牙':'蓝牙配置连接'; $('connect-ble').disabled=busy || !!device;
  $('save').disabled=!link || busy;
  const oledOk=config.schema===2 && !!link?.canvas;
  $('oled-editor').hidden=!oledOk;
  if (oledOk) {
    if (shownOled!==config.oled) { oledEd.render(); shownOled=config.oled; }
    oledPreview();
  } else shownOled=null;
  for(const id of ['mapping','socd','output','debounce','active','divider','import','export']) $(id).disabled=busy;
}
/* The firmware preview needs the live report plus what only the config
   knows (SOCD/方向/宏存在性) and the link kind (transport). */
function oledPreview() {
  if (!oledEd || $('oled-editor').hidden) return;
  const p=config.profiles[config.active]||config.profiles[0];
  let macros=0;
  for (let i=0;i<6;i++) if (config.effects?.macros?.[i]?.steps?.length) macros|=1<<i;
  const s=lastLive||{pressed:0,mv:0,locked:false};
  oledEd.preview({
    keys:s.pressed, mv:s.mv, active:config.active, player:role===1?1:0,
    socd:p.socd, direction:p.output,
    macros, transport:ble?2:role===2?1:0, wired:!!device && role===1,
    turbo:false, locked:s.locked || !!(config.rules?.[1])
  });
}
function resetDevice() {
  device?.removeEventListener('inputreport',onLive);
  if(ble) {ble.detach();ble=null;}
  maintenance=false;lastLock=null;recommendation=0;$('spectrum').textContent='';
  device=null; link=null; role=0;
  $('stats').tBodies[0].replaceChildren();
  for(const b of $('pad').children) b.classList.remove('held');
  for(const id of ['source','battery','liveprofile']) $(id).textContent='—';
  $('teststate').textContent='实时测试未连接'; render();
}
function applyLive(s) {
  Array.from($('pad').children).forEach((b,i)=>b.classList.toggle('held',!!(s.pressed&(1<<i))));
  if(config.rules && lastLock!==null && s.locked!==lastLock) {
    config.rules[1]=Number(s.locked);$('locked').checked=s.locked;
  }
  lastLock=s.locked;
  $('teststate').textContent=s.locked?'实时测试 · LOCK':'实时测试已连接'; $('liveprofile').textContent='0'+(s.profile+1);
  lastLive=s; oledPreview();
  const pct=Math.round(Math.min(1,Math.max(0,(s.mv-3300)/900))*100);
  $('battery').textContent=s.source ? pct+'% · '+(s.mv/1000).toFixed(2)+' V':'待测';
  $('source').textContent=['无有效读数','P0.04 分压','电池供电','上次拔线读数'][s.source]??'未知';
  $('source').title='P0.04 ADC：'+s.pinMv+' mV';
}
function onLive(event) {
  if(event.device!==device || event.reportId!==0) return;
  const rows=slotStats(event.data);
  if(role===2 && rows) {
    const body=$('stats').tBodies[0]; body.replaceChildren();
    for(const row of rows) {const tr=body.insertRow();for(const cell of row) tr.insertCell().textContent=cell;}
    return;
  }
  const s=liveReport(event.data); if(!s) return;
  applyLive(s);
}
async function work(task) {
  if(busy) return;
  busy=true; render();
  try {await task();} catch(e) {setStatus(e.name==='NotFoundError'?'未选择设备。':e.message);}
  finally {busy=false;render();}
}
$('connect').onclick=()=>work(async()=>{
  if(device) {const old=device; resetDevice(); await old.close(); setStatus('已断开，当前配置可离线编辑。'); return;}
  if(!navigator.hid) throw new Error('请使用桌面 Chrome 或 Edge，通过 HTTPS 打开配置台。');
  const [chosen]=await navigator.hid.requestDevice({filters:[3,4,5,6,7,8,9].map(productId=>({vendorId:0x1209,productId,usagePage:0xff60,usage:1}))});
  if(!chosen) return;
  if(!chosen.opened) await chosen.open();
  device=chosen; link=new Link(chosen); chosen.addEventListener('inputreport',onLive);
  try {
    try {
      const r=await link.command(32);
      maintenance=r[63]===13; role=r[7]; if(!roleNames[role] || !role) throw new Error('设备角色无效');
      $('netid').value=hex(r.slice(8,12)); $('channel').value=r[12]; $('slots').value=r[13];
    } catch(e) { if(chosen.productId!==3) throw e; role=-1; }
    if(role===1 || role===2 || role===-1) {config=await link.read(); tab=config.active;}
    if (oledEd) await oledEd.refresh();
    setStatus(role===2?'已通过接收器读取本体配置（2.4G 隧道）。':
      role===-1?'已读取旧版配置档；无线匹配需要升级固件。':'已读取设备配置。');
  } catch(e) {resetDevice(); await chosen.close().catch(()=>{}); throw e;}
});
navigator.hid?.addEventListener('disconnect',event=>{
  if(event.device===device) { resetDevice(); setStatus('设备已拔出，编辑内容仍保留在本页。'); }
});
$('connect-ble').onclick=()=>work(async()=>{
  if(ble) { const gatt=ble.gatt; resetDevice(); gatt.disconnect(); setStatus('已断开蓝牙配置连接。'); return; }
  if(!navigator.bluetooth) throw new Error('请使用桌面 Chrome 或 Edge，通过 HTTPS 打开配置台。');
  const fail=()=>{throw new Error('蓝牙连接失败：确认手柄处于配置模式（蓝牙模式下按住 AUX+Start+LS 2 秒）');};
  const chosen=await navigator.bluetooth.requestDevice({filters:[{name:'HitBox-CFG'}],optionalServices:[0xffa0]});
  const server=await chosen.gatt.connect().catch(fail);
  const svc=await server.getPrimaryService(0xffa0).catch(fail);
  const cfgChar=await svc.getCharacteristic(0xffa1).catch(fail);
  const liveChar=await svc.getCharacteristic(0xffa2).catch(fail);
  const b=new BleLink(cfgChar,liveChar);
  b.gatt=server;
  chosen.addEventListener('gattserverdisconnected',()=>{
    if(ble===b) { resetDevice(); setStatus('蓝牙配置连接已断开，手柄恢复游戏广播。'); }
  });
  ble=b; link=b; role=1; maintenance=false;
  try {
    config=await b.read(); tab=config.active;
    if (oledEd) await oledEd.refresh();
  } catch(e) { resetDevice(); server.disconnect(); throw e; }
  await b.onLive(applyLive);
  setStatus('已通过蓝牙读取本体配置，实时测试运行中。');
});
$('save').onclick=()=>work(async()=>{
  config=await link.save(config, oledEd ? oledEd.canvasDirty() : false);
  if (oledEd) oledEd.clearDirty();
  setStatus('已写入设备，并回读核对配置。');
});
$('save-fx').onclick=()=>$('save').click();
$('oled-save-pos').onclick=()=>$('save').click();
const dirty=()=>{render();setStatus('当前编辑尚未保存到设备。');};
$('mapping').onchange=e=>{config.profiles[tab].map[key]=Number(e.target.value);dirty();};
for (const name of ['socd','output']) $(name).onchange=e=>{config.profiles[tab][name]=e.target.selectedIndex;dirty();};
$('debounce').oninput=e=>{config.profiles[tab].debounce=Number(e.target.value);dirty();};
$('active').onchange=e=>{config.active=e.target.selectedIndex;dirty();};
$('divider').onchange=e=>{
  const n=Math.round(10*Number(e.target.value));
  if(n!==0 && (n<15 || n>50 || !Number.isInteger(n))) {render();setStatus('倍率可选 0 或 1.5–5.0。');return;}
  config.divider=n;dirty();
};
$('export').onclick=()=>{
  const url=URL.createObjectURL(new Blob([JSON.stringify(config,null,2)+'\n'],{type:'application/json'}));
  const a=document.createElement('a');a.href=url;a.download='hitbox-profiles.json';a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);
};
$('import').onclick=()=>$('file').click();
$('file').onchange=()=>work(async()=>{
  const f=$('file').files[0];$('file').value='';if(!f) return;
  if(f.size>32768) throw new Error('JSON 文件过大');
  const candidate=JSON.parse(await f.text());
  if(!validate(candidate)) throw new Error('JSON 格式或按键参数无效，当前配置已保留');
  if (link && !link.extended && candidate.schema===2) throw new Error('此配置需要 v1.2 固件');
  if (candidate.schema===1 && config.schema===2) Object.assign(candidate,{schema:2,effects:config.effects});
  if (config.rules && !candidate.rules) candidate.rules=[...config.rules];
  config=candidate;tab=config.active;setStatus('已导入 4 个配置档，保存到设备后生效。');
});
$('random').onclick=()=>{$('netid').value=hex(crypto.getRandomValues(new Uint8Array(4)));};
async function saveNetwork(){
  const bytes=networkBytes($('netid').value,Number($('channel').value),Number($('slots').value));
  await link.command(33,0,null,0,0,bytes);
  const r=await link.command(32);
  if(!bytes.every((b,i)=>b===r[8+i])) throw new Error('无线设置回读不一致');
  setStatus(role===1?'已保存并回读；拔线进入无线后生效。':'已保存并回读；请将此板完全断电再上电后生效。');
}
$('rf-save').onclick=()=>work(saveNetwork);
['eager','locked','neutral'].forEach((id,i)=>$(id).onchange=()=>{config.rules[i]=Number($(id).checked);dirty();});
const delay=ms=>new Promise(ok=>setTimeout(ok,ms));
$('scan').onclick=()=>work(async()=>{
  recommendation=0;
  let r=await link.command(35,0,null,0,0,[1]);
  const deadline=performance.now()+2500;
  while(!r[9] && performance.now()<deadline) {await delay(25);r=await link.command(35);}
  const first=scanPage(r,0),second=scanPage(await link.command(35,1),1);
  recommendation=r[8];$('spectrum').textContent=first.concat(second).map((v,i)=>(2402+i)+' MHz '+v+' dBm').join(' · ');
  setStatus('推荐信道 '+recommendation+'。同组设备需要相同信道。');
});
$('adopt').onclick=()=>work(async()=>{$('channel').value=recommendation;await saveNetwork();});
$('pair').onclick=()=>work(async()=>{
  await link.command(36,0,null,0,0,[1]);setStatus('请贴近对端，在两台板上开启配对。');
  const deadline=performance.now()+18000;
  while(performance.now()<deadline) {
    await delay(250);const r=await link.command(36);
    if(r[8]===2) {
      const m=await link.command(32);$('netid').value=hex(m.slice(8,12));$('channel').value=m[12];$('slots').value=m[13];
      setStatus('配对成功，新网络已保存。');return;
    }
    if(r[8]!==1) throw Error(r[8]===3?'配对超时，已恢复原配置':'配对失败，请检查设备配置');
  }
  throw Error('等待配对结果超时');
});
$('dfu').onclick=()=>work(async()=>{
  await link.command(37,0,null,0,0,new TextEncoder().encode('UF2!5284'));
  setStatus('已请求重启，请查看 UF2 盘。');
});
elements();
oledEd=oledEditor(()=>config,()=>setStatus('当前编辑尚未保存到设备。'),()=>link);
render();
