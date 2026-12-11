# @virenishere/rawcore

[![npm version](https://img.shields.io/npm/v/@virenishere/rawcore.svg)](https://www.npmjs.com/package/@virenishere/rawcore)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](./LICENSE)
[![Node.js >= 18](https://img.shields.io/badge/node-%3E%3D18.0.0-brightgreen.svg)](https://nodejs.org/)

A fast, zero-external-C-library native **C++17 N-API** addon for Node.js to parse TIFF-based camera RAW files, read EXIF/DNG metadata, extract or generate JPEG thumbnails, and decode sensor data into 8-bit sRGB images.

> Enjoying `rawcore`? **Star the repo** on GitHub: [github.com/Virenishere/rawcore](https://github.com/Virenishere/rawcore)

---

## Contents

- [Features](#features)
- [Supported Formats & Roadmap](#supported-formats--roadmap)
- [Installation](#installation)
- [Quick Start](#quick-start)
- [API Reference](#api-reference)
- [Error Handling](#error-handling)
- [Connect & Follow](#connect--follow)
- [License](#license)

---

## Features

- **Native C++17 speed** — Built directly with `node-addon-api` (`N-API`), with no `libraw` or external C/C++ runtime dependencies.
- **Fast metadata parsing** — Reads dimensions, camera info, EXIF exposure tags, Bayer pattern, sensor black/white levels, and white balance without decoding pixels.
- **Reliable JPEG thumbnail extraction**:
  - Extracts embedded JPEG previews (`JPEGInterchange`, JPEG-compressed IFDs, or validated JPEG headers).
  - Automatically encodes uncompressed RGB TIFF preview IFDs (e.g. Leica M8 DNG previews) into standard Baseline JFIF JPEGs.
- **RAW-to-sRGB pipeline**:
  - Supports stripped and tiled TIFF layouts.
  - Supports 8-bit (including DNG `LinearizationTable`), 12-bit packed, 14-bit packed, and 16-bit sensor data, plus uncompressed 8/16-bit RGB TIFFs.
  - Parses CFA Bayer patterns (`RGGB`, `BGGR`, `GRBG`, `GBRG`), applies `AsShotNeutral` white balance, DNG `ColorMatrix1` / `ColorMatrix2` to sRGB conversion, and sRGB gamma tone mapping.
- **TypeScript ready** — Ships with full type definitions ([`index.d.ts`](./index.d.ts)).

---

## Supported Formats & Roadmap

| Format / Feature | Status | Notes |
| --- | --- | --- |
| **Uncompressed DNG (`.dng` / `.DNG`)** | Supported | Full decode, `LinearizationTable`, `AsShotNeutral`, `ColorMatrix1`/`2` |
| **Uncompressed TIFF (`.tif` / `.tiff`)** | Supported | 8-bit & 16-bit RGB or CFA Bayer planes (stripped or tiled) |
| **Embedded JPEG Thumbnails** | Supported | Extracted directly or encoded from uncompressed RGB preview IFDs |
| **Compressed `.CR2`, `.NEF`, `.ARW`, compressed `.DNG`** | Planned | Lossless JPEG / Huffman sensor decompression |
| **Canon `.CR3`** | Planned | ISO Base Media (BMFF) container support |
| **Advanced Demosaicing & Async API** | Planned | Malvar-He-Cutler / AHD demosaicing & worker-thread `Promise` API |

---

## Installation

```bash
npm install @virenishere/rawcore
```

### Build Prerequisites

Because `@virenishere/rawcore` compiles its native C++17 addon on install via `node-gyp`, your environment needs:

- **Node.js** `>= 18.0.0`
- **Python 3** (required by `node-gyp`)
- **C++17 Toolchain**:
  - **macOS**: Xcode Command Line Tools (`xcode-select --install`)
  - **Linux**: `build-essential` (`gcc`, `g++`, `make`)
  - **Windows**: Visual Studio Build Tools (*Desktop development with C++*)

---

## Quick Start

### CommonJS (Node.js)

```js
const fs = require('fs');
const raw = require('@virenishere/rawcore');

const filePath = './photo.DNG';

// 1. Read metadata (fast, skips pixel decoding)
const meta = raw.readMetadata(filePath);
console.log(meta);

// 2. Print formatted camera & exposure summary
console.log(raw.summarise(filePath));

// 3. Extract thumbnail as a valid JPEG Buffer
const thumb = raw.extractThumbnail(filePath);
if (thumb.length > 0) {
  fs.writeFileSync('thumb.jpg', thumb);
}

// 4. Decode full image to flat interleaved 8-bit sRGB
const img = raw.decodeRaw(filePath);
console.log(`Decoded ${img.width}x${img.height} (${img.data.length} bytes)`);

// Save raw RGB buffer as PPM (P6)
const ppmHeader = Buffer.from(`P6\n${img.width} ${img.height}\n255\n`);
fs.writeFileSync('output.ppm', Buffer.concat([ppmHeader, img.data]));
```

### TypeScript / ES Modules

```ts
import fs from 'node:fs';
import { decodeRaw, readMetadata, extractThumbnail, type RawMetadata } from '@virenishere/rawcore';

const meta: RawMetadata = readMetadata('./photo.DNG');
const jpeg: Buffer = extractThumbnail('./photo.DNG');
const { width, height, data } = decodeRaw('./photo.DNG');

fs.writeFileSync('thumb.jpg', jpeg);
```

### Convert Decoded Output to PNG/JPEG with `sharp`

```js
const sharp = require('sharp');
const { decodeRaw } = require('@virenishere/rawcore');

async function dngToPng(inputPath, outputPath) {
  const { width, height, data } = decodeRaw(inputPath);
  await sharp(data, {
    raw: { width, height, channels: 3 },
  })
    .png()
    .toFile(outputPath);
}

dngToPng('./photo.DNG', './output.png');
```

---

## API Reference

### `readMetadata(filePath: string): RawMetadata`

Parses TIFF, EXIF, and DNG tags without decoding pixel data.

| Property | Type | Description |
| --- | --- | --- |
| `width` | `number` | Full sensor/image width in pixels |
| `height` | `number` | Full sensor/image height in pixels |
| `bitsPerSample` | `number` | Bit depth per sample (e.g. `8`, `12`, `14`, `16`) |
| `make` | `string` | Camera manufacturer |
| `model` | `string` | Camera model |
| `exposureTime` | `number` | Shutter speed in seconds (e.g. `0.004` = `1/250`) |
| `fNumber` | `number` | Aperture f-stop (e.g. `2.8`) |
| `iso` | `number` | ISO sensitivity |
| `focalLength` | `number` | Focal length in mm |
| `blackLevel` | `number` | Sensor black level |
| `whiteLevel` | `number` | Sensor saturation level |
| `whiteBalance` | `{ r: number, g: number, b: number }` | White balance channel multipliers |
| `bayerPattern` | `string` | 2×2 CFA pattern (e.g. `"RGGB"`) |
| `thumbOffset` | `number` | Byte offset of `JPEGInterchange` thumbnail (`0` if absent) |
| `thumbLength` | `number` | Byte length of `JPEGInterchange` thumbnail (`0` if absent) |

---

### `extractThumbnail(filePath: string): Buffer`

Extracts the thumbnail as valid JPEG bytes. Returns an empty `Buffer` (`thumb.length === 0`) if no thumbnail is available.

---

### `decodeRaw(filePath: string): DecodedImage`

Decodes the image to an 8-bit sRGB pixel buffer (`width * height * 3` bytes, RGB interleaved).

```ts
interface DecodedImage {
  width: number;
  height: number;
  data: Buffer;
}
```

---

### `formatExposure(seconds: number): string`

Formats an exposure duration in seconds for display (e.g. `0.004` → `"1/250"`, `12` → `"12.0s"`).

---

### `summarise(filePath: string): string`

Returns a human-readable metadata summary:

```text
File    : RAW_LEICA_M8.DNG
Camera  : Leica Camera AG M8 Digital Camera
Size    : 3920 × 2638  (8-bit)
Exposure: 12.0s  f/0  ISO 160
Focal   : 50 mm
Bayer   : RGGB
WB      : R=2.105  G=1.000  B=1.255
Levels  : black=0  white=16383
```

---

## Error Handling

All functions validate `filePath` and throw:
- `TypeError` if `filePath` is not a non-empty string.
- `Error` if the file cannot be opened, is not a valid TIFF-based RAW file, or uses an unsupported compression type (e.g. compressed `.CR2`/`.NEF`).

```js
try {
  const img = decodeRaw('./photo.CR2');
} catch (err) {
  console.error('Decode failed:', err.message);
}
```

---

## Connect & Follow

Created and maintained by **Virender Prasad**:

- **GitHub**: [github.com/Virenishere](https://github.com/Virenishere)
- **X (Twitter)**: [x.com/virentwt](https://x.com/virentwt)
- **LinkedIn**: [linkedin.com/in/virenderprasad](https://www.linkedin.com/in/virenderprasad)

If this package helps you, please consider **starring the repository** on [GitHub](https://github.com/Virenishere/rawcore)!

---

## License

[MIT](./LICENSE) © 2026 Virender Prasad
