import {defaultEffects,validEffects,encodeRecord,decodeRecord} from './effects.mjs';
import {defaultKeyPos, defaultKeyR, defaultOPos} from './oled.mjs';
export const pins = ['P0.06','P0.08','P0.17','P0.20','P0.22','P0.24','P1.00','P0.11','P1.04','P1.06','P0.09','P0.10','P1.11','P1.13','P1.15','P0.02','P0.29','P0.31'];
export const actions = ['↑','↓','←','→','Start','Back','LS 点击','RS 点击','LB','RB','Guide','AUX','A','B','X','Y','LT','RT','禁用','下一配置','Turbo',...Array.from({length:6},(_,i)=>'宏 '+(i+1))];
/* Classic HitBox default: LS beside the directions (up below the L/D/R row),
   the 4x2 action cluster, then START/BACK/HOME/RS/FN at the top right. */
const layout = [6,2,1,3,0,14,15,9,8,12,13,17,16,4,5,10,7,11];
export function defaults() {
  return {schema:2,effects:defaultEffects(),active:0,divider:0,profiles:Array.from({length:4},()=>({socd:0,output:0,debounce:2,map:[...layout]})),oled:{layout:0,flags:0,height:0},keyPos:defaultKeyPos.map(p=>[...p]),keyR:[...defaultKeyR],oledPos:[...defaultOPos]};
}
const inRange = (x,min,max) => Number.isInteger(x) && x>=min && x<=max;
export function validate(c) {
  return (c?.schema===1 || (c?.schema===2 && validEffects(c.effects) && (!c.rules || (Array.isArray(c.rules) && c.rules.length===3 && c.rules.every(v=>v===0 || v===1))))) && inRange(c.active,0,3) && (c.divider===0 || inRange(c.divider,15,50)) &&
    Array.isArray(c.profiles) && c.profiles.length===4 && c.profiles.every(p =>
      p && inRange(p.socd,0,3) && inRange(p.output,0,2) && inRange(p.debounce,1,10) &&
      Array.isArray(p.map) && p.map.length===18 && p.map.every(a=>inRange(a,0,c.schema===2?26:19))) &&
    (!c.oled || (inRange(c.oled.layout,0,3) && inRange(c.oled.flags,0,31) && inRange(c.oled.height,0,1))) &&
    (!c.keyPos || (Array.isArray(c.keyPos) && c.keyPos.length===18 &&
      c.keyPos.every(p=>Array.isArray(p) && p.length===2 && inRange(p[0],0,127) && inRange(p[1],0,63)))) &&
    (!c.keyR || (Array.isArray(c.keyR) && c.keyR.length===18 &&
      c.keyR.every(r=>inRange(r,1,3)))) &&
    (!c.oledPos || (Array.isArray(c.oledPos) && c.oledPos.length===10 &&
      c.oledPos.slice(0,6).every(v=>inRange(v,0,127)) && inRange(c.oledPos[6],0,127) &&
      inRange(c.oledPos[7],0,58) && inRange(c.oledPos[8],0,127) && inRange(c.oledPos[9],0,55))) &&
    (!c.canvas || (Array.isArray(c.canvas) && c.canvas.length===1024 &&
      c.canvas.every(v=>Number.isInteger(v) && v>=0 && v<=255)));
}
function featureBytes(view) {
  let data=new Uint8Array(view.buffer,view.byteOffset,view.byteLength);
  if (data.length===65 && data[0]===0) data=data.subarray(1);
  if (data.length!==64) throw new Error('设备返回的报告长度异常');
  return data;
}
const delay = ms => new Promise(ok=>setTimeout(ok,ms));
/* One HX transaction engine shared by the WebHID and Web Bluetooth transports:
   token + 12 ms/2500 ms poll + read/save with write-back verification. */
