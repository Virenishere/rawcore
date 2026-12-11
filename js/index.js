'use strict';

/**
 * rawcore — Native RAW image decoder for Node.js
 *
 * Supported formats (TIFF-based RAW):
 *   Canon  .CR2 .CR3*
 *   Nikon  .NEF
 *   Sony   .ARW
 *   Adobe  .DNG
 *   (*CR3 uses ISO Base Media; partial support via embedded JPEG thumbnail)
 *
 * Quick-start:
 *   const raw = require('./js');
 *
 *   // Metadata only (fast)
 *   const meta = raw.readMetadata('/path/to/photo.CR2');
 *
 *   // Embedded JPEG thumbnail
 *   const jpegBuf = raw.extractThumbnail('/path/to/photo.NEF');
 *   fs.writeFileSync('thumb.jpg', jpegBuf);
 *
 *   // Full decode → 8-bit sRGB
 *   const img = raw.decodeRaw('/path/to/photo.ARW');
 *   // img.width, img.height, img.data (Buffer, RGB interleaved)
 */

const { decodeRaw }                       = require('./decoder');
const { readMetadata, extractThumbnail,
        formatExposure, summarise }        = require('./metadata');

module.exports = {
    decodeRaw,
    readMetadata,
    extractThumbnail,
    formatExposure,
    summarise,
};