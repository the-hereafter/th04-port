import assert from 'node:assert/strict';
import test from 'node:test';
import {fontCells} from '../web/font-cells.mjs';

test('mixed labels select a face for each cell and cache by face and size', async t => {
    const calls = [];
    const ctx = {
        clearRect() {},
        fillText(char) { calls.push([char, this.font]); },
        getImageData() { return {data: new Uint8Array(16 * 16 * 4)}; },
    };
    globalThis.window = {};
    globalThis.document = {createElement: () => ({getContext: () => ctx})};
    t.after(() => { delete globalThis.window; delete globalThis.document; });

    const {glyph, raster} = await fontCells();
    for (const size of [12, 16]) {
        const width = 8 * size;
        raster(new Uint32Array(width * 16), '幻Bombレ夢Ａｶé', width, true, false, size);
        const fonts = new Map(calls.splice(0));
        for (const c of '幻夢') assert.match(fonts.get(c), /SimSun/);
        for (const c of 'BombレＡｶé') assert.match(fonts.get(c), /MS Gothic/);
        const mask = (c, chinese) => glyph(c.codePointAt(0), chinese, size);
        assert.equal(mask('B', true), mask('B', false));
        assert.equal(mask('レ', true), mask('レ', false));
        assert.notEqual(mask('幻', true), mask('幻', false));
        assert.match(calls.pop()[1], /MS Gothic/);
        assert.equal(calls.length, 0);
    }
});
