#include "decoder.h"
#include "jpeg_writer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <unordered_set>

namespace {

uint16_t decodeU16FromBytes(const uint8_t* b, bool littleEndian)
{
    if (littleEndian)
        return static_cast<uint16_t>(b[0]) | (static_cast<uint16_t>(b[1]) << 8);
    return (static_cast<uint16_t>(b[0]) << 8) | static_cast<uint16_t>(b[1]);
}

bool invert3x3(const double m[9], double out[9])
{
    double A = m[4] * m[8] - m[5] * m[7];
    double B = -(m[3] * m[8] - m[5] * m[6]);
    double C = m[3] * m[7] - m[4] * m[6];
    double D = -(m[1] * m[8] - m[2] * m[7]);
    double E = m[0] * m[8] - m[2] * m[6];
    double F = -(m[0] * m[7] - m[1] * m[6]);
    double G = m[1] * m[5] - m[2] * m[4];
    double H = -(m[0] * m[5] - m[2] * m[3]);
    double I = m[0] * m[4] - m[1] * m[3];

    double det = m[0] * A + m[1] * B + m[2] * C;
    if (std::abs(det) < 1e-12) return false;

    double invDet = 1.0 / det;
    out[0] = A * invDet; out[1] = D * invDet; out[2] = G * invDet;
    out[3] = B * invDet; out[4] = E * invDet; out[5] = H * invDet;
    out[6] = C * invDet; out[7] = F * invDet; out[8] = I * invDet;
    return true;
}

void mul3x3(const double a[9], const double b[9], double out[9])
{
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            out[r * 3 + c] = a[r * 3 + 0] * b[0 * 3 + c]
                           + a[r * 3 + 1] * b[1 * 3 + c]
                           + a[r * 3 + 2] * b[2 * 3 + c];
        }
    }
}

bool mapCfaByte(uint8_t v, CFAColor& out)
{
    switch (v) {
        case 0: out = CFAColor::Red;   return true;
        case 1: out = CFAColor::Green; return true;
        case 2: out = CFAColor::Blue;  return true;
        default: return false;
    }
}

} // namespace

// ════════════════════════════════════════════════════════════════════════════
// File loading
// ════════════════════════════════════════════════════════════════════════════

bool Decoder::open(const std::string& path)
{
    error_.clear();
    parsed_ = false;
    meta_ = RawMetadata{};
    allIFDs_.clear();
    linTable_.clear();
    hasColorMatrix_ = false;
    compression_ = 1;
    samplesPerPixel_ = 1;
    photometric_ = 32803;

    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f.is_open()) { error_ = "Cannot open file: " + path; return false; }

    auto tell = f.tellg();
    if (tell < 0) { error_ = "Cannot determine file size"; return false; }
    auto size = static_cast<size_t>(tell);
    if (size < 8) { error_ = "File too small"; return false; }

    fileData_.resize(size);
    f.seekg(0);
    f.read(reinterpret_cast<char*>(fileData_.data()), static_cast<std::streamsize>(size));
    if (!f) { error_ = "Read error"; return false; }

    return parseTiff();
}

// ════════════════════════════════════════════════════════════════════════════
// Byte-order helpers
// ════════════════════════════════════════════════════════════════════════════

uint8_t Decoder::read8(size_t off) const
{
    return fileData_[off];
}

uint16_t Decoder::read16(size_t off) const
{
    uint16_t v;
    std::memcpy(&v, fileData_.data() + off, 2);
    if (!littleEndian_) v = __builtin_bswap16(v);
    return v;
}

uint32_t Decoder::read32(size_t off) const
{
    uint32_t v;
    std::memcpy(&v, fileData_.data() + off, 4);
    if (!littleEndian_) v = __builtin_bswap32(v);
    return v;
}

int32_t Decoder::readS32(size_t off) const
{
    uint32_t u = read32(off);
    int32_t s;
    std::memcpy(&s, &u, 4);
    return s;
}

double Decoder::readRational(size_t off) const
{
    uint32_t num = read32(off);
    uint32_t den = read32(off + 4);
    if (den == 0) return 0.0;
    return static_cast<double>(num) / static_cast<double>(den);
}

double Decoder::readSRational(size_t off) const
{
    int32_t num = readS32(off);
    int32_t den = readS32(off + 4);
    if (den == 0) return 0.0;
    return static_cast<double>(num) / static_cast<double>(den);
}

// ════════════════════════════════════════════════════════════════════════════
// TIFF / IFD parser
// ════════════════════════════════════════════════════════════════════════════

bool Decoder::parseTiff()
{
    uint16_t bom = (static_cast<uint16_t>(fileData_[0]) << 8) | fileData_[1];
    if      (bom == 0x4949) littleEndian_ = true;
    else if (bom == 0x4D4D) littleEndian_ = false;
    else { error_ = "Not a TIFF-based RAW file (bad BOM)"; return false; }

    uint16_t magic = read16(2);
    if (magic != 42 && magic != 43) { // 43 = BigTIFF
        error_ = "Not a valid TIFF file";
        return false;
    }

    uint32_t ifdOffset = read32(4);
    if (ifdOffset == 0 || ifdOffset >= fileData_.size()) {
        error_ = "Bad IFD offset";
        return false;
    }

    // Parse IFD chain (IFD0 -> IFD1 -> ...) guarding against cycles
    std::unordered_set<uint32_t> visited;
    uint32_t cur = ifdOffset;
    while (cur != 0 && cur < fileData_.size() && !visited.count(cur)) {
        visited.insert(cur);
        IFD ifd = parseIFD(cur);
        if (allIFDs_.empty()) mainIFD_ = ifd;
        allIFDs_.push_back(ifd);
        cur = ifd.nextIFDOffset;
    }

    if (allIFDs_.empty()) {
        error_ = "Failed to parse main IFD";
        return false;
    }

    // Collect SubIFDs linked from mainIFD_ (and chained IFDs)
    size_t baseCount = allIFDs_.size();
    for (size_t i = 0; i < baseCount; ++i) {
        if (!allIFDs_[i].has(Tag::SubIFDs)) continue;
        auto subOffsets = readLongArray(allIFDs_[i].get(Tag::SubIFDs));
        for (uint32_t subOff : subOffsets) {
            if (subOff != 0 && subOff < fileData_.size() && !visited.count(subOff)) {
                visited.insert(subOff);
                allIFDs_.push_back(parseIFD(subOff));
            }
        }
    }

    populateMetadata();
    parsed_ = true;
    return true;
}

