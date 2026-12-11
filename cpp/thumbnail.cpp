#include "decoder.h"
#include <napi.h>
#include <string>

// ─────────────────────────────────────────────────────────────────────────────
// extractThumbnail(filePath: string) → Buffer  (JPEG bytes)
//
// Returns a Node Buffer containing the embedded JPEG thumbnail, or an empty
// Buffer if none is found.
// ─────────────────────────────────────────────────────────────────────────────

Napi::Value ExtractThumbnail(const Napi::CallbackInfo& info)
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

    std::vector<uint8_t> jpeg = dec.extractThumbnail();

    if (jpeg.empty()) {
        // Return empty Buffer rather than null so callers can always .length check
        return Napi::Buffer<uint8_t>::New(env, 0);
    }

    // Copy into a Node Buffer owned by V8
    return Napi::Buffer<uint8_t>::Copy(env, jpeg.data(), jpeg.size());
}

// NOTE: No NODE_API_MODULE here. Only binding.cpp registers the module.
namespace ThumbnailExports {
    void Register(Napi::Object& exports) {
        exports.Set("extractThumbnail",
                    Napi::Function::New(exports.Env(), ExtractThumbnail));
    }
}