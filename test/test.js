'use strict';
const path = require('path');
const fs   = require('fs');
const raw  = require('../js');

const file = process.argv[2];
if (!file) { console.error('Usage: node test/test.js <file.CR2>'); process.exit(1); }

// --- Metadata ---
console.log('\n=== METADATA ===');
console.log(raw.summarise(file));

// --- Thumbnail ---
console.log('\n=== THUMBNAIL ===');
const thumb = raw.extractThumbnail(file);
console.log(`${thumb.length} bytes`);
if (thumb.length) {
    fs.writeFileSync('thumb.jpg', thumb);
    console.log('Saved → thumb.jpg');
}

// --- Full decode ---
console.log('\n=== DECODE ===');
console.time('decode');
const img = raw.decodeRaw(file);
console.timeEnd('decode');
console.log(`${img.width} × ${img.height}  (${img.data.length} bytes)`);

// Save PPM (open with Preview / GIMP / VS Code extension)
const ppm = Buffer.concat([Buffer.from(`P6\n${img.width} ${img.height}\n255\n`), img.data]);
fs.writeFileSync('output.ppm', ppm);
console.log('Saved → output.ppm');