IFD Decoder::parseIFD(size_t offset)
{
    IFD ifd;
    if (offset + 2 > fileData_.size()) return ifd;

    uint16_t count = read16(offset);
    offset += 2;

    // Each IFD entry is 12 bytes
    for (uint16_t i = 0; i < count; ++i) {
        if (offset + 12 > fileData_.size()) break;

        IFDEntry e;
        e.tag   = read16(offset);
        e.type  = static_cast<TiffType>(read16(offset + 2));
        e.count = read32(offset + 4);
        e.valueOffset = read32(offset + 8);
        std::memcpy(e.inlineBytes, fileData_.data() + offset + 8, 4);

        ifd.entries[e.tag] = e;
        offset += 12;
    }

    if (offset + 4 <= fileData_.size()) {
        ifd.nextIFDOffset = read32(offset);
    }
    return ifd;
}

uint32_t Decoder::readScalarU32(const IFDEntry& e) const
{
    if (e.count == 0) return 0;
    if (e.type == TiffType::BYTE || e.type == TiffType::UNDEFINED) {
        if (e.count <= 4) return e.inlineBytes[0];
        size_t off = static_cast<size_t>(e.valueOffset);
        return (off < fileData_.size()) ? fileData_[off] : 0;
    }
    if (e.type == TiffType::SHORT) {
        if (e.count <= 2) return decodeU16FromBytes(e.inlineBytes, littleEndian_);
        size_t off = static_cast<size_t>(e.valueOffset);
        return (off + 2 <= fileData_.size()) ? read16(off) : 0;
    }
    if (e.count == 1) {
        return static_cast<uint32_t>(e.valueOffset);
    }
    size_t off = static_cast<size_t>(e.valueOffset);
    return (off + 4 <= fileData_.size()) ? read32(off) : 0;
}

std::string Decoder::readAscii(const IFDEntry& e) const
{
    size_t byteSize = e.count;
    if (byteSize == 0) return {};

    std::string s;
    if (byteSize <= 4) {
        s.assign(reinterpret_cast<const char*>(e.inlineBytes), byteSize);
    } else {
        size_t off = static_cast<size_t>(e.valueOffset);
        if (off + byteSize > fileData_.size()) return {};
        s.assign(reinterpret_cast<const char*>(fileData_.data() + off), byteSize);
    }
    while (!s.empty() && s.back() == '\0') s.pop_back();
    return s;
}

std::vector<uint8_t> Decoder::readByteArray(const IFDEntry& e) const
{
    std::vector<uint8_t> out;
    uint32_t count = e.count;
    if (count == 0) return out;

    if (count <= 4) {
        out.assign(e.inlineBytes, e.inlineBytes + count);
        return out;
    }

    size_t off = static_cast<size_t>(e.valueOffset);
    if (off >= fileData_.size()) return out;
    size_t avail = std::min<size_t>(count, fileData_.size() - off);
    out.assign(fileData_.begin() + off, fileData_.begin() + off + avail);
    return out;
}

std::vector<uint16_t> Decoder::readShortArray(const IFDEntry& e) const
{
    std::vector<uint16_t> out;
    uint32_t count = e.count;
    if (count == 0) return out;

    if (count <= 2) {
        out.push_back(decodeU16FromBytes(e.inlineBytes, littleEndian_));
        if (count == 2) {
            out.push_back(decodeU16FromBytes(e.inlineBytes + 2, littleEndian_));
        }
        return out;
    }

    size_t off = static_cast<size_t>(e.valueOffset);
    for (uint32_t i = 0; i < count; ++i) {
        size_t pos = off + static_cast<size_t>(i) * 2;
        if (pos + 2 > fileData_.size()) break;
        out.push_back(read16(pos));
    }
    return out;
}

std::vector<uint32_t> Decoder::readLongArray(const IFDEntry& e) const
{
    if (e.type == TiffType::SHORT) {
        auto shorts = readShortArray(e);
        return std::vector<uint32_t>(shorts.begin(), shorts.end());
    }
    if (e.type == TiffType::BYTE || e.type == TiffType::UNDEFINED) {
        auto bytes = readByteArray(e);
        return std::vector<uint32_t>(bytes.begin(), bytes.end());
    }

    std::vector<uint32_t> out;
    uint32_t count = e.count;
    if (count == 0) return out;

    if (count == 1) {
        out.push_back(static_cast<uint32_t>(e.valueOffset));
        return out;
    }

    size_t off = static_cast<size_t>(e.valueOffset);
    for (uint32_t i = 0; i < count; ++i) {
        size_t pos = off + static_cast<size_t>(i) * 4;
        if (pos + 4 > fileData_.size()) break;
        out.push_back(read32(pos));
    }
    return out;
}

std::vector<double> Decoder::readRationalArray(const IFDEntry& e) const
{
    std::vector<double> out;
    uint32_t count = e.count;
    if (count == 0) return out;

    if (e.type != TiffType::RATIONAL) {
        if (e.type == TiffType::SRATIONAL) return readSRationalArray(e);
        auto ints = readLongArray(e);
        for (uint32_t v : ints) out.push_back(static_cast<double>(v));
        return out;
    }

    size_t off = static_cast<size_t>(e.valueOffset);
    for (uint32_t i = 0; i < count; ++i) {
        size_t pos = off + static_cast<size_t>(i) * 8;
        if (pos + 8 > fileData_.size()) break;
        out.push_back(readRational(pos));
    }
    return out;
}

std::vector<double> Decoder::readSRationalArray(const IFDEntry& e) const
{
    std::vector<double> out;
    uint32_t count = e.count;
    if (count == 0) return out;

    size_t off = static_cast<size_t>(e.valueOffset);
    for (uint32_t i = 0; i < count; ++i) {
        size_t pos = off + static_cast<size_t>(i) * 8;
        if (pos + 8 > fileData_.size()) break;
        out.push_back(readSRational(pos));
    }
    return out;
}

// ════════════════════════════════════════════════════════════════════════════
// Metadata population
// ════════════════════════════════════════════════════════════════════════════

