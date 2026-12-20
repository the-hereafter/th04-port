import {installRuntimeFonts} from './runtime-fonts.mjs';

export function cellWidth(cp) {
    return cp < 128 || (cp >= 0xff61 && cp <= 0xff9f) ? 8 : 16;
}

// Match RasterTextRgba on Windows. Keep Latin, full-width alphanumerics
// and kana in the same face in every language, including mixed song titles.
function useChineseFace(cp) {
    if (cp < 128 || (cp >= 0x3040 && cp <= 0x30ff) || (cp >= 0xff61 && cp <= 0xff9f))
        return false;
    if ((cp >= 0x00c0 && cp <= 0x024f && cp !== 0x00d7 && cp !== 0x00f7) ||
        (cp >= 0xff10 && cp <= 0xff19) || (cp >= 0xff21 && cp <= 0xff3a) ||
        (cp >= 0xff41 && cp <= 0xff5a))
        return false;
    return true;
}

// Same cell origin and coverage threshold as TH02 native-solo.
export async function fontCells(fonts = new Map()) {
    await installRuntimeFonts(fonts);
    const surface = document.createElement('canvas');
    surface.width = surface.height = 16;
    const ctx = surface.getContext('2d', {willReadFrequently:true});
    ctx.textBaseline = 'alphabetic';
    ctx.fillStyle = '#fff';
    const chineseFace = fonts.has('/unifont.otf') ? '"Eagler Unicode"' : 'Unifont, SimSun, monospace';
    const japaneseFace = fonts.has('/msgothic.ttc') ? '"MS Gothic", "Eagler Unicode"' : '"MS Gothic", "Eagler Unicode", Unifont, monospace';
    const masks = new Map();
    function glyph(cp, chinese, size=16) {
        const unicode = chinese && useChineseFace(cp);
        const key = cp + (unicode ? 0x110000 : 0) + size * 0x220000;
        if (masks.has(key)) return masks.get(key);
        ctx.clearRect(0, 0, 16, 16);
        ctx.font = size + 'px ' + (unicode ? chineseFace : japaneseFace);
        ctx.fillText(String.fromCodePoint(cp), 0, size-2+(16-size)/2);
        const rgba = ctx.getImageData(0, 0, 16, 16).data;
        const mask = new Uint8Array(256);
        for (let i = 0; i < 256; ++i) mask[i] = rgba[4*i+3] >= 96;
        masks.set(key, mask);
        return mask;
    }

    // ImGui uses top-down UVs, game textures use bottom-up rows.
    function raster(pixels, text, width, chinese, ui, size=16) {
        pixels.fill(0x00ffffff);
        let x = 0;
        for (const char of text) {
            const cp = char.codePointAt(0);
            const mask = glyph(cp, chinese, size);
            const advance = cellWidth(cp)*size/16;
            const cols = Math.min(advance, width - x);
            for (let y = 0; y < 16; ++y) {
                const row = (ui ? y : 15-y) * width + x;
                for (let col = 0; col < cols; ++col)
                    if (mask[y*16+col]) pixels[row+col] = 0xffffffff;
            }
            x += advance;
        }
    }
    return {glyph, raster};
}
