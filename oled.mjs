/* SPDX-License-Identifier: MIT */
/* Pixel-exact JS mirror of the firmware renderer (hitbox-nrf52840/src/display.c).
   The live preview uses this same function, and tests/oled_parity.mjs compares
   it against golden vectors emitted by tests/oled_golden.c — any drift here
   breaks CI. Keep every constant byte-identical to display.c. */
export const OLED_CANVAS_BYTES = 1024;
const pixel = (f, x, y) => { f[((y >> 3) * 128) + x] |= 1 << (y & 7); };
const digits = [0x7b6f, 0x2c97, 0x73e7, 0x73cf, 0x5bc9, 0x79cf, 0x79ef, 0x7249, 0x7bef, 0x7bcf];
const letters = [
    0x2bed, 0x6bae, 0x3923, 0x6b6e, 0x79a7, 0x79a4, 0x396b, 0x5bed, 0x7497, 0x124e,
    0x5bad, 0x4927, 0x5fed, 0x5f6d, 0x2b6a, 0x6ba4, 0x2b7b, 0x6bad, 0x39ce, 0x7492,
    0x5b6f, 0x5b6a, 0x5bfd, 0x5aad, 0x5a92, 0x72a7];
function label(f, x, y, str) {
    for (const ch of str) {
        const c = ch.charCodeAt(0);
        const g = c >= 65 && c <= 90 ? letters[c - 65] :
                  c >= 48 && c <= 57 ? digits[c - 48] : c === 45 ? 0x1c0 : 0;
        for (let n = 0; n < 15; n++) if (g & (1 << (14 - n))) pixel(f, x + n % 3, y + (n / 3 | 0));
        x += 4;
    }
}
const key18 = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17];
const xy = [[3, 26], [15, 23], [27, 26], [35, 39], [55, 21], [71, 17], [87, 18], [103, 21],
            [55, 35], [71, 31], [87, 32], [103, 35], [17, 6], [32, 6], [47, 6], [62, 6], [77, 6], [92, 6]];
const key32 = [3, 1, 0, 2, 4, 5, 6, 7, 8, 9, 10, 11];
const xy32b = [[11, 9], [11, 21], [2, 21], [20, 21], [44, 9], [66, 9], [88, 9], [110, 9],
               [44, 21], [66, 21], [88, 21], [110, 21]];
/* Default key grid, classic HitBox arrangement: LS left of the direction
   row (LEFT/DOWN/RIGHT), UP below centre, 4x2 actions to the right,
   five small keys across the top edge. */
export const defaultKeyPos = [[11, 22],
             [24, 19], [38, 20], [51, 23], [59, 40],
             [79, 21], [91, 19], [104, 18], [116, 19], [79, 34], [92, 31], [104, 31], [117, 31],
             [72, 6], [83, 6], [94, 6], [105, 6], [116, 6]];
/* Per-key disc radii; the five function keys start smaller. */
export const defaultKeyR = [3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 2, 2, 2, 2, 2];
/* Draggable element positions for the default layout (64-row view):
   [modeX, socdX, dirX, profX, playerX, lockX, macroX, macroY, barX, barY]. */
export const defaultOPos = [3, 18, 44, 52, 63, 76, 0, 9, 4, 8];
function drawStrip(f, v, keyR) {
    for (let i = 0; i < 18; i++)
        circle(f, i * 7 + 3, 28, keyR[i], !!(v.keys & (1 << i)));
}
/* Midpoint circle: outline when idle, filled disk when pressed. */
function circle(f, cx, cy, r, fill) {
    let x = r, y = 0, err = 1 - r;
    while (x >= y) {
        if (fill) {
            for (let i = -x; i <= x; i++) { pixel(f, cx + i, cy + y); pixel(f, cx + i, cy - y); }
            for (let i = -y; i <= y; i++) { pixel(f, cx + i, cy + x); pixel(f, cx + i, cy - x); }
        } else {
            pixel(f, cx + x, cy + y); pixel(f, cx + y, cy + x); pixel(f, cx - y, cy + x);
            pixel(f, cx - x, cy + y); pixel(f, cx - x, cy - y); pixel(f, cx - y, cy - x);
            pixel(f, cx + y, cy - x); pixel(f, cx + x, cy - y);
        }
        y++;
        if (err < 0) err += 2 * y + 1;
        else { x--; err += 2 * (y - x) + 1; }
    }
}
function drawKeys(f, v, map, keys, keyR) {
    for (let i = 0; i < keys.length; i++)
        circle(f, map[i][0] + 4, map[i][1] + 3, keyR[keys[i]], !!(v.keys & (1 << keys[i])));
}
const iconUsb = [0x24, 0x24, 0xff, 0x6c, 0x6c, 0xff, 0x42, 0x42];
const iconBt = [0x08, 0x1c, 0x14, 0x7f, 0x14, 0x1c, 0x08, 0x00];
const icon2g = [0x10, 0x18, 0x14, 0xc9, 0x14, 0x18, 0x10, 0x00];
function icon(f, x, y, rows) {
    for (let r = 0; r < 8; r++) for (let c = 0; c < 8; c++)
        if (rows[r] & (1 << (7 - c))) pixel(f, x + c, y + r);
}
function modeIcon(f, x, y, v) {
    icon(f, x, y, v.wired ? iconUsb : v.transport === 2 ? iconBt : icon2g);
}
function bar(f, x, y, mv) {
    for (let i = 0; i < 24; i++) { pixel(f, x + i, y); pixel(f, x + i, y + 8); }
    for (let i = 0; i < 9; i++) { pixel(f, x, y + i); pixel(f, x + 23, y + i); }
    for (let i = 0; i < 4; i++) { pixel(f, x + 24, y + 2 + i); pixel(f, x + 25, y + 2 + i); }
    if (mv) {
        const pct = mv >= 4200 ? 100 : mv <= 3300 ? 0 : (mv - 3300) / 9 | 0;
        const fill = pct * 22 / 100 | 0;
        for (let i = 0; i < fill; i++) for (let j = 1; j < 8; j++) pixel(f, x + 1 + i, y + j);
        const val = (pct === 100 ? '1' : ' ') +
                    (pct >= 10 ? String(Math.floor(pct / 10) % 10) : ' ') + String(pct % 10);
        label(f, x + 30, y + 2, val);
    } else label(f, x + 30, y + 2, '--');
}
const socd = ['NEUTRAL', 'UP', 'LAST', 'FIRST'];
const dir = ['DPAD', 'LS', 'RS'];
/* Renders the monochrome framebuffer (1024 bytes, SSD1306 page layout).
   view: {keys,mv,player,socd,direction,macros,transport,wired,turbo,locked}
   oled: {layout,flags,height} — flags bits hide: 1 bar, 2 mode, 4 keys, 8 socd, 16 macro.
   canvas: Array(1024) of packed bytes.
   keyPos: 18 x [x,y] grid positions, defaults to defaultKeyPos.
   keyR: 18 disc radii (1-3), defaults to defaultKeyR.
   opos: 10 element positions, defaults to defaultOPos. */