void Decoder::populateMetadata()
{
    auto& ifd = mainIFD_;

    if (ifd.has(Tag::Make))  meta_.make  = readAscii(ifd.get(Tag::Make));
    if (ifd.has(Tag::Model)) meta_.model = readAscii(ifd.get(Tag::Model));

    // Embedded JPEG thumbnail tags
    for (const auto& candidate : allIFDs_) {
        if (candidate.has(Tag::JPEGInterchange) && candidate.has(Tag::JPEGInterchangeLen)) {
            uint32_t toff = readScalarU32(candidate.get(Tag::JPEGInterchange));
            uint32_t tlen = readScalarU32(candidate.get(Tag::JPEGInterchangeLen));
            if (toff > 0 && tlen > 0) {
                meta_.thumbOffset = toff;
                meta_.thumbLength = tlen;
                break;
            }
        }
    }

    // EXIF
    if (ifd.has(Tag::ExifIFD)) {
        parseExifIFD(readScalarU32(ifd.get(Tag::ExifIFD)));
    }

    // DNG AsShotNeutral & ColorMatrix
    if (ifd.has(Tag::AsShotNeutral)) {
        auto neut = readRationalArray(ifd.get(Tag::AsShotNeutral));
        if (neut.size() >= 3 && neut[0] > 0.0 && neut[1] > 0.0 && neut[2] > 0.0) {
            meta_.wb.r = neut[1] / neut[0];
            meta_.wb.g = 1.0;
            meta_.wb.b = neut[1] / neut[2];
        }
    }

    // ─── Select the primary RAW / full-res IFD ─────────────────────────────
    rawIFD_ = mainIFD_;
    int bestScore = -1;
    uint64_t bestArea = 0;

    for (const auto& cand : allIFDs_) {
        uint32_t cw = cand.has(Tag::ImageWidth)  ? readScalarU32(cand.get(Tag::ImageWidth))  : 0;
        uint32_t ch = cand.has(Tag::ImageHeight) ? readScalarU32(cand.get(Tag::ImageHeight)) : 0;
        if (cw == 0 || ch == 0) continue;

        bool hasPixels = cand.has(Tag::StripOffsets) || cand.has(Tag::TileOffsets);
        if (!hasPixels) continue;

        uint32_t photo = cand.has(Tag::PhotometricInterp) ? readScalarU32(cand.get(Tag::PhotometricInterp)) : 0;
        uint32_t subType = cand.has(Tag::NewSubfileType) ? readScalarU32(cand.get(Tag::NewSubfileType)) : 0;

        int score = 0;
        if (photo == 32803 || photo == 34892) score += 100; // CFA or LinearRaw
        if (subType == 0) score += 50;                      // Full-resolution image
        if (cand.has(Tag::CFAPattern) || cand.has(Tag::LinearizationTable)) score += 25;

        uint64_t area = static_cast<uint64_t>(cw) * ch;
        if (score > bestScore || (score == bestScore && area > bestArea)) {
            bestScore = score;
            bestArea  = area;
            rawIFD_   = cand;
        }
    }

    const IFD& rawIfd = rawIFD_;

    // Read geometry & sensor properties primarily from rawIFD_
    if (rawIfd.has(Tag::ImageWidth))  meta_.width  = readScalarU32(rawIfd.get(Tag::ImageWidth));
    if (rawIfd.has(Tag::ImageHeight)) meta_.height = readScalarU32(rawIfd.get(Tag::ImageHeight));

    if (rawIfd.has(Tag::BitsPerSample)) {
        auto v = readShortArray(rawIfd.get(Tag::BitsPerSample));
        if (!v.empty()) meta_.bitsPerSample = v[0];
    } else if (ifd.has(Tag::BitsPerSample)) {
        auto v = readShortArray(ifd.get(Tag::BitsPerSample));
        if (!v.empty()) meta_.bitsPerSample = v[0];
    }

    if (rawIfd.has(Tag::Compression))
        compression_ = readScalarU32(rawIfd.get(Tag::Compression));
    else if (ifd.has(Tag::Compression))
        compression_ = readScalarU32(ifd.get(Tag::Compression));

    if (rawIfd.has(Tag::SamplesPerPixel))
        samplesPerPixel_ = readScalarU32(rawIfd.get(Tag::SamplesPerPixel));
    else if (ifd.has(Tag::SamplesPerPixel))
        samplesPerPixel_ = readScalarU32(ifd.get(Tag::SamplesPerPixel));

    if (rawIfd.has(Tag::PhotometricInterp))
        photometric_ = readScalarU32(rawIfd.get(Tag::PhotometricInterp));
    else if (ifd.has(Tag::PhotometricInterp))
        photometric_ = readScalarU32(ifd.get(Tag::PhotometricInterp));

    // LinearizationTable (e.g. Leica M8 8-bit -> 14-bit)
    if (rawIfd.has(Tag::LinearizationTable)) {
        linTable_ = readShortArray(rawIfd.get(Tag::LinearizationTable));
    } else if (ifd.has(Tag::LinearizationTable)) {
        linTable_ = readShortArray(ifd.get(Tag::LinearizationTable));
    }

    // BlackLevel (check rawIFD_ first, then mainIFD_)
    bool hasBlackLevel = false;
    auto readBlackLevel = [&](const IFD& src) {
        if (!src.has(Tag::BlackLevel)) return;
        auto bl = readRationalArray(src.get(Tag::BlackLevel));
        if (!bl.empty()) {
            meta_.blackLevel = static_cast<uint32_t>(std::max<long>(0, std::lround(bl[0])));
            hasBlackLevel = true;
        }
    };
    readBlackLevel(rawIfd);
    if (!hasBlackLevel) readBlackLevel(ifd);

    // WhiteLevel (can be SHORT or LONG)
    bool hasWhiteLevel = false;
    auto readWhiteLevel = [&](const IFD& src) {
        if (!src.has(Tag::WhiteLevel)) return;
        auto wl = readLongArray(src.get(Tag::WhiteLevel));
        if (!wl.empty() && wl[0] > 0) {
            meta_.whiteLevel = wl[0];
            hasWhiteLevel = true;
        }
    };
    readWhiteLevel(rawIfd);
    if (!hasWhiteLevel) readWhiteLevel(ifd);

    // Bayer CFA pattern
    if (!parseCFAPattern(rawIfd) && !parseCFAPattern(ifd)) {
        // Check ExifIFD CFA pattern if present, else fallback to RGGB
        bool foundExifCfa = false;
        if (ifd.has(Tag::ExifIFD)) {
            size_t exifOff = readScalarU32(ifd.get(Tag::ExifIFD));
            if (exifOff > 0 && exifOff < fileData_.size()) {
                IFD exif = parseIFD(exifOff);
                foundExifCfa = parseCFAPattern(exif);
            }
        }
        if (!foundExifCfa) guessBayerPattern();
    }

    // DNG ColorMatrix (for accurate sRGB color reproduction)
    buildColorMatrix(ifd);

    // Final fallbacks
    if (meta_.bitsPerSample == 0) meta_.bitsPerSample = 14;
    if (!hasWhiteLevel) {
        if (!linTable_.empty()) {
            meta_.whiteLevel = *std::max_element(linTable_.begin(), linTable_.end());
        } else if (meta_.bitsPerSample >= 1 && meta_.bitsPerSample < 32) {
            meta_.whiteLevel = (1u << meta_.bitsPerSample) - 1;
        }
        if (meta_.whiteLevel == 0) meta_.whiteLevel = 4095;
    }

    bool isDng = ifd.has(Tag::DNGVersion) || !linTable_.empty() || ifd.has(Tag::AsShotNeutral);
    if (!hasBlackLevel) {
        // DNG spec defaults BlackLevel to 0 when omitted; never clamp 8-bit or RGB to 512.
        if (isDng || samplesPerPixel_ >= 3 || meta_.whiteLevel <= 512) {
            meta_.blackLevel = 0;
        } else {
            meta_.blackLevel = 512;
        }
    }

    // White balance fallback for non-DNG RAWs without AsShotNeutral
    if (!isDng && meta_.wb.r == 1.0 && meta_.wb.g == 1.0 && meta_.wb.b == 1.0) {
        meta_.wb.r = 2.0;
        meta_.wb.b = 1.6;
    }
}

