#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace JpegWriter {

namespace detail {

constexpr uint8_t kZigZag[64] = {
     0,  1,  8, 16,  9,  2,  3, 10,
    17, 24, 32, 25, 18, 11,  4,  5,
    12, 19, 26, 33, 40, 48, 41, 34,
    27, 20, 13,  6,  7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36,
    29, 22, 15, 23, 30, 37, 44, 51,
    58, 59, 52, 45, 38, 31, 39, 46,
    53, 60, 61, 54, 47, 55, 62, 63
};

constexpr uint8_t kBaseQuantLum[64] = {
    16, 11, 10, 16, 24,  40,  51,  61,
    12, 12, 14, 19, 26,  58,  60,  55,
    14, 13, 16, 24, 40,  57,  69,  56,
    14, 17, 22, 29, 51,  87,  80,  62,
    18, 22, 37, 56, 68, 109, 103,  77,
    24, 35, 55, 64, 81, 104, 113,  92,
    49, 64, 78, 87,103, 121, 120, 101,
    72, 92, 95, 98,112, 100, 103,  99
};

constexpr uint8_t kBaseQuantChr[64] = {
    17, 18, 24, 47, 99, 99, 99, 99,
    18, 21, 26, 66, 99, 99, 99, 99,
    24, 26, 56, 99, 99, 99, 99, 99,
    47, 66, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99
};

constexpr uint8_t kDcLumBits[16] = {0,1,5,1,1,1,1,1,1,0,0,0,0,0,0,0};
constexpr uint8_t kDcLumVals[12] = {0,1,2,3,4,5,6,7,8,9,10,11};

constexpr uint8_t kDcChrBits[16] = {0,3,1,1,1,1,1,1,1,1,1,0,0,0,0,0};
constexpr uint8_t kDcChrVals[12] = {0,1,2,3,4,5,6,7,8,9,10,11};

constexpr uint8_t kAcLumBits[16] = {0,2,1,3,3,2,4,3,5,5,4,4,0,0,1,125};
constexpr uint8_t kAcLumVals[162] = {
    0x01,0x02,0x03,0x00,0x04,0x11,0x05,0x12,0x21,0x31,0x41,0x06,0x13,0x51,0x61,0x07,
    0x22,0x71,0x14,0x32,0x81,0x91,0xa1,0x08,0x23,0x42,0xb1,0xc1,0x15,0x52,0xd1,0xf0,
    0x24,0x33,0x62,0x72,0x82,0x09,0x0a,0x16,0x17,0x18,0x19,0x1a,0x25,0x26,0x27,0x28,
    0x29,0x2a,0x34,0x35,0x36,0x37,0x38,0x39,0x3a,0x43,0x44,0x45,0x46,0x47,0x48,0x49,
    0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,0x69,
    0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x83,0x84,0x85,0x86,0x87,0x88,0x89,
    0x8a,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,
    0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,0xc4,0xc5,
    0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,0xe1,0xe2,
    0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf1,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,
    0xf9,0xfa
};

constexpr uint8_t kAcChrBits[16] = {0,2,1,2,4,4,3,4,7,5,4,4,0,1,2,119};
constexpr uint8_t kAcChrVals[162] = {
    0x00,0x01,0x02,0x03,0x11,0x04,0x05,0x21,0x31,0x06,0x12,0x41,0x51,0x07,0x61,0x71,
    0x13,0x22,0x32,0x81,0x08,0x14,0x42,0x91,0xa1,0xb1,0xc1,0x09,0x23,0x33,0x52,0xf0,
    0x15,0x62,0x72,0xd1,0x0a,0x16,0x24,0x34,0xe1,0x25,0xf1,0x17,0x18,0x19,0x1a,0x26,
    0x27,0x28,0x29,0x2a,0x35,0x36,0x37,0x38,0x39,0x3a,0x43,0x44,0x45,0x46,0x47,0x48,
    0x49,0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,
    0x69,0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x82,0x83,0x84,0x85,0x86,0x87,
    0x88,0x89,0x8a,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,
    0xa6,0xa7,0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,
    0xc4,0xc5,0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,
    0xe2,0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,
    0xf9,0xfa
};

struct HuffTable {
    std::array<uint16_t, 256> code{};
    std::array<uint8_t,  256> len{};
};

inline HuffTable buildHuffTable(const uint8_t* bits, const uint8_t* vals, size_t valCount) {
    HuffTable tbl;
    uint16_t code = 0;
    size_t k = 0;
    for (int bitLen = 1; bitLen <= 16; ++bitLen) {
        for (uint8_t i = 0; i < bits[bitLen - 1] && k < valCount; ++i, ++k) {
            uint8_t sym = vals[k];
            tbl.code[sym] = code;
            tbl.len[sym]  = static_cast<uint8_t>(bitLen);
            ++code;
        }
        code <<= 1;
    }
    return tbl;
}

class BitStream {
public:
    explicit BitStream(std::vector<uint8_t>& buf) : buf_(buf) {}