export class HxLink {
  constructor() { this.token=crypto.getRandomValues(new Uint16Array(1))[0]; }
  async send(q) { throw new Error('传输未实现'); }
  async receive() { throw new Error('传输未实现'); }
  async command(op,slot=0,profile=null,active=0,divider=0,network=null,record=null,rules=null,oled=null) {
    const q=new Uint8Array(64), token=++this.token & 65535;
    q.set([72,88,1,op,token & 255,token >> 8,0,slot,active,divider]);
    if (network) q.set(network,8);
    if (record) q.set(record,10);
    if (rules) q.set([13,...rules],32);
    if (oled) q.set([14,oled.layout,oled.flags,oled.height],36);
    if (profile) q.set([profile.socd,profile.output,profile.debounce,...profile.map],10);
    await this.send(q);
    const until=performance.now()+2500;
    do {
      const r=await this.receive();
      if (q.subarray(0,6).every((v,i)=>v===r[i])) {
        if (r[6]) throw new Error(r[6]===3?'写入 Flash 失败，原设置仍有效':
          r[6]===4?'无线传输超时，请靠近接收器后重试':'固件拒绝了配置请求');
        return r;
      }
      await delay(12);
    } while (performance.now()<until);
    throw new Error('设备应答超时，请重新连接并读取配置');
  }
  async read() {
    const c=defaults();
    for (let i=0;i<4;i++) {
      const r=await this.command(1,i);
      if (!i) {this.extended=r[31]===12; this.rules=r[32]===13; this.canvas=r[36]===13;
        if(this.rules)c.rules=[...r.slice(33,36)];
        if(this.canvas)c.oled={layout:r[37],flags:r[38],height:r[39]};}
      c.active=r[8]; c.divider=r[9];
      c.profiles[i]={socd:r[10],output:r[11],debounce:r[12],map:Array.from(r.slice(13,31))};
    }
    if (this.extended) {
      for (let i=0;i<=6;i++) decodeRecord(c.effects,i,(await this.command(6,i)).subarray(10));
    } else { c.schema=1; delete c.effects; }
    if (this.canvas) {
      const p=await this.command(10,0);
      c.keyPos=Array.from({length:18},(_,i)=>[p[10+2*i],p[11+2*i]]);
      c.keyR=Array.from(p.slice(46,64));
      const o=await this.command(12,0);
      c.oledPos=Array.from(o.slice(10,20));
    }
    if (!validate(c)) throw new Error('设备配置格式异常');
    return c;
  }
  /* The 1024-byte canvas travels as 19 pages (HID_BYTES-10 bytes each, the
     last page carries only 52) through the same slot byte as the FX records. */
  async readCanvas() {
    if (!this.canvas) throw new Error('OLED 图案需要 v1.3.0 固件');
    const bytes=[];
    for (let p=0;p<19;p++) {
      const r=await this.command(8,p);
      bytes.push(...r.slice(10,10+(p===18?52:54)));
    }
    return bytes; /* plain Array(1024) of packed bytes */
  }
  async save(c,canvasChanged=false) {
    if (!validate(c)) throw new Error('配置内容无效');
    if (this.extended===undefined) await this.read();
    if (c.schema===2 && !this.extended) throw new Error('此配置需要 v1.2 固件');
    if (c.rules && !this.rules) throw new Error('赛事配置需要 v1.3 固件');
    if (canvasChanged && c.canvas && !this.canvas) throw new Error('OLED 图案需要 v1.3.0 固件');
    await this.command(2);
    try {
      for (let i=0;i<4;i++) await this.command(3,i,c.profiles[i]);
      if (c.schema===2) for (let i=0;i<=6;i++)
        await this.command(7,i,null,0,0,null,encodeRecord(c.effects,i));
      if (canvasChanged && c.canvas) for (let p=0;p<19;p++)
        await this.command(9,p,null,0,0,null,c.canvas.slice(p*54,p*54+54));
      if (c.keyPos && this.canvas)
        await this.command(11,0,null,0,0,null,[...c.keyPos.flat(),...c.keyR]); /* 18 x {x,y,r} */
      if (c.oledPos && this.canvas)
        await this.command(13,0,null,0,0,null,c.oledPos); /* 10 element positions */
      await this.command(4,0,null,c.active,c.divider,null,null,c.rules,c.oled);
    } catch(err) { try { await this.command(5); } catch {} throw err; }
    const saved=await this.read();
    if (JSON.stringify(c.profiles.map(p=>[p.socd,p.output,p.debounce,...p.map]))!==
        JSON.stringify(saved.profiles.map(p=>[p.socd,p.output,p.debounce,...p.map])) ||
        (c.rules && String(c.rules)!==String(saved.rules)) || c.active!==saved.active || c.divider!==saved.divider) throw new Error('写后回读不一致');
    if (c.schema===2 && Array.from({length:7},(_,i)=>i).some(i=>
        encodeRecord(c.effects,i).join()!==encodeRecord(saved.effects,i).join()))
      throw new Error('外设或宏写后回读不一致');
    if (c.oled && String([saved.oled.layout,saved.oled.flags,saved.oled.height])!==
        String([c.oled.layout,c.oled.flags,c.oled.height])) throw new Error('OLED 布局写后回读不一致');
    if (c.keyPos && this.canvas && (JSON.stringify(c.keyPos)!==JSON.stringify(saved.keyPos) ||
        String(c.keyR)!==String(saved.keyR)))
      throw new Error('按键位置写后回读不一致');
    if (c.oledPos && this.canvas && String(c.oledPos)!==String(saved.oledPos))
      throw new Error('OLED 部件位置写后回读不一致');
    if (canvasChanged && c.canvas) {
      const back=await this.readCanvas();
      if (c.canvas.join()!==back.join()) throw new Error('OLED 图案写后回读不一致');
    }
    if (c.canvas) saved.canvas=c.canvas;
    return saved;
  }
}
export class Link extends HxLink {
  constructor(device) { super(); this.device=device; }
  async send(q) { await this.device.sendFeatureReport(0,q); }
  async receive() { return featureBytes(await this.device.receiveFeatureReport(0)); }
}
/* Web Bluetooth transport for the pad's BLE config mode. The 0xffa2 live
   notifications arrive as two 20-byte halves of the wired 40-byte report. */