void Decoder::parseExifIFD(size_t offset)
{
    if (offset == 0 || offset >= fileData_.size()) return;
    IFD exif = parseIFD(offset);

    auto readR = [&](uint16_t tag, double& out) {
        if (!exif.has(tag)) return;
        size_t off = readScalarU32(exif.get(tag));
        if (off > 0 && off + 8 <= fileData_.size())
            out = readRational(off);
    };

    readR(Tag::ExposureTime, meta_.exposureTime);
    readR(Tag::FNumber,      meta_.fNumber);
    readR(Tag::FocalLength,  meta_.focalLength);

    if (exif.has(Tag::ISOSpeedRatings)) {
        auto v = readShortArray(exif.get(Tag::ISOSpeedRatings));
        if (!v.empty()) meta_.iso = v[0];
    }
}

bool Decoder::parseCFAPattern(const IFD& ifd)
{
    if (ifd.has(Tag::CFAPattern)) {
        auto bytes = readByteArray(ifd.get(Tag::CFAPattern));
        if (bytes.size() >= 4) {
            CFAColor c0, c1, c2, c3;
            if (mapCfaByte(bytes[0], c0) && mapCfaByte(bytes[1], c1) &&
                mapCfaByte(bytes[2], c2) && mapCfaByte(bytes[3], c3)) {
                meta_.bayerPattern.grid[0][0] = c0;
                meta_.bayerPattern.grid[0][1] = c1;
                meta_.bayerPattern.grid[1][0] = c2;
                meta_.bayerPattern.grid[1][1] = c3;
                return true;
            }
        }
    }

    if (ifd.has(Tag::ExifCFAPattern)) {
        auto bytes = readByteArray(ifd.get(Tag::ExifCFAPattern));
        // EXIF 0xA302 format: 2-byte cols, 2-byte rows, followed by cols*rows CFA bytes
        if (bytes.size() >= 8) {
            CFAColor c0, c1, c2, c3;
            if (mapCfaByte(bytes[4], c0) && mapCfaByte(bytes[5], c1) &&
                mapCfaByte(bytes[6], c2) && mapCfaByte(bytes[7], c3)) {
                meta_.bayerPattern.grid[0][0] = c0;
                meta_.bayerPattern.grid[0][1] = c1;
                meta_.bayerPattern.grid[1][0] = c2;
                meta_.bayerPattern.grid[1][1] = c3;
                return true;
            }
        }
    }
    return false;
}

void Decoder::guessBayerPattern()
{
    meta_.bayerPattern.grid[0][0] = CFAColor::Red;
    meta_.bayerPattern.grid[0][1] = CFAColor::Green;
    meta_.bayerPattern.grid[1][0] = CFAColor::Green;
    meta_.bayerPattern.grid[1][1] = CFAColor::Blue;
}

void Decoder::buildColorMatrix(const IFD& ifd)
{
    std::vector<double> cm;
    if (ifd.has(Tag::ColorMatrix2)) {
        cm = readSRationalArray(ifd.get(Tag::ColorMatrix2));
    } else if (ifd.has(Tag::ColorMatrix1)) {
        cm = readSRationalArray(ifd.get(Tag::ColorMatrix1));
    }
    if (cm.size() < 9) return;

    double invCm[9];
    if (!invert3x3(cm.data(), invCm)) return;

    // Scale columns by inverse of WB multipliers (neutral camera RGB = 1/wb)
    double diag[3] = {
        (meta_.wb.r > 0.0) ? (1.0 / meta_.wb.r) : 1.0,
        (meta_.wb.g > 0.0) ? (1.0 / meta_.wb.g) : 1.0,
        (meta_.wb.b > 0.0) ? (1.0 / meta_.wb.b) : 1.0
    };
    double wbCamToXyz[9];
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            wbCamToXyz[r * 3 + c] = invCm[r * 3 + c] * diag[c];
        }
    }

    // Standard CIE XYZ (D65) -> linear sRGB matrix
    static constexpr double kXyzToSrgb[9] = {
         3.2404542, -1.5371385, -0.4985314,
        -0.9692660,  1.8760108,  0.0415560,
         0.0556434, -0.2040259,  1.0572252
    };
    mul3x3(kXyzToSrgb, wbCamToXyz, camToSrgb_.data());

    // Normalize each row so neutral (1, 1, 1) maps exactly to (1, 1, 1)
    for (int r = 0; r < 3; ++r) {
        double sum = camToSrgb_[r * 3 + 0] + camToSrgb_[r * 3 + 1] + camToSrgb_[r * 3 + 2];
        if (std::abs(sum) < 1e-9) return;
        camToSrgb_[r * 3 + 0] /= sum;
        camToSrgb_[r * 3 + 1] /= sum;
        camToSrgb_[r * 3 + 2] /= sum;
    }

    hasColorMatrix_ = true;
}

// ════════════════════════════════════════════════════════════════════════════
// Thumbnail extraction
// ════════════════════════════════════════════════════════════════════════════

bool Decoder::isValidJpegRange(size_t offset, size_t& outLen) const
{
    if (offset + 4 > fileData_.size()) return false;
    if (fileData_[offset] != 0xFF || fileData_[offset + 1] != 0xD8 || fileData_[offset + 2] != 0xFF)
        return false;

    // Walk JPEG markers from SOI to SOS/EOI so random pixel bytes cannot match
    size_t pos = offset + 2;
    bool sawHeader = false;
    while (pos + 1 < fileData_.size()) {
        if (fileData_[pos] != 0xFF) return false;
        while (pos < fileData_.size() && fileData_[pos] == 0xFF) ++pos;
        if (pos >= fileData_.size()) return false;

        uint8_t marker = fileData_[pos++];
        if (marker == 0xD9) { // EOI
            outLen = pos - offset;
            return sawHeader && outLen > 128;
        }
        if (marker == 0x00 || (marker >= 0xD0 && marker <= 0xD7)) {
            continue;
        }
        if (marker == 0xC0 || marker == 0xC2 || marker == 0xE0 || marker == 0xE1 || marker == 0xDB) {
            sawHeader = true;
        }
        if (pos + 2 > fileData_.size()) return false;
        uint16_t segLen = (static_cast<uint16_t>(fileData_[pos]) << 8) | fileData_[pos + 1];
        if (segLen < 2 || pos + segLen > fileData_.size()) return false;
        pos += segLen;

        if (marker == 0xDA) { // SOS: scan entropy stream for real EOI (FF D9)
            if (!sawHeader) return false;
            while (pos + 1 < fileData_.size()) {
                if (fileData_[pos] == 0xFF) {
                    uint8_t next = fileData_[pos + 1];
                    if (next == 0xD9) {
                        outLen = (pos + 2) - offset;
                        return true;
                    }
                    if (next == 0x00 || (next >= 0xD0 && next <= 0xD7)) {
                        pos += 2;
                        continue;
                    }
                }
                ++pos;
            }
            return false;
        }
    }
    return false;
}