    void writeBits(uint32_t bits, int count) {
        for (int i = count - 1; i >= 0; --i) {
            curByte_ = (curByte_ << 1) | ((bits >> i) & 1u);
            ++bitCount_;
            if (bitCount_ == 8) {
                emitByte(static_cast<uint8_t>(curByte_));
                curByte_ = 0;
                bitCount_ = 0;
            }
        }
    }

    void flush() {
        if (bitCount_ > 0) {
            uint8_t padded = static_cast<uint8_t>((curByte_ << (8 - bitCount_)) | ((1u << (8 - bitCount_)) - 1u));
            emitByte(padded);
            curByte_ = 0;
            bitCount_ = 0;
        }
    }

private:
    void emitByte(uint8_t b) {
        buf_.push_back(b);
        if (b == 0xFF) buf_.push_back(0x00);
    }

    std::vector<uint8_t>& buf_;
    uint32_t curByte_ = 0;
    int bitCount_ = 0;
};

inline void encodeAmplitude(int val, uint32_t& bits, int& nbits) {
    if (val == 0) { bits = 0; nbits = 0; return; }
    int absVal = val < 0 ? -val : val;
    nbits = 0;
    int tmp = absVal;
    while (tmp > 0) { ++nbits; tmp >>= 1; }
    bits = val > 0 ? static_cast<uint32_t>(val)
                   : static_cast<uint32_t>(val + (1 << nbits) - 1);
}

inline void encodeBlock(const float block[64],
                        const float qtable[64],
                        const HuffTable& dcTbl,
                        const HuffTable& acTbl,
                        int& prevDc,
                        BitStream& bs) {
    static const struct CosTable {
        float c[8][8];
        CosTable() {
            constexpr double kPi = 3.14159265358979323846;
            for (int u = 0; u < 8; ++u) {
                float alpha = (u == 0) ? (1.0f / std::sqrt(2.0f)) : 1.0f;
                for (int x = 0; x < 8; ++x) {
                    c[u][x] = 0.5f * alpha * static_cast<float>(std::cos((2.0 * x + 1.0) * u * kPi / 16.0));
                }
            }
        }
    } kCos;

    float tmp[64];
    for (int y = 0; y < 8; ++y) {
        for (int u = 0; u < 8; ++u) {
            float sum = 0.f;
            for (int x = 0; x < 8; ++x) sum += block[y * 8 + x] * kCos.c[u][x];
            tmp[y * 8 + u] = sum;
        }
    }

    int coeffs[64];
    for (int v = 0; v < 8; ++v) {
        for (int u = 0; u < 8; ++u) {
            float sum = 0.f;
            for (int y = 0; y < 8; ++y) sum += tmp[y * 8 + u] * kCos.c[v][y];
            int idx = v * 8 + u;
            coeffs[idx] = static_cast<int>(std::lround(sum / qtable[idx]));
        }
    }

    int dc = coeffs[0];
    int diff = dc - prevDc;
    prevDc = dc;

    uint32_t bits = 0;
    int nbits = 0;
    encodeAmplitude(diff, bits, nbits);
    bs.writeBits(dcTbl.code[nbits], dcTbl.len[nbits]);
    if (nbits > 0) bs.writeBits(bits, nbits);

    int zeroRun = 0;
    for (int zz = 1; zz < 64; ++zz) {
        int val = coeffs[kZigZag[zz]];
        if (val == 0) {
            ++zeroRun;
            continue;
        }
        while (zeroRun >= 16) {
            bs.writeBits(acTbl.code[0xF0], acTbl.len[0xF0]);
            zeroRun -= 16;
        }
        encodeAmplitude(val, bits, nbits);
        uint8_t sym = static_cast<uint8_t>((zeroRun << 4) | nbits);
        bs.writeBits(acTbl.code[sym], acTbl.len[sym]);
        bs.writeBits(bits, nbits);
        zeroRun = 0;
    }
    if (zeroRun > 0) {
        bs.writeBits(acTbl.code[0x00], acTbl.len[0x00]);
    }
}

inline void writeU16BE(std::vector<uint8_t>& out, uint16_t v) {
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    out.push_back(static_cast<uint8_t>(v & 0xFF));
}

inline void writeDHT(std::vector<uint8_t>& out, uint8_t tcTh,
                     const uint8_t* bits, const uint8_t* vals, size_t valCount) {
    out.push_back(0xFF);
    out.push_back(0xC4);
    writeU16BE(out, static_cast<uint16_t>(2 + 1 + 16 + valCount));
    out.push_back(tcTh);
    out.insert(out.end(), bits, bits + 16);
    out.insert(out.end(), vals, vals + valCount);
}

} // namespace detail

/**
 * Encode an interleaved 8-bit RGB buffer into a valid Baseline JFIF JPEG.
 */
