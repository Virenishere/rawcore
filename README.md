# rawcore

A fast, zero-external-C-library native **C++17 N-API** addon for Node.js to parse TIFF-based camera RAW files, read EXIF/DNG metadata, extract or generate JPEG thumbnails, and decode sensor data into 8-bit sRGB images.

> If you find this project useful, please consider **starring the repository** on GitHub: [github.com/Virenishere/rawcore](https://github.com/Virenishere/rawcore)

---

## Features

- **Native C++17 performance** via Node-API (`node-addon-api`).
- **Metadata extraction** without decoding pixel data (`width`, `height`, `bitsPerSample`, camera `make`/`model`, `exposureTime`, `fNumber`, `iso`, `focalLength`, `bayerPattern`, `blackLevel`, `whiteLevel`, `whiteBalance`).
- **Thumbnail extraction** returning a JPEG `Buffer`:
  - Extracts embedded JPEG previews (`JPEGInterchange` / JPEG-compressed IFDs / validated header JPEGs).
  - Automatically encodes uncompressed RGB TIFF preview IFDs (such as Leica M8 DNG previews) into standard Baseline JPEGs.
- **RAW image decoding** to flat interleaved 8-bit sRGB buffers (`width × height × 3` bytes):
  - Supports stripped and tiled TIFF layouts.
  - Supports 8-bit (including DNG `LinearizationTable`), 12-bit packed, 14-bit packed, and 16-bit sensor data, as well as uncompressed 8/16-bit RGB TIFFs.
  - Automatic CFA Bayer pattern parsing (`RGGB`, `BGGR`, `GRBG`, `GBRG`), `AsShotNeutral` white balance, DNG `ColorMatrix1`/`ColorMatrix2` to sRGB conversion, and sRGB gamma tone mapping.
- **TypeScript declarations** included (`index.d.ts`).

---

## Currently Supported Formats & Roadmap

### Currently Supported
- **Uncompressed TIFF-based DNG** (`.dng` / `.DNG`), including DNG files using `LinearizationTable`, `AsShotNeutral`, and `ColorMatrix1` / `ColorMatrix2`.
- **Uncompressed TIFF images** (8-bit and 16-bit RGB or CFA Bayer planes, stripped or tiled).
- **Embedded JPEG thumbnails** across TIFF-based RAW containers.

### Planned for Future Updates
- Compressed RAW sensor decoding (Lossless JPEG / Huffman decompression for `.CR2`, `.NEF`, `.ARW`, and compressed `.DNG`).
- Canon `.CR3` (ISO Base Media / BMFF) full container support.
- Higher-quality demosaicing algorithms (Malvar-He-Cutler / AHD) and highlight reconstruction.
- Asynchronous (`Promise`-based) worker-thread decode API so large files don't block the Node.js event loop.

---

## Installation

```bash
npm install @virenishere/rawcore
```

### Prerequisites
Because `rawcore` compiles a native C++17 addon on install via `node-gyp`, your machine needs:
- **Node.js** `>= 18.0.0`
- **Python 3** (used by `node-gyp`)
- **C++17 compiler**:
  - **macOS**: Xcode Command Line Tools (`xcode-select --install`)
  - **Linux**: `build-essential` (`gcc`/`g++`, `make`)
  - **Windows**: Visual Studio Build Tools ("Desktop development with C++")

---

## Usage in Node.js

### Quick Start

```js
const fs = require('fs');
const raw = require('@virenishere/rawcore');

const filePath = './photo.DNG';

// 1. Read metadata (fast, does not decode pixels)
const meta = raw.readMetadata(filePath);
console.log(meta);

// 2. Pretty-print camera & exposure summary
console.log(raw.summarise(filePath));

// 3. Extract thumbnail as a JPEG Buffer
const thumb = raw.extractThumbnail(filePath);
if (thumb.length > 0) {
  fs.writeFileSync('thumb.jpg', thumb);
}

// 4. Decode full image to 8-bit interleaved RGB
const img = raw.decodeRaw(filePath);
console.log(`Decoded ${img.width}x${img.height} (${img.data.length} bytes)`);

// Example: save as PPM (P6)
const header = Buffer.from(`P6\n${img.width} ${img.height}\n255\n`);
fs.writeFileSync('output.ppm', Buffer.concat([header, img.data]));
```

### Usage with `sharp` (convert decoded RGB to PNG/JPEG)

```js
const sharp = require('sharp');
const { decodeRaw } = require('@virenishere/rawcore');

async function convertDngToPng(inputPath, outputPath) {
  const { width, height, data } = decodeRaw(inputPath);
  await sharp(data, {
    raw: { width, height, channels: 3 },
  })
    .png()
    .toFile(outputPath);
}

convertDngToPng('./photo.DNG', './output.png');
```

---

## API Reference

### `readMetadata(filePath: string): RawMetadata`
Reads TIFF, EXIF, and DNG tags without decoding pixel data.
Returns:
- `width` (`number`)
- `height` (`number`)
- `bitsPerSample` (`number`)
- `make` (`string`)
- `model` (`string`)
- `exposureTime` (`number`, in seconds)
- `fNumber` (`number`)
- `iso` (`number`)
- `focalLength` (`number`, in mm)
- `blackLevel` (`number`)
- `whiteLevel` (`number`)
- `whiteBalance` (`{ r: number, g: number, b: number }`)
- `bayerPattern` (`string`, e.g. `"RGGB"`)
- `thumbOffset` (`number`)
- `thumbLength` (`number`)

### `extractThumbnail(filePath: string): Buffer`
Extracts the thumbnail as valid JPEG bytes, or returns an empty `Buffer` (`length === 0`) if none is present.

### `decodeRaw(filePath: string): { width: number, height: number, data: Buffer }`
Decodes the image to an 8-bit sRGB `Buffer` (`width * height * 3` bytes, RGB interleaved). Throws an `Error` if the file cannot be opened or uses an unsupported compression format.

### `formatExposure(seconds: number): string`
Formats `exposureTime` into a readable string (e.g. `0.004` → `"1/250"`, `12` → `"12.0s"`).

### `summarise(filePath: string): string`
Returns a formatted multi-line metadata summary string.

---

## Maintainer Workflow (Versioning & Publishing)

To bump the package version and publish an update to npm:

```bash
npm run release:patch   # 1.0.0 -> 1.0.1
npm run release:minor   # 1.0.0 -> 1.1.0
npm run release:major   # 1.0.0 -> 2.0.0
```

---

## Connect & Follow

Created and maintained by **Virender Prasad**:
- **GitHub**: [github.com/Virenishere](https://github.com/Virenishere)
- **X (Twitter)**: [x.com/virentwt](https://x.com/virentwt)
- **LinkedIn**: [linkedin.com/in/virenderprasad](https://www.linkedin.com/in/virenderprasad)

If `rawcore` helps your project, don't forget to **star the repo** on [GitHub](https://github.com/Virenishere/rawcore)!

---

## License

[MIT](./LICENSE) © 2026 Virender Prasad