std::vector<uint8_t> Decoder::readIFDRgbThumbnail(const IFD& ifd)
{
    uint32_t w   = ifd.has(Tag::ImageWidth)  ? readScalarU32(ifd.get(Tag::ImageWidth))  : 0;
    uint32_t h   = ifd.has(Tag::ImageHeight) ? readScalarU32(ifd.get(Tag::ImageHeight)) : 0;
    uint32_t spp = ifd.has(Tag::SamplesPerPixel) ? readScalarU32(ifd.get(Tag::SamplesPerPixel)) : 1;
    uint32_t comp = ifd.has(Tag::Compression) ? readScalarU32(ifd.get(Tag::Compression)) : 1;
    uint32_t photo = ifd.has(Tag::PhotometricInterp) ? readScalarU32(ifd.get(Tag::PhotometricInterp)) : 0;
    uint32_t bps = 8;
    if (ifd.has(Tag::BitsPerSample)) {
        auto v = readShortArray(ifd.get(Tag::BitsPerSample));
        if (!v.empty()) bps = v[0];
    }

    if (w == 0 || h == 0 || comp != 1 || photo != 2 || spp != 3 || bps != 8) return {};
    if (!ifd.has(Tag::StripOffsets) || !ifd.has(Tag::StripByteCounts)) return {};

    auto offsets = readLongArray(ifd.get(Tag::StripOffsets));
    auto counts  = readLongArray(ifd.get(Tag::StripByteCounts));
    size_t expected = static_cast<size_t>(w) * h * 3;
    std::vector<uint8_t> rgb;
    rgb.reserve(expected);

    for (size_t i = 0; i < offsets.size() && rgb.size() < expected; ++i) {
        size_t off = offsets[i];
        size_t cnt = (i < counts.size()) ? counts[i] : 0;
        if (off + cnt > fileData_.size()) return {};
        size_t take = std::min(cnt, expected - rgb.size());
        rgb.insert(rgb.end(), fileData_.begin() + off, fileData_.begin() + off + take);
    }
    if (rgb.size() != expected) return {};

    return JpegWriter::encodeRgbToJpeg(rgb.data(), w, h, 90);
}

std::vector<uint8_t> Decoder::extractThumbnail()
{
    if (!parsed_) return {};

    // 1. Direct JPEGInterchange offset/length (if pointing to a real JPEG)
    if (meta_.thumbOffset > 0 && meta_.thumbLength > 0) {
        size_t off = meta_.thumbOffset;
        size_t len = meta_.thumbLength;
        if (off + len <= fileData_.size() &&
            fileData_[off] == 0xFF && fileData_[off + 1] == 0xD8) {
            return std::vector<uint8_t>(fileData_.begin() + off,
                                        fileData_.begin() + off + len);
        }
    }

    // 2. Check IFDs for JPEG-compressed preview strips (Compression == 6 or 7)
    for (const auto& ifd : allIFDs_) {
        uint32_t comp = ifd.has(Tag::Compression) ? readScalarU32(ifd.get(Tag::Compression)) : 1;
        uint32_t subType = ifd.has(Tag::NewSubfileType) ? readScalarU32(ifd.get(Tag::NewSubfileType)) : 0;
        if ((comp == 6 || comp == 7) && (subType == 1 || ifd.has(Tag::StripOffsets))) {
            if (ifd.has(Tag::StripOffsets) && ifd.has(Tag::StripByteCounts)) {
                auto offs = readLongArray(ifd.get(Tag::StripOffsets));
                auto cnts = readLongArray(ifd.get(Tag::StripByteCounts));
                if (!offs.empty() && !cnts.empty()) {
                    size_t off = offs[0];
                    size_t cnt = cnts[0];
                    if (off + cnt <= fileData_.size() &&
                        cnt >= 4 && fileData_[off] == 0xFF && fileData_[off + 1] == 0xD8) {
                        return std::vector<uint8_t>(fileData_.begin() + off,
                                                    fileData_.begin() + off + cnt);
                    }
                }
            }
        }
    }

    // 3. Uncompressed RGB thumbnail IFD (e.g. Leica M8 DNG IFD0 320x240 RGB preview)
    for (const auto& ifd : allIFDs_) {
        uint32_t photo = ifd.has(Tag::PhotometricInterp) ? readScalarU32(ifd.get(Tag::PhotometricInterp)) : 0;
        uint32_t subType = ifd.has(Tag::NewSubfileType) ? readScalarU32(ifd.get(Tag::NewSubfileType)) : 0;
        uint32_t w = ifd.has(Tag::ImageWidth) ? readScalarU32(ifd.get(Tag::ImageWidth)) : 0;
        if (photo == 2 && (subType == 1 || w <= 1024)) {
            auto jpeg = readIFDRgbThumbnail(ifd);
            if (!jpeg.empty()) return jpeg;
        }
    }

    // 4. Validated embedded JPEG scan before raw pixel strips
    size_t rawStart = fileData_.size();
    if (rawIFD_.has(Tag::StripOffsets)) {
        auto offs = readLongArray(rawIFD_.get(Tag::StripOffsets));
        if (!offs.empty() && offs[0] < rawStart) rawStart = offs[0];
    } else if (rawIFD_.has(Tag::TileOffsets)) {
        auto offs = readLongArray(rawIFD_.get(Tag::TileOffsets));
        if (!offs.empty() && offs[0] < rawStart) rawStart = offs[0];
    }

    for (size_t i = 0; i + 4 < rawStart; ++i) {
        if (fileData_[i] == 0xFF && fileData_[i + 1] == 0xD8 && fileData_[i + 2] == 0xFF) {
            size_t jpegLen = 0;
            if (isValidJpegRange(i, jpegLen)) {
                return std::vector<uint8_t>(fileData_.begin() + i,
                                            fileData_.begin() + i + jpegLen);
            }
        }
    }

    return {};
}

