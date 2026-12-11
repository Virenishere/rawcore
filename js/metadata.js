'use strict';

const path = require('path');
const native = require(path.join(__dirname, '..', 'build', 'Release', 'rawcore.node'));

/**
 * Read all parsed EXIF / TIFF metadata from a RAW file without decoding pixels.
 *
 * @param {string} filePath
 * @returns {{
 *   width:        number,
 *   height:       number,
 *   bitsPerSample:number,
 *   make:         string,
 *   model:        string,
 *   exposureTime: number,   // seconds, e.g. 0.004 = 1/250
 *   fNumber:      number,   // e.g. 2.8
 *   iso:          number,
 *   focalLength:  number,   // mm
 *   blackLevel:   number,
 *   whiteLevel:   number,
 *   whiteBalance: { r: number, g: number, b: number },
 *   bayerPattern: string,   // e.g. "RGGB"
 *   thumbOffset:  number,
 *   thumbLength:  number
 * }}
 */
function readMetadata(filePath) {
    if (typeof filePath !== 'string' || filePath.length === 0) {
        throw new TypeError('filePath must be a non-empty string');
    }
    return native.readMetadata(path.resolve(filePath));
}

/**
 * Extract the embedded JPEG thumbnail from a RAW file.
 *
 * @param {string} filePath
 * @returns {Buffer}  JPEG bytes, or an empty Buffer if no thumbnail was found.
 */
function extractThumbnail(filePath) {
    if (typeof filePath !== 'string' || filePath.length === 0) {
        throw new TypeError('filePath must be a non-empty string');
    }
    return native.extractThumbnail(path.resolve(filePath));
}

/**
 * Format exposureTime as a human-readable fraction string.
 * e.g. 0.004 → "1/250"
 *
 * @param {number} seconds
 * @returns {string}
 */
function formatExposure(seconds) {
    if (!seconds || seconds <= 0) return '0';
    if (seconds >= 1) return `${seconds.toFixed(1)}s`;
    const denom = Math.round(1 / seconds);
    return `1/${denom}`;
}

/**
 * Return a pretty-printed summary of RAW metadata.
 *
 * @param {string} filePath
 * @returns {string}
 */
function summarise(filePath) {
    const m = readMetadata(filePath);
    return [
        `File    : ${path.basename(filePath)}`,
        `Camera  : ${m.make} ${m.model}`.trim(),
        `Size    : ${m.width} × ${m.height}  (${m.bitsPerSample}-bit)`,
        `Exposure: ${formatExposure(m.exposureTime)}  f/${m.fNumber}  ISO ${m.iso}`,
        `Focal   : ${m.focalLength} mm`,
        `Bayer   : ${m.bayerPattern}`,
        `WB      : R=${m.whiteBalance.r.toFixed(3)}  G=${m.whiteBalance.g.toFixed(3)}  B=${m.whiteBalance.b.toFixed(3)}`,
        `Levels  : black=${m.blackLevel}  white=${m.whiteLevel}`,
    ].join('\n');
}

module.exports = { readMetadata, extractThumbnail, formatExposure, summarise };