export class BleLink extends HxLink {
  constructor(cfgChar, liveChar) { super(); this.cfgChar=cfgChar; this.liveChar=liveChar; }
  async send(q) { await this.cfgChar.writeValue(q); }
  async receive() {
    const r=new Uint8Array(await this.cfgChar.readValue());
    if (r.length!==64) throw new Error('设备返回的报告长度异常');
    return r;
  }
  detach() { this.liveChar?.removeEventListener('characteristicvaluechanged',this.handler); }
  async onLive(cb) {
    const buf=new Uint8Array(38);
    let have0=false;
    this.handler=event=>{
      const d=new Uint8Array(event.target.value.buffer);
      if (d.length!==20 || d[0]>1) return;
      buf.set(d.subarray(1),d[0]*19);
      if (d[0]===0) { have0=true; return; }
      if (!have0) return; /* orphan second half: self-heals next tick */
      const view=new Uint8Array(64);
      view.set(buf.subarray(0,18)); /* 'H','L',1,active,raw,stable */
      view[32]=buf[12]; view[33]=buf[13]; /* mv */
      view[34]=buf[14]; /* source */
      view[35]=buf[15]; view[36]=buf[16]; /* pin_mv */
      view[39]=buf[17]; /* locked */
      cb(liveReport(new DataView(view.buffer)));
    };
    this.liveChar.addEventListener('characteristicvaluechanged',this.handler);
    await this.liveChar.startNotifications();
  }
}
export function liveReport(view) {
  if (view.byteLength!==64 || view.getUint8(0)!==72 || view.getUint8(1)!==76 || view.getUint8(2)!==1) return null;
  return {locked:!!view.getUint8(39),profile:view.getUint8(3),pressed:view.getUint32(8,true),mv:view.getUint16(32,true),
    source:view.getUint8(34),pinMv:view.getUint16(35,true)};
}

export function networkBytes(id,channel,slots) {
  if (!/^[a-f0-9]{8}$/i.test(id) || !inRange(channel,2,80) || !inRange(slots,1,4))
    throw new Error('请输入 8 位十六进制 ID、2–80 信道和 1–4 槽位。');
  return Uint8Array.from([...id.match(/../g).map(v=>parseInt(v,16)),channel,slots]);
}
export function slotStats(view) {
  if (view.byteLength!==64 || view.getUint8(0)!==82 || view.getUint8(1)!==83 ||
      view.getUint8(2)!==1 || !inRange(view.getUint8(3),1,4)) return null;
  return Array.from({length:view.getUint8(3)},(_,i)=>{
    const p=4+15*i;
    return [i+1,view.getUint8(p)?'在线':'离线',view.getUint32(p+1,true),view.getUint32(p+5,true),
      view.getUint32(p+9,true),view.getUint16(p+13,true)];
  });
}

export function scanPage(r,page) {
  const count=page?39:40;
  if(r[7]!==page || r[9]!==2+40*page || r[10]!==count || r[8]<2 || r[8]>80)
    throw Error('扫描结果不完整，请重试');
  return [...r.slice(11,11+count)].map(v=>-v);
}