// ════════════════════════════════════════════════════════════════════════════
// RAW pixel reading
// ════════════════════════════════════════════════════════════════════════════

void Decoder::unpack12bit(const uint8_t* src, size_t srcLen,
                          uint16_t* dst, size_t dstCount)
{
    size_t di = 0;
    size_t si = 0;
    for (; si + 2 < srcLen && di + 1 < dstCount; si += 3) {
        dst[di++] = (static_cast<uint16_t>(src[si]) << 4) | (src[si + 1] >> 4);
        dst[di++] = (static_cast<uint16_t>(src[si + 1] & 0x0F) << 8) | src[si + 2];
    }
    if (si + 1 < srcLen && di < dstCount) {
        dst[di++] = (static_cast<uint16_t>(src[si]) << 4) | (src[si + 1] >> 4);
    }
}

void Decoder::unpack14bit(const uint8_t* src, size_t srcLen,
                          uint16_t* dst, size_t dstCount)
{
    size_t di = 0;
    for (size_t si = 0; si + 6 < srcLen && di + 3 < dstCount; si += 7) {
        dst[di++] = (static_cast<uint16_t>(src[si]) << 6) | (src[si + 1] >> 2);
        dst[di++] = (static_cast<uint16_t>(src[si + 1] & 0x03) << 12) | (src[si + 2] << 4) | (src[si + 3] >> 4);
        dst[di++] = (static_cast<uint16_t>(src[si + 3] & 0x0F) << 10) | (src[si + 4] << 2) | (src[si + 5] >> 6);
        dst[di++] = (static_cast<uint16_t>(src[si + 5] & 0x3F) << 8)  |  src[si + 6];
    }
}

std::vector<uint16_t> Decoder::readStrips(const IFD& ifd, uint32_t w, uint32_t h, uint32_t bps)
{
    std::vector<uint16_t> plane(static_cast<size_t>(w) * h, 0);

    if (!ifd.has(Tag::StripOffsets) || !ifd.has(Tag::StripByteCounts)) return plane;

    auto offsets    = readLongArray(ifd.get(Tag::StripOffsets));
    auto byteCounts = readLongArray(ifd.get(Tag::StripByteCounts));

    uint32_t rowsPerStrip = ifd.has(Tag::RowsPerStrip)
        ? readScalarU32(ifd.get(Tag::RowsPerStrip))
        : h;
    if (rowsPerStrip == 0) rowsPerStrip = h;

    size_t pixelIndex = 0;
    for (size_t si = 0; si < offsets.size() && pixelIndex < plane.size(); ++si) {
        size_t stripOff  = offsets[si];
        size_t stripSize = (si < byteCounts.size()) ? byteCounts[si] : 0;
        if (stripOff + stripSize > fileData_.size()) break;

        const uint8_t* src = fileData_.data() + stripOff;
        uint32_t rows = std::min(rowsPerStrip,
                                 h - static_cast<uint32_t>(pixelIndex / w));
        size_t pixCount = std::min(static_cast<size_t>(w) * rows, plane.size() - pixelIndex);

        if (bps == 8) {
            size_t count = std::min(pixCount, stripSize);
            for (size_t p = 0; p < count; ++p) {
                plane[pixelIndex + p] = src[p];
            }
            pixelIndex += pixCount;
        } else if (bps == 12) {
            unpack12bit(src, stripSize, plane.data() + pixelIndex, pixCount);
            pixelIndex += pixCount;
        } else if (bps == 14) {
            unpack14bit(src, stripSize, plane.data() + pixelIndex, pixCount);
            pixelIndex += pixCount;
        } else {
            // 16-bit (or fallback)
            size_t count = std::min(pixCount, stripSize / 2);
            for (size_t p = 0; p < count; ++p) {
                plane[pixelIndex + p] = read16(stripOff + p * 2);
            }
            pixelIndex += pixCount;
        }
    }
    return plane;
}

std::vector<uint16_t> Decoder::readTiles(const IFD& ifd, uint32_t w, uint32_t h, uint32_t bps)
{
    std::vector<uint16_t> plane(static_cast<size_t>(w) * h, 0);

    if (!ifd.has(Tag::TileOffsets) || !ifd.has(Tag::TileByteCounts)) return plane;
    if (!ifd.has(Tag::TileWidth)   || !ifd.has(Tag::TileLength))     return plane;

    uint32_t tileW = readScalarU32(ifd.get(Tag::TileWidth));
    uint32_t tileH = readScalarU32(ifd.get(Tag::TileLength));
    if (tileW == 0 || tileH == 0) return plane;

    auto offsets    = readLongArray(ifd.get(Tag::TileOffsets));
    auto byteCounts = readLongArray(ifd.get(Tag::TileByteCounts));

    uint32_t tilesX = (w + tileW - 1) / tileW;
    uint32_t tilesY = (h + tileH - 1) / tileH;

    for (uint32_t ty = 0; ty < tilesY; ++ty) {
        for (uint32_t tx = 0; tx < tilesX; ++tx) {
            size_t idx = static_cast<size_t>(ty) * tilesX + tx;
            if (idx >= offsets.size()) continue;

            size_t tileOff  = offsets[idx];
            size_t tileSize = (idx < byteCounts.size()) ? byteCounts[idx] : 0;
            if (tileOff + tileSize > fileData_.size()) continue;

            const uint8_t* src = fileData_.data() + tileOff;
            size_t pixCount = static_cast<size_t>(tileW) * tileH;
            std::vector<uint16_t> tileBuf(pixCount, 0);

            if (bps == 8) {
                size_t count = std::min(pixCount, tileSize);
                for (size_t p = 0; p < count; ++p) tileBuf[p] = src[p];
            } else if (bps == 12) {
                unpack12bit(src, tileSize, tileBuf.data(), pixCount);
            } else if (bps == 14) {
                unpack14bit(src, tileSize, tileBuf.data(), pixCount);
            } else {
                size_t count = std::min(pixCount, tileSize / 2);
                for (size_t p = 0; p < count; ++p) {
                    tileBuf[p] = read16(tileOff + p * 2);
                }
            }

            uint32_t dstX = tx * tileW;
            uint32_t dstY = ty * tileH;
            for (uint32_t row = 0; row < tileH; ++row) {
                uint32_t y = dstY + row;
                if (y >= h) break;
                for (uint32_t col = 0; col < tileW; ++col) {
                    uint32_t x = dstX + col;
                    if (x >= w) break;
                    plane[static_cast<size_t>(y) * w + x] =
                        tileBuf[static_cast<size_t>(row) * tileW + col];
                }
            }
        }
    }
    return plane;
}

