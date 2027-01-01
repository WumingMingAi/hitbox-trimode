/* SPDX-License-Identifier: MIT */
/* Renders the golden scenes from tests/oled_golden.c with the web renderer
   and demands byte-exact parity with the firmware framebuffers. */
import {renderFrame} from '../web-configurator/oled.mjs';
import assert from 'node:assert/strict';

let input = '';
process.stdin.setEncoding('utf8');
process.stdin.on('data', chunk => { input += chunk; });
process.stdin.on('end', () => {
    const scenes = JSON.parse(input);
    for (const s of scenes) {
        const out = new Uint8Array(1024);
        const canvas = Array.from(Buffer.from(s.canvas, 'hex'));
        renderFrame(out, s.view, s.oled, canvas, s.pos, s.r, s.opos);
        const hex = Buffer.from(out).toString('hex');
        assert.equal(hex, s.frame, `scene ${s.name}: web preview diverges from firmware`);
    }
    console.log(`OLED pixel parity passed (${scenes.length} scenes)`);
});
