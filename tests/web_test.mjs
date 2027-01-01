import assert from 'node:assert/strict';
import {defaults,validate,Link,liveReport} from '../web-configurator/model.mjs';
const initial=defaults();assert(validate(initial));
const invalid=structuredClone(initial);invalid.profiles[2].map[16]=99;assert(!validate(invalid));
const {encodeRecord,decodeRecord,estimatedCurrent}=await import('../web-configurator/effects.mjs');
let extended=true, canvasCap=true;
let stored=defaults(),draft=null,reply;
const fake={
  async sendFeatureReport(id,q) {
    assert.equal(id,0);assert.equal(q.length,64);reply=new Uint8Array(q);
    const slot=q[7];
    if(q[3]===1) {reply[31]=extended?12:0;
      if(extended&&canvasCap){reply[36]=13;reply.set([stored.oled.layout,stored.oled.flags,stored.oled.height],37);}
      const p=stored.profiles[slot];reply.set([p.socd,p.output,p.debounce,...p.map],10);}
    if(q[3]===2) draft=structuredClone(stored);
    if(q[3]===3) draft.profiles[slot]={socd:q[10],output:q[11],debounce:q[12],map:[...q.slice(13,31)]};
    if(q[3]===6) reply.set(encodeRecord(stored.effects,slot),10);
    if(q[3]===7) decodeRecord(draft.effects,slot,q.subarray(10));
    if(q[3]===8) {const c=stored.canvas||new Array(1024).fill(0);reply.set(c.slice(slot*54,slot*54+54),10);}
    if(q[3]===9) {const len=slot===18?52:54;if(!draft.canvas)draft.canvas=new Array(1024).fill(0);
      draft.canvas.splice(slot*54,len,...q.slice(10,10+len));}
    if(q[3]===10) {reply.set(stored.keyPos.flat(),10);reply.set(stored.keyR,46);}
    if(q[3]===11) {draft.keyPos=Array.from({length:18},(_,i)=>[q[10+2*i],q[11+2*i]]);
      draft.keyR=Array.from(q.slice(46,64));}
    if(q[3]===12) reply.set(stored.oledPos,10);
    if(q[3]===13) draft.oledPos=Array.from(q.slice(10,20));
    if(q[3]===4) {draft.active=q[8];draft.divider=q[9];
      if(q[36]===14)draft.oled={layout:q[37],flags:q[38],height:q[39]};stored=draft;}
    reply[8]=stored.active;reply[9]=stored.divider;
  },
  async receiveFeatureReport(){return new DataView(reply.buffer);}
};
const link=new Link(fake);initial.active=3;initial.profiles[1].map[0]=19;
initial.effects.macros[5]={mode:2,steps:[{keys:0x30001,hold:65535,gap:512}]};
initial.effects.accessory=3;initial.effects.ledMap=[3,2,1,0,1];
initial.effects.allow=0x3ffff;initial.profiles[2].map[0]=26;
assert.deepEqual(await link.save(initial),initial);
const bad=structuredClone(initial);
bad.effects.macros[5].steps[0].hold=0;assert(!validate(bad));
assert.equal(estimatedCurrent({...initial.effects,count:18,rgbMode:1,color:[255,255,255],brightness:64}),100);
stored=defaults();extended=false;
const legacy=await link.read();assert.equal(legacy.schema,1);assert(!legacy.effects);
assert.deepEqual(await link.save(legacy),legacy);
await assert.rejects(link.save(initial));extended=true;
// OLED canvas: paged round-trip, capability gating and the commit marker.
canvasCap=true;stored=defaults();
await link.read(); /* re-probe: the legacy block above left extended=false */
const art=defaults();art.canvas=Array(1024).fill(0);
art.canvas[0]=0xff;art.canvas[511]=0xaa;art.canvas[1023]=0x55;
art.oled={layout:2,flags:0x15,height:1};
art.keyPos[3]=[50,20];art.keyPos[17]=[120,60];
art.keyR[0]=1;art.keyR[17]=3;
art.oledPos[9]=30;
assert.deepEqual(await link.save(art,true),art);
assert.deepEqual(await link.readCanvas(),art.canvas);
assert.deepEqual(await link.save(art),art); /* unchanged canvas skips op 9 */
canvasCap=false;stored=defaults();
const oldLink=new Link(fake);
await assert.rejects(oldLink.readCanvas(),/v1\.3\.0/);
await assert.rejects(oldLink.save(art,true),/v1\.3\.0/);
canvasCap=true;
const live=new Uint8Array(64);live.set([72,76,1,2]);live[8]=8;live[34]=3;
assert.equal(liveReport(new DataView(live.buffer)).pressed,8);
console.log('WebHID schema, transactions, round-trip and live report passed');
const {networkBytes,slotStats}=await import('../web-configurator/model.mjs');
const factory=networkBytes('b74632da',40,2);
assert.deepEqual([...factory],[183,70,50,218,40,2]);
for(const args of [['0000000G',40,1],['00000000',81,2],['12345678',1,1],['11111111',40,5]])
  assert.throws(()=>networkBytes(...args));
