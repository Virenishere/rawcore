#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

// ─── IFD Tag constants ──────────────────────────────────────────────────────
namespace Tag {
    static constexpr uint16_t NewSubfileType     = 0x00FE;
    static constexpr uint16_t ImageWidth         = 0x0100;
    static constexpr uint16_t ImageHeight        = 0x0101;
    static constexpr uint16_t BitsPerSample      = 0x0102;
    static constexpr uint16_t Compression        = 0x0103;
    static constexpr uint16_t PhotometricInterp  = 0x0106;
    static constexpr uint16_t Make               = 0x010F;
    static constexpr uint16_t Model              = 0x0110;
    static constexpr uint16_t StripOffsets       = 0x0111;
    static constexpr uint16_t SamplesPerPixel    = 0x0115;
    static constexpr uint16_t RowsPerStrip       = 0x0116;
    static constexpr uint16_t StripByteCounts    = 0x0117;
    static constexpr uint16_t TileWidth          = 0x0142;
    static constexpr uint16_t TileLength         = 0x0143;
    static constexpr uint16_t TileOffsets        = 0x0144;
    static constexpr uint16_t TileByteCounts     = 0x0145;
    static constexpr uint16_t SubIFDs            = 0x014A;
    static constexpr uint16_t JPEGInterchange    = 0x0201;   // embedded JPEG offset
    static constexpr uint16_t JPEGInterchangeLen = 0x0202;
    static constexpr uint16_t CFARepeatPatternDim= 0x828D;
    static constexpr uint16_t CFAPattern         = 0x828E;
    static constexpr uint16_t ExposureTime       = 0x829A;
    static constexpr uint16_t FNumber            = 0x829D;
    static constexpr uint16_t ExifIFD            = 0x8769;
    static constexpr uint16_t ISOSpeedRatings    = 0x8827;
    static constexpr uint16_t FocalLength        = 0x920A;
    static constexpr uint16_t ExifCFAPattern     = 0xA302;
    static constexpr uint16_t WhiteBalance       = 0xA414;
    static constexpr uint16_t DNGVersion         = 0xC612;   // DNG
    static constexpr uint16_t LinearizationTable = 0xC618;   // DNG
    static constexpr uint16_t BlackLevelRepeatDim= 0xC619;   // DNG
    static constexpr uint16_t BlackLevel         = 0xC61A;   // DNG
    static constexpr uint16_t WhiteLevel         = 0xC61D;   // DNG
    static constexpr uint16_t DefaultCropOrigin  = 0xC61F;   // DNG
    static constexpr uint16_t DefaultCropSize    = 0xC620;   // DNG
    static constexpr uint16_t ColorMatrix1       = 0xC621;   // DNG
    static constexpr uint16_t ColorMatrix2       = 0xC622;   // DNG
    static constexpr uint16_t AsShotNeutral      = 0xC628;   // DNG
    static constexpr uint16_t ActiveArea         = 0xC68D;   // DNG
}

// ─── TIFF data types ────────────────────────────────────────────────────────
enum class TiffType : uint16_t {
    BYTE = 1, ASCII = 2, SHORT = 3, LONG = 4, RATIONAL = 5,
    SBYTE = 6, UNDEFINED = 7, SSHORT = 8, SLONG = 9, SRATIONAL = 10,
    FLOAT = 11, DOUBLE = 12, LONG8 = 16
};

// ─── A single IFD entry ─────────────────────────────────────────────────────
struct IFDEntry {
    uint16_t tag = 0;
    TiffType type = TiffType::BYTE;
    uint32_t count = 0;
    uint64_t valueOffset = 0;       // 4-byte field decoded with file endianness
    uint8_t  inlineBytes[4] = {};   // raw 4 bytes as stored in file

    // Resolved scalar helpers (prefer Decoder::readScalarU32 for endian-safe SHORT/BYTE)
    uint32_t asLong()  const { return static_cast<uint32_t>(valueOffset); }
    uint16_t asShort() const { return static_cast<uint16_t>(valueOffset); }
};

// ─── Parsed IFD ─────────────────────────────────────────────────────────────
struct IFD {
    std::unordered_map<uint16_t, IFDEntry> entries;
    uint32_t nextIFDOffset = 0;
    bool has(uint16_t tag) const { return entries.count(tag) > 0; }
    const IFDEntry& get(uint16_t tag) const { return entries.at(tag); }
};

// ─── CFA Bayer pattern ──────────────────────────────────────────────────────
enum class CFAColor : uint8_t { Red = 0, Green = 1, Blue = 2 };
struct BayerPattern {
    CFAColor grid[2][2] = {
        { CFAColor::Red,   CFAColor::Green },
        { CFAColor::Green, CFAColor::Blue  }
    };
};

// ─── White balance multipliers ───────────────────────────────────────────────
struct WhiteBalanceMul {
    double r = 1.0, g = 1.0, b = 1.0;
};

