'use strict';

const path = require('path');
const { decode } = require(path.join(__dirname, '..', 'build', 'Release', 'rawcore.node'));

/**
 * Decode a RAW file to an 8-bit sRGB raster.
 *
 * @param {string} filePath  Absolute or relative path to the RAW file.
 * @returns {{
 *   width:  number,
 *   height: number,
 *   data:   Buffer    // flat RGB, width × height × 3 bytes
 * }}
 *
 * @throws {Error} if the file cannot be opened or decoded.
 *
 * @example
 * const { decodeRaw } = require('./decoder');
 * const img = decodeRaw('/path/to/photo.CR2');
 * console.log(`${img.width}×${img.height}  ${img.data.length} bytes`);
 */
function decodeRaw(filePath) {
    if (typeof filePath !== 'string' || filePath.length === 0) {
        throw new TypeError('filePath must be a non-empty string');
    }
    return decode(path.resolve(filePath));
}

module.exports = { decodeRaw };