await link.command(33,0,null,0,0,factory);
assert.deepEqual([...reply.slice(10,14)],[50,218,40,2]);
const status=new DataView(new ArrayBuffer(64));
[82,83,1,4].forEach((b,i)=>status.setUint8(i,b));
status.setUint8(19,1);status.setUint32(24,314,true);
assert.deepEqual(slotStats(status)[1],[2,'在线',0,314,0,0]);
assert.equal(slotStats(status)[0][1],'离线');
// Receiver tunnel semantics: MATCH_READ reports role 2, ops 1-7 relay to the pad.
let tunnelFail=false;
const rx={
  async sendFeatureReport(id,q) {
    await fake.sendFeatureReport(id,q);
    if(q[3]===32){reply[7]=2;reply[63]=13;reply.set([0xb7,0x46,0x32,0xda],8);reply[12]=40;reply[13]=2;}
    if(q[3]>=1 && q[3]<=13 && tunnelFail) reply[6]=4;
  },
  async receiveFeatureReport(){return new DataView(reply.buffer);}
};
const rxLink=new Link(rx);
stored=defaults();
assert.deepEqual(await rxLink.read(),defaults());
assert.deepEqual(await rxLink.save(initial),initial);
tunnelFail=true;
await assert.rejects(rxLink.save(initial),/无线传输超时/);
tunnelFail=false;
console.log('Receiver tunnel read/save and r[6]=4 timeout error passed');
const {BleLink}=await import('../web-configurator/model.mjs');
// BLE config characteristic fake: same pad transaction semantics as the
// WebHID fake, replies served from readValue().
const bleChar={
  async writeValue(q){ await fake.sendFeatureReport(0,q); },
  async readValue(){ return reply; }
};
const bleListeners=[];
const bleLive={
  addEventListener(t,f){ bleListeners.push(f); },
  removeEventListener(t,f){ const i=bleListeners.indexOf(f); if(i>=0)bleListeners.splice(i,1); },
  async startNotifications(){}
};
const ble=new BleLink(bleChar,bleLive);
stored=defaults();
assert.deepEqual(await ble.read(),defaults());
assert.deepEqual(await ble.save(initial),initial);
// Live reassembly: 2×20B halves of the 40-byte wired report.
let liveState=null;
await ble.onLive(s=>{liveState=s;});
const fire=(tag,bytes)=>{
  const d=new Uint8Array(20);d[0]=tag;d.set(bytes,1);
  /* Real Web Bluetooth delivers event.target.value as a DataView. */
  bleListeners.forEach(f=>f({target:{value:new DataView(d.buffer)}}));
};
const content=new Uint8Array(38);
content.set([72,76,1,2]);content[8]=8;content[12]=0x99;content[13]=0x0f;
content[14]=3;content[15]=0x3c;content[16]=0x0f;content[17]=1;
fire(1,content.subarray(19));assert.equal(liveState,null); /* orphan second half dropped */
fire(0,content.subarray(0,19));assert.equal(liveState,null); /* first half cached */
fire(1,content.subarray(19));
assert.equal(liveState.pressed,8);assert.equal(liveState.mv,3993);assert.equal(liveState.source,3);
assert.equal(liveState.pinMv,3900);assert.equal(liveState.locked,true);assert.equal(liveState.profile,2);
fire(0,content.subarray(0,19));fire(0,content.subarray(0,19)); /* duplicate first half */
fire(1,content.subarray(19));assert.equal(liveState.pressed,8);
ble.detach();assert.equal(bleListeners.length,0);
console.log('BLE config read/save and live notify reassembly passed');
