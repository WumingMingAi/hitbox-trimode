/* SPDX-License-Identifier: MIT */
/* OLED pixel editor: draws custom art into config.canvas (the packed 1024-byte
   framebuffer), drags the key discs to custom grid positions and previews the
   exact firmware rendering via oled.mjs, which CI parity-tests against
   tests/oled_golden.c. */
import {renderFrame, defaultKeyPos, defaultKeyR, defaultOPos} from './oled.mjs';
import {actions} from './model.mjs';

const by = id => document.getElementById(id);
/* Element checkboxes: bit set = hidden (inverted on purpose — a zero flags
   byte from an older page keeps every element visible). */
const FLAGS = [['oled-bar', 1], ['oled-mode', 2], ['oled-keys', 4], ['oled-socd', 8], ['oled-macro', 16]];
const TOOL_HINTS = {pen: '画笔：左键拖动绘制', eraser: '橡皮：左键拖动擦除', line: '直线：按住从起点拖到终点',
                    rect: '矩形：按住拖出边框', fill: '填充：点击闭合区域'};
const ON = [24, 92, 67], OFF = [252, 253, 248]; /* --green on the panel background */

export function oledEditor(getConfig, mark, link) {
    const canvas = by('oled-canvas'), ctx = canvas.getContext('2d');
    const image = ctx.createImageData(128, 64);
    const frame = new Uint8Array(1024);
    let tool = 'pen', dragging = false, anchor = null, last = null, snapshot = null;
    let dirty = false, lastView = null;
    let dragKey = null, dragElem = null, selected = -1;

    const ensure = () => {
        const c = getConfig();
        if (!c.canvas) c.canvas = Array(1024).fill(0);
        return c.canvas;
    };
    const setPx = (x, y, on) => {
        const b = ensure(), i = (y >> 3) * 128 + x;
        b[i] = on ? b[i] | (1 << (y & 7)) : b[i] & ~(1 << (y & 7));
    };
    const getPx = (x, y) => (ensure()[(y >> 3) * 128 + x] >> (y & 7)) & 1;
    function stroke(x0, y0, x1, y1, on) { /* Bresenham */
        let dx = Math.abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
        let dy = -Math.abs(y1 - y0), sy = y0 < y1 ? 1 : -1, err = dx + dy;
        for (;;) {
            setPx(x0, y0, on);
            if (x0 === x1 && y0 === y1) break;
            const e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }
    function rect(x0, y0, x1, y1, on) {
        for (let x = Math.min(x0, x1); x <= Math.max(x0, x1); x++) { setPx(x, y0, on); setPx(x, y1, on); }
        for (let y = Math.min(y0, y1); y <= Math.max(y0, y1); y++) { setPx(x0, y, on); setPx(x1, y, on); }
    }
    function fill(x, y, on) {
        const from = getPx(x, y);
        if (from === (on ? 1 : 0)) return;
        const seen = new Uint8Array(8192), queue = [y * 128 + x];
        seen[y * 128 + x] = 1;
        while (queue.length) {
            const p = queue.pop(), px = p % 128, py = (p / 128) | 0;
            setPx(px, py, on);
            for (const [dx, dy] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
                const nx = px + dx, ny = py + dy;
                if (nx < 0 || nx >= 128 || ny < 0 || ny >= 64 || seen[ny * 128 + nx]) continue;
                if (getPx(nx, ny) === from) { seen[ny * 128 + nx] = 1; queue.push(ny * 128 + nx); }
            }
        }
    }
    function apply(t, x0, y0, x1, y1) {
        const on = t === 'eraser' ? 0 : 1;
        if (t === 'rect') rect(x0, y0, x1, y1, on);
        else if (t === 'fill') fill(x1, y1, on);
        else stroke(x0, y0, x1, y1, on);
    }
    const keyPos = () => {
        const c = getConfig();
        if (!c.keyPos) c.keyPos = defaultKeyPos.map(p => [...p]);
        return c.keyPos;
    };
    const keyR = () => {
        const c = getConfig();
        if (!c.keyR) c.keyR = [...defaultKeyR];
        return c.keyR;
    };
    const opos = () => {
        const c = getConfig();
        if (!c.oledPos) c.oledPos = [...defaultOPos];
        return c.oledPos;
    };
    function redraw() {
        renderFrame(frame, lastView || {keys: 0, mv: 0, active: 0, player: 0, socd: 0, direction: 0,
            macros: 0, transport: 0, wired: false, turbo: false, locked: false},
            getConfig().oled, ensure(), keyPos(), keyR(), opos());
        for (let y = 0; y < 64; y++) for (let x = 0; x < 128; x++) {
            const on = (frame[(y >> 3) * 128 + x] >> (y & 7)) & 1, o = (y * 128 + x) * 4;
            image.data[o] = on ? ON[0] : OFF[0];
            image.data[o + 1] = on ? ON[1] : OFF[1];
            image.data[o + 2] = on ? ON[2] : OFF[2];
            image.data[o + 3] = 255;
        }
        ctx.putImageData(image, 0, 0);
        if (getConfig().oled?.height) { /* 32-row cutoff marker */
            ctx.fillStyle = '#d64545';
            ctx.fillRect(0, 32, 128, 1);
        }
    }
    function sync() {
        const o = getConfig().oled;
        by('oled-layout').value = String(o.layout);
        by('oled-height').value = String(o.height);
        for (const [id, bit] of FLAGS) by(id).checked = !(o.flags & bit);
        for (const [id] of FLAGS) by(id).disabled = o.layout === 3;
        by('oled-tool-hint').textContent = TOOL_HINTS[tool] || '';
        for (const t of ['pen', 'eraser', 'line', 'rect', 'fill'])
            by('oled-' + t).setAttribute('aria-pressed', String(t === tool));
        syncKeyMap();
        redraw();
    }
    const pos = e => {
        const r = canvas.getBoundingClientRect();
        return [Math.max(0, Math.min(127, Math.floor((e.clientX - r.left) / r.width * 128))),
                Math.max(0, Math.min(63, Math.floor((e.clientY - r.top) / r.height * 64)))];
    };
    /* Grab a key disc to drag it (default layout, 64 rows, keys visible). */
    function keyAt(x, y) {
        const o = getConfig().oled;
        if (o.layout !== 0 || o.height === 1 || (o.flags & 4)) return -1;
        for (let i = 0; i < 18; i++) {
            const p = keyPos()[i];
            if (Math.abs(x - (p[0] + 4)) <= 6 && Math.abs(y - (p[1] + 3)) <= 6) return i;
        }
        return -1;
    }
    /* Grab a draggable element: 0 mode, 1 socd, 2 dir, 3 prof, 4 player,
       5 lock, 6 macro, 7 bar (default layout, 64 rows, element visible). */
    function elementAt(x, y) {
        const o = getConfig().oled, p = opos();
        if (o.layout !== 0 || o.height === 1) return -1;
        const hits = [
            [p[0], 0, 12, 5, 0, !(o.flags & 2)],
            [p[1], 0, 24, 5, 1, !(o.flags & 8)],
            [p[2], 0, 4, 5, 2, true],
            [p[3], 0, 8, 5, 3, true],
            [p[4], 0, 8, 5, 4, true],
            [p[5], 0, 16, 5, 5, true],
            [p[6], p[7], 20, 5, 6, !(o.flags & 16) && !!lastView?.macros],
            [p[8], p[9], 26, 9, 7, !(o.flags & 1)]
        ];
        for (const [hx, hy, w, h, e, visible] of hits) {
            if (visible && x >= hx - 2 && x <= hx + w + 2 && y >= hy - 2 && y <= hy + h + 2) return e;
        }
        return -1;
    }
    canvas.addEventListener('pointerdown', e => {
        if (e.button === 2) { tool = 'eraser'; }
        const [x, y] = pos(e);
        const key = keyAt(x, y);
        if (key >= 0) {
            dragKey = key; selected = key;
            dragging = false; snapshot = null;
            syncKeyMap();
            canvas.setPointerCapture(e.pointerId);
            return;
        }
        const elem = elementAt(x, y);
        if (elem >= 0) {
            dragElem = elem;
            dragging = false; snapshot = null;
            canvas.setPointerCapture(e.pointerId);
            return;
        }
        selected = -1; syncKeyMap();
        dragging = true; anchor = [x, y]; last = [x, y];
        snapshot = ensure().slice();
        apply(tool, x, y, x, y);
        canvas.setPointerCapture(e.pointerId);
        sync();
    });
    canvas.addEventListener('pointermove', e => {
        const [x, y] = pos(e);
        if (dragKey !== null) {
            keyPos()[dragKey] = [Math.max(0, Math.min(127, x - 4)),
                                Math.max(0, Math.min(63, y - 3))];
            redraw();
            return;
        }
        if (dragElem !== null) {
            const p = opos();
            if (dragElem <= 5) p[dragElem] = Math.max(0, Math.min(127, x));
            else if (dragElem === 6) { p[6] = Math.max(0, Math.min(127, x)); p[7] = Math.max(0, Math.min(58, y)); }
            else { p[8] = Math.max(0, Math.min(127, x)); p[9] = Math.max(0, Math.min(55, y)); }
            redraw();
            return;
        }
        if (!dragging) return;
        if (tool === 'pen' || tool === 'eraser') {
            stroke(last[0], last[1], x, y, tool === 'eraser' ? 0 : 1);
            last = [x, y];
        } else {
            for (let i = 0; i < 1024; i++) ensure()[i] = snapshot[i];
            apply(tool, anchor[0], anchor[1], x, y);
        }
        redraw();
    });
    canvas.addEventListener('pointerup', () => {
        if (dragKey !== null) { dragKey = null; dirty = true; mark(); return; }
        if (dragElem !== null) { dragElem = null; dirty = true; mark(); return; }
        if (!dragging) return;
        dragging = false; snapshot = null;
        dirty = true; mark();
    });
    canvas.addEventListener('contextmenu', e => e.preventDefault());
    /* The selected key's action mapping mirrors the top-panel dropdown. */
    const mapSel = by('oled-key-map');
    actions.forEach((name, i) => mapSel.add(new Option(name, i)));
    function syncKeyMap() {
        const c = getConfig();
        if (selected < 0 || c.oled.layout !== 0) { mapSel.hidden = true; return; }
        mapSel.hidden = false;
        by('oled-key-name').textContent = '按键 ' + (selected + 1) + ' 映射';
        mapSel.value = String(c.profiles[c.active].map[selected]);
    }
    mapSel.onchange = () => {
        if (selected < 0) return;
        const c = getConfig();
        c.profiles[c.active].map[selected] = +mapSel.value;
        mark(); syncKeyMap();
    };
    by('oled-layout').onchange = e => { getConfig().oled.layout = +e.target.value; mark(); sync(); };
    by('oled-height').onchange = e => { getConfig().oled.height = +e.target.value; mark(); sync(); };
    for (const [id, bit] of FLAGS) by(id).onchange = e => {
        const o = getConfig().oled;
        o.flags = e.target.checked ? o.flags & ~bit : o.flags | bit; /* bit=1 hides */
        mark(); sync();
    };
    for (const t of ['pen', 'eraser', 'line', 'rect', 'fill']) by('oled-' + t).onclick = () => { tool = t; sync(); };
    by('oled-clear').onclick = () => { ensure().fill(0); dirty = true; mark(); sync(); };
    async function load() {
        const c = getConfig();
        if (!c.canvas && link?.canvas) {
            try { c.canvas = await link.readCanvas(); } catch { c.canvas = Array(1024).fill(0); }
        }
    }
    return {
        render() { sync(); },
        async refresh() { await load(); sync(); },
        preview(v) { lastView = v; if (!dragging) redraw(); },
        canvasDirty: () => dirty,
        clearDirty() { dirty = false; }
    };
}