// ─── Metadata bag ───────────────────────────────────────────────────────────
struct RawMetadata {
    // Image geometry
    uint32_t width  = 0;
    uint32_t height = 0;
    uint32_t bitsPerSample = 0;

    // Camera info
    std::string make;
    std::string model;

    // Exposure
    double exposureTime = 0.0;   // seconds
    double fNumber      = 0.0;
    int    iso          = 0;
    double focalLength  = 0.0;   // mm

    // Sensor
    BayerPattern bayerPattern;
    uint32_t blackLevel = 0;
    uint32_t whiteLevel = 0;
    WhiteBalanceMul wb;

    // Thumbnail
    uint32_t thumbOffset = 0;
    uint32_t thumbLength = 0;
};

// ─── Decoded RGB image ───────────────────────────────────────────────────────
struct RgbImage {
    uint32_t width  = 0;
    uint32_t height = 0;
    std::vector<uint8_t> pixels; // interleaved RGB, 8-bit per channel
};

// ─── Main Decoder ────────────────────────────────────────────────────────────
class Decoder {
public:
    Decoder() = default;
    ~Decoder() = default;

    // Open and parse a RAW file. Returns false on error.
    bool open(const std::string& path);

    // Return parsed metadata.
    const RawMetadata& metadata() const { return meta_; }

    // Extract embedded JPEG thumbnail (raw bytes). Empty if unavailable.
    std::vector<uint8_t> extractThumbnail();

    // Decode the full RAW image to an 8-bit RGB raster.
    RgbImage decode();

    // Human-readable last error.
    const std::string& lastError() const { return error_; }

private:
    // ── File I/O ──
    std::vector<uint8_t> fileData_;
    bool littleEndian_ = true;
    std::string error_;

    // ── Parse state ──
    RawMetadata meta_;
    IFD mainIFD_;
    IFD rawIFD_;     // IFD / SubIFD that holds the actual image data
    std::vector<IFD> allIFDs_; // mainIFD_, chained IFDs, and SubIFDs
    bool parsed_ = false;

    // ── RAW decoding state ──
    uint32_t compression_ = 1;
    uint32_t samplesPerPixel_ = 1;
    uint32_t photometric_ = 32803;
    std::vector<uint16_t> linTable_;
    std::array<double, 9> camToSrgb_{};
    bool hasColorMatrix_ = false;

    // ── Readers ──
    uint8_t  read8 (size_t off) const;
    uint16_t read16(size_t off) const;
    uint32_t read32(size_t off) const;
    int32_t  readS32(size_t off) const;
    double   readRational(size_t off) const;
    double   readSRational(size_t off) const;

    // ── TIFF parser ──
    bool parseTiff();
    IFD  parseIFD(size_t offset);
    uint32_t readScalarU32(const IFDEntry& e) const;
    std::string readAscii(const IFDEntry& e) const;
    std::vector<uint8_t>  readByteArray(const IFDEntry& e) const;
    std::vector<uint16_t> readShortArray(const IFDEntry& e) const;
    std::vector<uint32_t> readLongArray(const IFDEntry& e) const;
    std::vector<double>   readRationalArray(const IFDEntry& e) const;
    std::vector<double>   readSRationalArray(const IFDEntry& e) const;

    // ── Metadata extraction ──
    void populateMetadata();
    void parseExifIFD(size_t offset);
    bool parseCFAPattern(const IFD& ifd);
    void guessBayerPattern();
    void buildColorMatrix(const IFD& ifd);

    // ── Thumbnail helpers ──
    std::vector<uint8_t> readIFDRgbThumbnail(const IFD& ifd);
    bool isValidJpegRange(size_t offset, size_t& outLen) const;

    // ── RAW & RGB pixel reading ──
    std::vector<uint16_t> readRawPlane();
    std::vector<uint16_t> readStrips(const IFD& ifd, uint32_t w, uint32_t h, uint32_t bps);
    std::vector<uint16_t> readTiles (const IFD& ifd, uint32_t w, uint32_t h, uint32_t bps);
    RgbImage decodeRgbIFD(const IFD& ifd, uint32_t w, uint32_t h, uint32_t bps, uint32_t spp);
    void unpack12bit(const uint8_t* src, size_t srcLen, uint16_t* dst, size_t dstCount);
    void unpack14bit(const uint8_t* src, size_t srcLen, uint16_t* dst, size_t dstCount);

    // ── Debayer (bilinear) ──
    RgbImage debayer(const std::vector<uint16_t>& raw, uint32_t w, uint32_t h);

    // ── Post-processing ──
    void applyWhiteBalance(std::vector<float>& r,
                           std::vector<float>& g,
                           std::vector<float>& b);
    void applyColorMatrix(std::vector<float>& r,
                          std::vector<float>& g,
                          std::vector<float>& b);
    void gammaTonemap(std::vector<float>& ch);
};