std::vector<uint16_t> Decoder::readRawPlane()
{
    const IFD& ifd = rawIFD_;
    uint32_t w   = meta_.width;
    uint32_t h   = meta_.height;
    uint32_t bps = meta_.bitsPerSample ? meta_.bitsPerSample : 14;

    std::vector<uint16_t> plane = ifd.has(Tag::TileOffsets)
        ? readTiles(ifd, w, h, bps)
        : readStrips(ifd, w, h, bps);

    if (!linTable_.empty()) {
        size_t maxIdx = linTable_.size() - 1;
        for (uint16_t& v : plane) {
            v = linTable_[std::min<size_t>(v, maxIdx)];
        }
    }

    return plane;
}

RgbImage Decoder::decodeRgbIFD(const IFD& ifd, uint32_t w, uint32_t h, uint32_t bps, uint32_t spp)
{
    RgbImage img;
    if (spp < 3) return img;
    if (!ifd.has(Tag::StripOffsets) || !ifd.has(Tag::StripByteCounts)) return img;

    auto offsets = readLongArray(ifd.get(Tag::StripOffsets));
    auto counts  = readLongArray(ifd.get(Tag::StripByteCounts));

    img.width  = w;
    img.height = h;
    img.pixels.resize(static_cast<size_t>(w) * h * 3, 0);

    size_t totalPixels = static_cast<size_t>(w) * h;
    size_t pixIdx = 0;

    for (size_t si = 0; si < offsets.size() && pixIdx < totalPixels; ++si) {
        size_t off = offsets[si];
        size_t cnt = (si < counts.size()) ? counts[si] : 0;
        if (off + cnt > fileData_.size()) break;

        if (bps == 8) {
            size_t availPixels = cnt / spp;
            size_t take = std::min(availPixels, totalPixels - pixIdx);
            for (size_t p = 0; p < take; ++p) {
                size_t srcOff = off + p * spp;
                size_t dstOff = (pixIdx + p) * 3;
                img.pixels[dstOff + 0] = fileData_[srcOff + 0];
                img.pixels[dstOff + 1] = fileData_[srcOff + 1];
                img.pixels[dstOff + 2] = fileData_[srcOff + 2];
            }
            pixIdx += take;
        } else if (bps == 16) {
            size_t availPixels = cnt / (spp * 2);
            size_t take = std::min(availPixels, totalPixels - pixIdx);
            for (size_t p = 0; p < take; ++p) {
                size_t srcOff = off + p * spp * 2;
                size_t dstOff = (pixIdx + p) * 3;
                img.pixels[dstOff + 0] = static_cast<uint8_t>(read16(srcOff + 0) >> 8);
                img.pixels[dstOff + 1] = static_cast<uint8_t>(read16(srcOff + 2) >> 8);
                img.pixels[dstOff + 2] = static_cast<uint8_t>(read16(srcOff + 4) >> 8);
            }
            pixIdx += take;
        } else {
            error_ = "Unsupported RGB BitsPerSample: " + std::to_string(bps);
            return {};
        }
    }

    return img;
}

// ════════════════════════════════════════════════════════════════════════════
// Bilinear debayer
// ════════════════════════════════════════════════════════════════════════════

