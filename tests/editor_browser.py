"""Exercise the shipped configurator with a 64-byte WebHID fixture in Chromium."""
import re
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from shutil import which
from threading import Thread

from playwright.sync_api import expect, sync_playwright


class QuietServer(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


root = Path(__file__).resolve().parents[1] / 'web-configurator'
with ThreadingHTTPServer(('127.0.0.1', 0), partial(QuietServer, directory=root)) as server, sync_playwright() as pw:
    Thread(target=server.serve_forever, daemon=True).start()
    chrome = pw.chromium.launch(executable_path=which('google-chrome') or which('chromium'))
    page = chrome.new_page(viewport={'width': 1000, 'height': 800})
    errors = []
    page.on('pageerror', lambda exc: errors.append(str(exc)))
    page.goto(f'http://127.0.0.1:{server.server_port}/')
    page.evaluate("""async () => {
        const { defaults } = await import('./model.mjs');
        const { encodeRecord } = await import('./effects.mjs');
        const cfg = defaults();
        const rows = cfg.profiles.map(p => [p.socd, p.output, p.debounce, ...p.map]);
        const fx = Array.from({length:7}, (_,i) => encodeRecord(cfg.effects,i));
        class Board extends EventTarget {
            rules=[0,0,0];net=[183,70,50,218,40,1];
            oled=[0,0,0];canvas=Array(1024).fill(0);
            keyPos=[[2,39],[11,33],[20,33],[29,33],[20,45],[46,33],[67,33],[88,33],[109,33],[46,45],[67,45],[88,45],[109,45],[58,55],[72,55],[86,55],[100,55],[114,55]];
            keyR=Array.from({length:18},(_,i)=>i>=13?2:3);
            oledPos=[0,16,44,52,64,76,0,9,0,20];
            rows=rows;
            productId=3;
            role=1;tunnelFail=false;
            async open(){ this.opened=true; }
            async close(){ this.opened=false; }
            dispatchLive(stable) {
                const v=new DataView(new ArrayBuffer(64));
                v.setUint8(0,72);v.setUint8(1,76);v.setUint8(2,1);
                v.setUint32(8,stable,true);
                const e=new Event('inputreport');e.device=this;e.reportId=0;e.data=v;
                this.dispatchEvent(e);
            }
            async sendFeatureReport(id,q) {
                if (id || q.length!==64) throw Error('report size');
                const op=q[3], n=q[7];
                this.r=new Uint8Array(64); this.r.set(q.slice(0,8));
                if (op===32) { this.r.set([this.role,...this.net],7);this.r[63]=13; return; }
                if (op===1) {this.r.set(rows[n],10);this.r[31]=12;this.r.set([13,...this.rules],32);this.r[36]=13;this.r.set(this.oled,37);}
                if (op===2) this.draft=[structuredClone(rows),structuredClone(fx)];
                if (op===3) this.draft[0][n]=[...q.slice(10,31)];
                if (op===6) this.r.set(fx[n],10);
                if (op===7) this.draft[1][n]=[...q.slice(10,n?61:28)];
                if (op===8) this.r.set(this.canvas.slice(n*54,n*54+54),10);
                if (op===9) {const len=n===18?52:54;this.canvas.splice(n*54,len,...q.slice(10,10+len));}
                if (op===10) {this.r.set(this.keyPos.flat(),10);this.r.set(this.keyR,46);}
                if (op===11) {this.keyPos=Array.from({length:18},(_,i)=>[q[10+2*i],q[11+2*i]]);
                    this.keyR=[...q.slice(46,64)];}
                if (op===12) this.r.set(this.oledPos,10);
                if (op===13) this.oledPos=[...q.slice(10,20)];
                if(op===33)this.net=[...q.slice(8,14)];
                if(op===35){this.r.set([66,2+n*40,n?39:40],8);this.r.fill(90,11,11+(n?39:40));}
                if(op===36)this.r[8]=q[8]?1:2;
                if(op===37 && String.fromCharCode(...q.slice(8,16))!=="UF2!5284")this.r[6]=2;
                if (op===4) {this.rules=[...q.slice(33,36)];if(q[36]===14)this.oled=[q[37],q[38],q[39]];
                    rows.splice(0,4,...this.draft[0]);fx.splice(0,7,...this.draft[1]); }
                if (this.tunnelFail && op>=1 && op<=13) this.r[6]=4;
            }
            async receiveFeatureReport(){ return new DataView(this.r.buffer); }
        }
        const hid=new EventTarget(), board=new Board();
        window.__board=board;
        hid.requestDevice=async()=>[board];
        Object.defineProperty(navigator,'hid',{value:hid,configurable:true});
    }""")
    page.locator('#connect').click()
    expect(page.locator('#status')).to_contain_text('已读取')
    page.locator('#eager').check()
    page.locator('#locked').check()
    page.locator('#neutral').check()
    page.locator('#scan').click()
    expect(page.locator('#spectrum')).to_contain_text('2480 MHz -90 dBm')
    page.locator('#adopt').click()
    expect(page.locator('#channel')).to_have_value('66')
    page.locator('#pair').click()
    expect(page.locator('#status')).to_contain_text('配对成功')
    page.locator('#dfu').click()
    expect(page.locator('#status')).to_contain_text('已请求重启')
    page.locator('#mapping').select_option('26')
    page.locator('#accessory').select_option(index=3)
    page.locator('#led-map select').nth(4).select_option('3')
    page.locator('#rgbMode').select_option(index=1)
    page.locator('#count').fill('18')
    page.locator('#hz').fill('30')
    page.locator('#allow label').filter(has_text='LT').click()
    page.locator('#macro-index').select_option('5')
    page.locator('#macro-mode').select_option(index=2)
    page.locator('#add-step').click()
    page.locator('#steps').get_by_role('checkbox', name='RT', exact=True).check()
    page.locator('#steps input[type=number]').first.fill('321')
    page.locator('#save-fx').click()
    expect(page.locator('#status')).to_contain_text('已写入')
    # OLED editor: layout/flags/height and a drawn pixel survive the save.
    expect(page.locator('#oled-editor')).to_be_visible()
    page.locator('#oled-layout').select_option('2')
    page.locator('#oled-bar').uncheck()
    page.locator('#oled-height').select_option('1')
    page.locator('#oled-canvas').scroll_into_view_if_needed()
    box = page.locator('#oled-canvas').bounding_box()
    page.mouse.move(box['x'] + 6, box['y'] + 6)
    page.mouse.down()
    page.mouse.move(box['x'] + 22, box['y'] + 22, steps=4)
    page.mouse.up()
    page.locator('#save-fx').click()
    expect(page.locator('#status')).to_contain_text('已写入')
    assert page.evaluate("() => (window.__board.canvas[1] >> 1) & 1") == 1
    # Drag key 5 to a custom position and remap it via the editor dropdown.
    page.locator('#oled-layout').select_option('0')
    page.locator('#oled-height').select_option('0')
    page.locator('#oled-canvas').scroll_into_view_if_needed()
    box = page.locator('#oled-canvas').bounding_box()
    page.mouse.move(box['x'] + 50 * 4, box['y'] + 36 * 4)  # key 5 (X) disc centre
    page.mouse.down()
    page.mouse.move(box['x'] + 60 * 4, box['y'] + 45 * 4, steps=3)
    page.mouse.up()
    expect(page.locator('#oled-key-map')).to_be_visible()
    expect(page.locator('#oled-key-name')).to_contain_text('按键 6')
    page.locator('#oled-key-map').select_option('25')
    page.locator('#save-fx').click()
    expect(page.locator('#status')).to_contain_text('已写入')
    assert page.evaluate("() => window.__board.keyPos[5][0]") == 56
    assert page.evaluate("() => window.__board.rows[0][3 + 5]") == 25
    page.locator('#connect').click()
    page.locator('#connect').click()
    expect(page.locator('#status')).to_contain_text('已读取')
    expect(page.locator('#steps input[type=number]').first).to_have_value('321')
    expect(page.locator('#steps').get_by_role('checkbox',name='RT',exact=True)).to_be_checked()
    expect(page.locator('#led-map select').nth(4)).to_have_value('3')
    expect(page.locator('#locked')).to_be_checked()
    expect(page.locator('#eager')).to_be_checked()
    expect(page.locator('#count')).to_have_value('18')
    expect(page.locator('#hz')).to_have_value('30')
    expect(page.locator('#mapping')).to_have_value('26')
    expect(page.locator('#oled-layout')).to_have_value('0')
    expect(page.locator('#oled-height')).to_have_value('0')
    expect(page.locator('#oled-bar')).not_to_be_checked()
    assert page.evaluate("() => (window.__board.canvas[1] >> 1) & 1") == 1
    page.locator('#accessory').select_option(index=2)
    expect(page.locator('#address')).to_be_visible()
    expect(page.locator('#led-map')).not_to_be_visible()
    page.locator('#steps button').first.click()
    expect(page.locator('#steps .step')).to_have_count(0)
    # Receiver (role 2): config over the 2.4G tunnel plus the 'H','L' live mirror.
    page.evaluate("async () => { window.__board.role=2; window.__board.productId=4; }")
    page.locator('#connect').click()  # disconnect pad
    page.locator('#connect').click()  # reconnect as receiver
    expect(page.locator('#role')).to_have_text('PC 迷你接收器')
    expect(page.locator('#status')).to_contain_text('已通过接收器读取本体配置')
    page.locator('#mapping').select_option('12')
    page.locator('#save').click()
    expect(page.locator('#status')).to_contain_text('已写入')
    page.evaluate("async () => { window.__board.dispatchLive(1<<5); }")
    expect(page.locator('#pad button').nth(5)).to_have_class(re.compile(r'\bheld\b'))
    expect(page.locator('#stats')).to_be_visible()
    expect(page.locator('#teststate')).to_contain_text('实时测试')
    page.evaluate("async () => { window.__board.tunnelFail=true; }")
    page.locator('#save').click()
    expect(page.locator('#status')).to_contain_text('无线传输超时')
    page.evaluate("async () => { window.__board.tunnelFail=false; }")
    assert not errors, errors
    chrome.close()
    server.shutdown()
    print('Browser editor, HID commit/readback, reconnect and shared-pin controls passed')