export function renderFrame(out, view, oled, canvas, keyPos = defaultKeyPos,
                            keyR = defaultKeyR, opos = defaultOPos) {
    out.fill(0);
    for (let i = 0; i < 1024; i++) out[i] |= canvas[i];
    if (oled.layout === 3) return; /* pure custom art */
    const h32 = oled.height === 1;
    if (oled.layout === 1) {
        if (!(oled.flags & 4)) {
            if (h32) drawKeys(out, view, xy32b, key32, keyR);
            else drawKeys(out, view, xy, key18, keyR);
        }
        if (!(oled.flags & 1)) bar(out, h32 ? 2 : 0, h32 ? 0 : 49, view.mv);
        return;
    }
    if (oled.layout === 2) {
        const y0 = h32 ? 1 : 4;
        if (!(oled.flags & 2)) modeIcon(out, 8, y0, view);
        label(out, 20, y0 + 1, 'P' + (view.player ? String(view.player) : '-'));
        if (!(oled.flags & 1)) bar(out, 40, y0, view.mv);
        if (view.locked) label(out, 20, h32 ? 11 : 14, 'LOCK');
        else if (view.turbo) label(out, 20, h32 ? 11 : 14, 'TURBO');
        if (!(oled.flags & 8)) {
            label(out, 8, h32 ? 20 : 24, socd[view.socd]);
            label(out, 44, h32 ? 20 : 24, dir[view.direction]);
        }
        if (!(oled.flags & 16) && view.macros) {
            label(out, 8, h32 ? 26 : 34, 'MACRO');
            for (let i = 0; i < 6; i++) if (view.macros & (1 << i))
                label(out, 60 + 5 * i, h32 ? 26 : 34, String(i + 1));
        }
        return;
    }
    if (!(oled.flags & 2)) label(out, opos[0], 0, view.wired ? 'USB' : view.transport === 2 ? 'BT' : '2G');
    if (!(oled.flags & 8)) label(out, opos[1], 0, 'SOCD-' + 'NULF'[view.socd]);
    label(out, opos[2], 0, 'DLR'[view.direction]);
    label(out, opos[3], 0, String(view.active + 1).padStart(2, '0'));
    label(out, opos[4], 0, 'P' + (view.player ? String(view.player) : '-'));
    if (view.locked) label(out, opos[5], 0, 'LOCK');
    else if (view.turbo) label(out, opos[5], 0, 'TURBO');
    if (h32) {
        if (!(oled.flags & 1)) bar(out, 0, 9, view.mv);
        if (!(oled.flags & 16) && view.macros) {
            label(out, 52, 9, 'MACRO');
            for (let i = 0; i < 6; i++) if (view.macros & (1 << i))
                label(out, 76 + 5 * i, 9, String(i + 1));
        }
        if (!(oled.flags & 4)) drawStrip(out, view, keyR);
        return;
    }
    if (!(oled.flags & 16) && view.macros) {
        label(out, opos[6], opos[7], 'MACRO');
        for (let i = 0; i < 6; i++) if (view.macros & (1 << i))
            label(out, opos[6] + 36 + 5 * i, opos[7], String(i + 1));
    }
    if (!(oled.flags & 1)) bar(out, opos[8], opos[9], view.mv);
    if (!(oled.flags & 4)) drawKeys(out, view, keyPos, key18, keyR);
}
