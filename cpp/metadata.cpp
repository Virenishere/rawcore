#include "decoder.h"
#include <napi.h>
#include <string>

// ─────────────────────────────────────────────────────────────────────────────
// readMetadata(filePath: string) → object
//
// Returns a plain JS object with all parsed metadata fields:
// {
//   width, height, bitsPerSample,
//   make, model,
//   exposureTime, fNumber, iso, focalLength,
//   blackLevel, whiteLevel,
//   whiteBalance: { r, g, b },
//   bayerPattern: "RGGB" | "BGGR" | "GRBG" | "GBRG",
//   thumbOffset, thumbLength
// }
// ─────────────────────────────────────────────────────────────────────────────

static std::string cfaColorName(CFAColor c)
{
    switch (c) {
        case CFAColor::Red:   return "R";
        case CFAColor::Blue:  return "B";
        default:              return "G";
    }
}

Napi::Value ReadMetadata(const Napi::CallbackInfo& info)
{
    Napi::Env env = info.Env();

    if (info.Length() < 1 || !info[0].IsString()) {
        Napi::TypeError::New(env, "Expected a file path string").ThrowAsJavaScriptException();
        return env.Null();
    }

    std::string path = info[0].As<Napi::String>().Utf8Value();

    Decoder dec;
    if (!dec.open(path)) {
        Napi::Error::New(env, dec.lastError()).ThrowAsJavaScriptException();
        return env.Null();
    }

    const RawMetadata& m = dec.metadata();

    Napi::Object obj = Napi::Object::New(env);

    // Geometry
    obj.Set("width",        Napi::Number::New(env, m.width));
    obj.Set("height",       Napi::Number::New(env, m.height));
    obj.Set("bitsPerSample",Napi::Number::New(env, m.bitsPerSample));

    // Camera
    obj.Set("make",  Napi::String::New(env, m.make));
    obj.Set("model", Napi::String::New(env, m.model));

    // Exposure
    obj.Set("exposureTime", Napi::Number::New(env, m.exposureTime));
    obj.Set("fNumber",      Napi::Number::New(env, m.fNumber));
    obj.Set("iso",          Napi::Number::New(env, m.iso));
    obj.Set("focalLength",  Napi::Number::New(env, m.focalLength));

    // Sensor levels
    obj.Set("blackLevel", Napi::Number::New(env, m.blackLevel));
    obj.Set("whiteLevel", Napi::Number::New(env, m.whiteLevel));

    // White balance
    Napi::Object wb = Napi::Object::New(env);
    wb.Set("r", Napi::Number::New(env, m.wb.r));
    wb.Set("g", Napi::Number::New(env, m.wb.g));
    wb.Set("b", Napi::Number::New(env, m.wb.b));
    obj.Set("whiteBalance", wb);

    // Bayer pattern string e.g. "RGGB"
    std::string pat =
        cfaColorName(m.bayerPattern.grid[0][0]) +
        cfaColorName(m.bayerPattern.grid[0][1]) +
        cfaColorName(m.bayerPattern.grid[1][0]) +
        cfaColorName(m.bayerPattern.grid[1][1]);
    obj.Set("bayerPattern", Napi::String::New(env, pat));

    // Thumbnail location
    obj.Set("thumbOffset", Napi::Number::New(env, m.thumbOffset));
    obj.Set("thumbLength", Napi::Number::New(env, m.thumbLength));

    return obj;
}

// NOTE: No NODE_API_MODULE here. Only binding.cpp registers the module.
namespace MetadataExports {
    void Register(Napi::Object& exports) {
        exports.Set("readMetadata",
                    Napi::Function::New(exports.Env(), ReadMetadata));
    }
}