inline std::vector<uint8_t> encodeRgbToJpeg(const uint8_t* rgb, uint32_t w, uint32_t h, int quality = 90) {
    if (!rgb || w == 0 || h == 0 || w > 65535 || h > 65535) return {};

    quality = std::max(1, std::min(100, quality));
    int scale = (quality < 50) ? (5000 / quality) : (200 - quality * 2);

    float qLum[64], qChr[64];
    uint8_t qLumBytes[64], qChrBytes[64];
    for (int i = 0; i < 64; ++i) {
        int ql = std::max(1, std::min(255, (detail::kBaseQuantLum[i] * scale + 50) / 100));
        int qc = std::max(1, std::min(255, (detail::kBaseQuantChr[i] * scale + 50) / 100));
        qLum[i] = static_cast<float>(ql);
        qChr[i] = static_cast<float>(qc);
        qLumBytes[i] = static_cast<uint8_t>(ql);
        qChrBytes[i] = static_cast<uint8_t>(qc);
    }

    std::vector<uint8_t> out;
    out.reserve(static_cast<size_t>(w) * h / 2 + 1024);

    // SOI
    out.push_back(0xFF); out.push_back(0xD8);

    // APP0 (JFIF)
    const uint8_t jfif[] = {
        0xFF, 0xE0, 0x00, 0x10,
        'J', 'F', 'I', 'F', 0x00,
        0x01, 0x01, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00
    };
    out.insert(out.end(), std::begin(jfif), std::end(jfif));

    // DQT (Luminance ID 0, Chrominance ID 1) in zigzag order
    out.push_back(0xFF); out.push_back(0xDB);
    detail::writeU16BE(out, 67);
    out.push_back(0x00);
    for (int zz = 0; zz < 64; ++zz) out.push_back(qLumBytes[detail::kZigZag[zz]]);

    out.push_back(0xFF); out.push_back(0xDB);
    detail::writeU16BE(out, 67);
    out.push_back(0x01);
    for (int zz = 0; zz < 64; ++zz) out.push_back(qChrBytes[detail::kZigZag[zz]]);

    // SOF0 (Baseline DCT, 4:4:4)
    out.push_back(0xFF); out.push_back(0xC0);
    detail::writeU16BE(out, 17);
    out.push_back(8);
    detail::writeU16BE(out, static_cast<uint16_t>(h));
    detail::writeU16BE(out, static_cast<uint16_t>(w));
    out.push_back(3);
    out.push_back(1); out.push_back(0x11); out.push_back(0);
    out.push_back(2); out.push_back(0x11); out.push_back(1);
    out.push_back(3); out.push_back(0x11); out.push_back(1);

    // DHT
    detail::writeDHT(out, 0x00, detail::kDcLumBits, detail::kDcLumVals, 12);
    detail::writeDHT(out, 0x10, detail::kAcLumBits, detail::kAcLumVals, 162);
    detail::writeDHT(out, 0x01, detail::kDcChrBits, detail::kDcChrVals, 12);
    detail::writeDHT(out, 0x11, detail::kAcChrBits, detail::kAcChrVals, 162);

    // SOS
    const uint8_t sos[] = {
        0xFF, 0xDA, 0x00, 0x0C, 0x03,
        0x01, 0x00,
        0x02, 0x11,
        0x03, 0x11,
        0x00, 0x3F, 0x00
    };
    out.insert(out.end(), std::begin(sos), std::end(sos));

    const auto dcLum = detail::buildHuffTable(detail::kDcLumBits, detail::kDcLumVals, 12);
    const auto acLum = detail::buildHuffTable(detail::kAcLumBits, detail::kAcLumVals, 162);
    const auto dcChr = detail::buildHuffTable(detail::kDcChrBits, detail::kDcChrVals, 12);
    const auto acChr = detail::buildHuffTable(detail::kAcChrBits, detail::kAcChrVals, 162);

    detail::BitStream bs(out);
    int prevY = 0, prevCb = 0, prevCr = 0;

    for (uint32_t by = 0; by < h; by += 8) {
        for (uint32_t bx = 0; bx < w; bx += 8) {
            float yBlk[64], cbBlk[64], crBlk[64];
            for (uint32_t dy = 0; dy < 8; ++dy) {
                uint32_t py = std::min(by + dy, h - 1);
                for (uint32_t dx = 0; dx < 8; ++dx) {
                    uint32_t px = std::min(bx + dx, w - 1);
                    size_t p = (static_cast<size_t>(py) * w + px) * 3;
                    float r = rgb[p + 0];
                    float g = rgb[p + 1];
                    float b = rgb[p + 2];
                    size_t bi = dy * 8 + dx;
                    yBlk[bi]  =  0.299f * r + 0.587f * g + 0.114f * b - 128.0f;
                    cbBlk[bi] = -0.168736f * r - 0.331264f * g + 0.5f * b;
                    crBlk[bi] =  0.5f * r - 0.418688f * g - 0.081312f * b;
                }
            }
            detail::encodeBlock(yBlk,  qLum, dcLum, acLum, prevY,  bs);
            detail::encodeBlock(cbBlk, qChr, dcChr, acChr, prevCb, bs);
            detail::encodeBlock(crBlk, qChr, dcChr, acChr, prevCr, bs);
        }
    }

    bs.flush();

    // EOI
    out.push_back(0xFF); out.push_back(0xD9);
    return out;
}

} // namespace JpegWriter
