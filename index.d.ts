export interface WhiteBalance {
  r: number;
  g: number;
  b: number;
}

export interface RawMetadata {
  width: number;
  height: number;
  bitsPerSample: number;
  make: string;
  model: string;
  exposureTime: number;
  fNumber: number;
  iso: number;
  focalLength: number;
  blackLevel: number;
  whiteLevel: number;
  whiteBalance: WhiteBalance;
  bayerPattern: string;
  thumbOffset: number;
  thumbLength: number;
}

export interface DecodedImage {
  width: number;
  height: number;
  /** Interleaved 8-bit sRGB pixel data (width * height * 3 bytes). */
  data: Buffer;
}

export function decodeRaw(filePath: string): DecodedImage;
export function readMetadata(filePath: string): RawMetadata;
export function extractThumbnail(filePath: string): Buffer;
export function formatExposure(seconds: number): string;
export function summarise(filePath: string): string;
