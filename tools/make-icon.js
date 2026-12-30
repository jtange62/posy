// Draws Posy's icon and writes it as PNGs and a Windows .ico into assets/.
// Run from the repository root:  node tools/make-icon.js
//
// The icon is a small flower (a posy) in the app's own colours: five teal
// petals round a coral centre, on the dark panel colour.
const fs = require("fs");
const path = require("path");
const zlib = require("zlib");

const PANEL = [0x1e, 0x21, 0x29], TEAL = [0x4f, 0xd1, 0xb5], CORAL = [0xff, 0x7a, 0x59];

// The drawing, in a 256 x 256 space. Each shape says how far inside it a point is (negative: outside).
const roundedSquare = (x, y) => {
    const half = 128, radius = 58;
    const dx = Math.max(Math.abs(x - 128) - (half - radius), 0), dy = Math.max(Math.abs(y - 128) - (half - radius), 0);
    return radius - Math.hypot(dx, dy);
};
const circle = (cx, cy, r) => (x, y) => r - Math.hypot(x - cx, y - cy);
const petals = [0, 1, 2, 3, 4].map((k) => {
    const angle = (-90 + 72 * k) * Math.PI / 180;
    return circle(128 + 52 * Math.cos(angle), 128 + 52 * Math.sin(angle), 41);
});
const layers = [
    [roundedSquare, PANEL],
    ...petals.map((petal) => [petal, TEAL]),
    [circle(128, 128, 35), PANEL],      // a dark ring sets the centre apart from the petals
    [circle(128, 128, 25), CORAL],
];

/** The icon at size x size, as RGBA bytes. Each pixel is the average of 6 x 6 samples. */
function render(size) {
    const pixels = Buffer.alloc(size * size * 4);
    const samples = 6, scale = 256 / size;
    for (let py = 0; py < size; ++py)
        for (let px = 0; px < size; ++px) {
            let r = 0, g = 0, b = 0, a = 0;
            for (let sy = 0; sy < samples; ++sy)
                for (let sx = 0; sx < samples; ++sx) {
                    const x = (px + (sx + 0.5) / samples) * scale, y = (py + (sy + 0.5) / samples) * scale;
                    if (roundedSquare(x, y) < 0) continue;             // outside the icon: transparent
                    let colour = PANEL;
                    for (const [shape, fill] of layers) if (shape(x, y) >= 0) colour = fill;
                    r += colour[0]; g += colour[1]; b += colour[2]; a += 1;
                }
            const at = (py * size + px) * 4;
            if (a > 0) { pixels[at] = Math.round(r / a); pixels[at + 1] = Math.round(g / a); pixels[at + 2] = Math.round(b / a); }
            pixels[at + 3] = Math.round(255 * a / (samples * samples));
        }
    return pixels;
}

const crcTable = Array.from({ length: 256 }, (_, n) => { let c = n; for (let k = 0; k < 8; ++k) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; return c >>> 0; });
const crc32 = (bytes) => { let c = 0xffffffff; for (const byte of bytes) c = crcTable[(c ^ byte) & 0xff] ^ (c >>> 8); return (c ^ 0xffffffff) >>> 0; };

function png(size, pixels) {
    const chunk = (type, data) => {
        const body = Buffer.concat([Buffer.from(type, "ascii"), data]);
        const head = Buffer.alloc(4); head.writeUInt32BE(data.length);
        const tail = Buffer.alloc(4); tail.writeUInt32BE(crc32(body));
        return Buffer.concat([head, body, tail]);
    };
    const header = Buffer.alloc(13);
    header.writeUInt32BE(size, 0); header.writeUInt32BE(size, 4);
    header[8] = 8; header[9] = 6;                                      // 8 bits a channel, RGBA
    const rows = Buffer.alloc(size * (size * 4 + 1));
    for (let y = 0; y < size; ++y) pixels.copy(rows, y * (size * 4 + 1) + 1, y * size * 4, (y + 1) * size * 4);
    return Buffer.concat([Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]), chunk("IHDR", header),
                          chunk("IDAT", zlib.deflateSync(rows, { level: 9 })), chunk("IEND", Buffer.alloc(0))]);
}

/** One picture of an .ico in the old bitmap form, which every version of Windows reads at small sizes. */
function icoBitmap(size, pixels) {
    const maskRow = Math.ceil(size / 32) * 4;
    const out = Buffer.alloc(40 + size * size * 4 + size * maskRow);
    out.writeUInt32LE(40, 0); out.writeInt32LE(size, 4); out.writeInt32LE(size * 2, 8);   // the height counts the mask too
    out.writeUInt16LE(1, 12); out.writeUInt16LE(32, 14);
    out.writeUInt32LE(size * size * 4 + size * maskRow, 20);
    for (let y = 0; y < size; ++y)                                     // bottom row first, as BGRA
        for (let x = 0; x < size; ++x) {
            const from = ((size - 1 - y) * size + x) * 4, to = 40 + (y * size + x) * 4;
            out[to] = pixels[from + 2]; out[to + 1] = pixels[from + 1]; out[to + 2] = pixels[from]; out[to + 3] = pixels[from + 3];
        }
    return out;                                                        // the mask stays zero: the alpha channel says it all
}

function ico(sizes) {
    const pictures = sizes.map((size) => (size >= 256 ? png(size, render(size)) : icoBitmap(size, render(size))));
    const header = Buffer.alloc(6 + 16 * sizes.length);
    header.writeUInt16LE(1, 2); header.writeUInt16LE(sizes.length, 4);
    let offset = header.length;
    sizes.forEach((size, i) => {
        const at = 6 + 16 * i;
        header[at] = size % 256; header[at + 1] = size % 256;          // 0 stands for 256
        header.writeUInt16LE(1, at + 4); header.writeUInt16LE(32, at + 6);
        header.writeUInt32LE(pictures[i].length, at + 8); header.writeUInt32LE(offset, at + 12);
        offset += pictures[i].length;
    });
    return Buffer.concat([header, ...pictures]);
}

const assets = path.join(__dirname, "..", "assets");
fs.mkdirSync(assets, { recursive: true });
fs.writeFileSync(path.join(assets, "posy-icon.png"), png(512, render(512)));
fs.writeFileSync(path.join(assets, "posy-icon-256.png"), png(256, render(256)));
fs.writeFileSync(path.join(assets, "posy.ico"), ico([16, 24, 32, 48, 64, 256]));
console.log("Wrote posy-icon.png (512), posy-icon-256.png and posy.ico (16 to 256) to " + assets);