RgbImage Decoder::debayer(const std::vector<uint16_t>& raw, uint32_t w, uint32_t h)
{
    RgbImage img;
    if (w < 2 || h < 2) {
        error_ = "Image dimensions too small to debayer";
        return img;
    }

    img.width  = w;
    img.height = h;
    img.pixels.resize(static_cast<size_t>(w) * h * 3, 0);

    const BayerPattern& bp = meta_.bayerPattern;
    uint32_t wl = meta_.whiteLevel ? meta_.whiteLevel : 4095;
    uint32_t bl = meta_.blackLevel;
    int64_t rangeSigned = static_cast<int64_t>(wl) - static_cast<int64_t>(bl);
    float range = (rangeSigned > 0) ? static_cast<float>(rangeSigned) : 1.0f;

    std::vector<float> fR(static_cast<size_t>(w) * h, 0.f);
    std::vector<float> fG(static_cast<size_t>(w) * h, 0.f);
    std::vector<float> fB(static_cast<size_t>(w) * h, 0.f);

    auto bayerColor = [&](uint32_t col, uint32_t row) -> CFAColor {
        return bp.grid[row & 1][col & 1];
    };

    auto norm = [&](uint16_t rawVal) -> float {
        float v = (static_cast<float>(rawVal) - static_cast<float>(bl)) / range;
        return std::max(0.f, std::min(1.f, v));
    };

    auto sampleMirrored = [&](int32_t col, int32_t row) -> float {
        if (col < 0) col = 1;
        else if (col >= static_cast<int32_t>(w)) col = static_cast<int32_t>(w) - 2;
        if (row < 0) row = 1;
        else if (row >= static_cast<int32_t>(h)) row = static_cast<int32_t>(h) - 2;
        return norm(raw[static_cast<size_t>(row) * w + static_cast<size_t>(col)]);
    };

    // Interior pixels (fast direct indexing)
    for (uint32_t y = 1; y + 1 < h; ++y) {
        for (uint32_t x = 1; x + 1 < w; ++x) {
            size_t idx = static_cast<size_t>(y) * w + x;
            CFAColor c = bayerColor(x, y);

            float r = 0, g = 0, b = 0;
            if (c == CFAColor::Red) {
                r = norm(raw[idx]);
                g = (norm(raw[idx - 1]) + norm(raw[idx + 1]) +
                     norm(raw[idx - w]) + norm(raw[idx + w])) * 0.25f;
                b = (norm(raw[idx - w - 1]) + norm(raw[idx - w + 1]) +
                     norm(raw[idx + w - 1]) + norm(raw[idx + w + 1])) * 0.25f;
            } else if (c == CFAColor::Blue) {
                b = norm(raw[idx]);
                g = (norm(raw[idx - 1]) + norm(raw[idx + 1]) +
                     norm(raw[idx - w]) + norm(raw[idx + w])) * 0.25f;
                r = (norm(raw[idx - w - 1]) + norm(raw[idx - w + 1]) +
                     norm(raw[idx + w - 1]) + norm(raw[idx + w + 1])) * 0.25f;
            } else {
                g = norm(raw[idx]);
                if (bayerColor(x - 1, y) == CFAColor::Red) {
                    r = (norm(raw[idx - 1]) + norm(raw[idx + 1])) * 0.5f;
                    b = (norm(raw[idx - w]) + norm(raw[idx + w])) * 0.5f;
                } else {
                    b = (norm(raw[idx - 1]) + norm(raw[idx + 1])) * 0.5f;
                    r = (norm(raw[idx - w]) + norm(raw[idx + w])) * 0.5f;
                }
            }

            fR[idx] = r;
            fG[idx] = g;
            fB[idx] = b;
        }
    }

    // Border pixels (parity-preserving mirrored coordinates so there is no black border)
    auto debayerBorder = [&](uint32_t x, uint32_t y) {
        size_t idx = static_cast<size_t>(y) * w + x;
        int32_t ix = static_cast<int32_t>(x);
        int32_t iy = static_cast<int32_t>(y);
        CFAColor c = bayerColor(x, y);

        float r = 0, g = 0, b = 0;
        if (c == CFAColor::Red) {
            r = norm(raw[idx]);
            g = (sampleMirrored(ix - 1, iy) + sampleMirrored(ix + 1, iy) +
                 sampleMirrored(ix, iy - 1) + sampleMirrored(ix, iy + 1)) * 0.25f;
            b = (sampleMirrored(ix - 1, iy - 1) + sampleMirrored(ix + 1, iy - 1) +
                 sampleMirrored(ix - 1, iy + 1) + sampleMirrored(ix + 1, iy + 1)) * 0.25f;
        } else if (c == CFAColor::Blue) {
            b = norm(raw[idx]);
            g = (sampleMirrored(ix - 1, iy) + sampleMirrored(ix + 1, iy) +
                 sampleMirrored(ix, iy - 1) + sampleMirrored(ix, iy + 1)) * 0.25f;
            r = (sampleMirrored(ix - 1, iy - 1) + sampleMirrored(ix + 1, iy - 1) +
                 sampleMirrored(ix - 1, iy + 1) + sampleMirrored(ix + 1, iy + 1)) * 0.25f;
        } else {
            g = norm(raw[idx]);
            if (bayerColor(x ^ 1u, y) == CFAColor::Red) {
                r = (sampleMirrored(ix - 1, iy) + sampleMirrored(ix + 1, iy)) * 0.5f;
                b = (sampleMirrored(ix, iy - 1) + sampleMirrored(ix, iy + 1)) * 0.5f;
            } else {
                b = (sampleMirrored(ix - 1, iy) + sampleMirrored(ix + 1, iy)) * 0.5f;
                r = (sampleMirrored(ix, iy - 1) + sampleMirrored(ix, iy + 1)) * 0.5f;
            }
        }
        fR[idx] = r;
        fG[idx] = g;
        fB[idx] = b;
    };

    for (uint32_t x = 0; x < w; ++x) {
        debayerBorder(x, 0);
        debayerBorder(x, h - 1);
    }
    for (uint32_t y = 1; y + 1 < h; ++y) {
        debayerBorder(0, y);
        debayerBorder(w - 1, y);
    }

    applyWhiteBalance(fR, fG, fB);

    // Clip to [0, 1] after WB to prevent saturated highlights from turning magenta in the color matrix
    for (size_t i = 0; i < fR.size(); ++i) {
        fR[i] = std::max(0.f, std::min(1.f, fR[i]));
        fG[i] = std::max(0.f, std::min(1.f, fG[i]));
        fB[i] = std::max(0.f, std::min(1.f, fB[i]));
    }

    if (hasColorMatrix_) {
        applyColorMatrix(fR, fG, fB);
    }

    gammaTonemap(fR);
    gammaTonemap(fG);
    gammaTonemap(fB);

    for (size_t i = 0; i < static_cast<size_t>(w) * h; ++i) {
        img.pixels[i * 3 + 0] = static_cast<uint8_t>(std::lround(std::max(0.f, std::min(fR[i], 1.f)) * 255.f));
        img.pixels[i * 3 + 1] = static_cast<uint8_t>(std::lround(std::max(0.f, std::min(fG[i], 1.f)) * 255.f));
        img.pixels[i * 3 + 2] = static_cast<uint8_t>(std::lround(std::max(0.f, std::min(fB[i], 1.f)) * 255.f));
    }

    return img;
}

void Decoder::applyWhiteBalance(std::vector<float>& r,
                                std::vector<float>& g,
                                std::vector<float>& b)
{
    float rm = static_cast<float>(meta_.wb.r);
    float gm = static_cast<float>(meta_.wb.g);
    float bm = static_cast<float>(meta_.wb.b);

    if (gm == 0.f) gm = 1.f;
    float nr = rm / gm;
    float nb = bm / gm;

    for (size_t i = 0; i < r.size(); ++i) {
        r[i] *= nr;
        b[i] *= nb;
    }
}

void Decoder::applyColorMatrix(std::vector<float>& r,
                               std::vector<float>& g,
                               std::vector<float>& b)
{
    const float m0 = static_cast<float>(camToSrgb_[0]);
    const float m1 = static_cast<float>(camToSrgb_[1]);
    const float m2 = static_cast<float>(camToSrgb_[2]);
    const float m3 = static_cast<float>(camToSrgb_[3]);
    const float m4 = static_cast<float>(camToSrgb_[4]);
    const float m5 = static_cast<float>(camToSrgb_[5]);
    const float m6 = static_cast<float>(camToSrgb_[6]);
    const float m7 = static_cast<float>(camToSrgb_[7]);
    const float m8 = static_cast<float>(camToSrgb_[8]);

    for (size_t i = 0; i < r.size(); ++i) {
        float cr = r[i], cg = g[i], cb = b[i];
        r[i] = std::max(0.f, std::min(1.f, m0 * cr + m1 * cg + m2 * cb));
        g[i] = std::max(0.f, std::min(1.f, m3 * cr + m4 * cg + m5 * cb));
        b[i] = std::max(0.f, std::min(1.f, m6 * cr + m7 * cg + m8 * cb));
    }
}

void Decoder::gammaTonemap(std::vector<float>& ch)
{
    for (float& v : ch) {
        if (v <= 0.f) { v = 0.f; continue; }
        if (v >= 1.f) { v = 1.f; continue; }
        v = (v <= 0.0031308f)
            ? v * 12.92f
            : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Top-level decode
// ════════════════════════════════════════════════════════════════════════════

RgbImage Decoder::decode()
{
    if (!parsed_) {
        if (error_.empty()) error_ = "No file opened";
        return {};
    }
    if (meta_.width == 0 || meta_.height == 0) {
        error_ = "Invalid image dimensions";
        return {};
    }
    if (compression_ != 1) {
        error_ = "Unsupported RAW compression type: " + std::to_string(compression_);
        return {};
    }

    if (samplesPerPixel_ >= 3 && photometric_ == 2) {
        return decodeRgbIFD(rawIFD_, meta_.width, meta_.height, meta_.bitsPerSample, samplesPerPixel_);
    }

    auto rawPlane = readRawPlane();
    if (rawPlane.empty()) return {};
    return debayer(rawPlane, meta_.width, meta_.height);
}
