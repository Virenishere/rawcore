#include <napi.h>
#include "decoder.h"

// ─── Forward declarations from each translation unit ────────────────────────
namespace MetadataExports  { void Register(Napi::Object& exports); }
namespace ThumbnailExports { void Register(Napi::Object& exports); }

// ─────────────────────────────────────────────────────────────────────────────
// decode(filePath: string) → { width, height, data: Buffer }
//
// Full RAW → demosaiced 8-bit sRGB decode.
// `data` is a flat Buffer of (width × height × 3) bytes, RGB interleaved.
// ─────────────────────────────────────────────────────────────────────────────

static Napi::Value Decode(const Napi::CallbackInfo& info)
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

    RgbImage img = dec.decode();
    if (img.pixels.empty()) {
        std::string msg = dec.lastError().empty() ? "Decode produced no pixels" : dec.lastError();
        Napi::Error::New(env, msg).ThrowAsJavaScriptException();
        return env.Null();
    }

    Napi::Object result = Napi::Object::New(env);
    result.Set("width",  Napi::Number::New(env, img.width));
    result.Set("height", Napi::Number::New(env, img.height));
    result.Set("data",
               Napi::Buffer<uint8_t>::Copy(env, img.pixels.data(), img.pixels.size()));

    return result;
}

// ─────────────────────────────────────────────────────────────────────────────
// Module init
// ─────────────────────────────────────────────────────────────────────────────

Napi::Object Init(Napi::Env env, Napi::Object exports)
{
    // Full decode
    exports.Set("decode", Napi::Function::New(env, Decode));

    // Metadata and thumbnail come from their own translation units
    MetadataExports::Register(exports);
    ThumbnailExports::Register(exports);

    return exports;
}

NODE_API_MODULE(rawcore, Init)