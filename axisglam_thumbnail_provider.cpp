// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objidl.h>
#include <thumbcache.h>
#include <wincodec.h>
#include <wincrypt.h>
#include <string>
#include <vector>
#include <algorithm>
#include <new>

#pragma comment(lib, "Ole32.lib")
#pragma comment(lib, "Windowscodecs.lib")
#pragma comment(lib, "Crypt32.lib")
#pragma comment(lib, "Gdi32.lib")

namespace {

const CLSID CLSID_AxisGlamThumbnailProvider =
{0x2f45117c, 0x8e78, 0x4a78, {0xbf, 0x67, 0x2a, 0x2c, 0x7a, 0xba, 0xf0, 0x01}};

LONG g_dllRefCount = 0;

bool readAllBytes(IStream *stream, std::vector<BYTE> &out) {
    if (!stream) return false;
    LARGE_INTEGER zero{};
    if (FAILED(stream->Seek(zero, STREAM_SEEK_SET, nullptr))) return false;

    out.clear();
    constexpr ULONG kChunk = 64 * 1024;
    std::vector<BYTE> buf(kChunk);
    for (;;) {
        ULONG read = 0;
        HRESULT hr = stream->Read(buf.data(), kChunk, &read);
        if (FAILED(hr)) return false;
        if (read == 0) break;
        out.insert(out.end(), buf.begin(), buf.begin() + read);
    }
    return !out.empty();
}

bool extractThumbnailBase64(const std::vector<BYTE> &jsonBytes, std::string &outBase64) {
    const std::string s(reinterpret_cast<const char *>(jsonBytes.data()), jsonBytes.size());
    const std::string key = "\"thumbnailPngBase64\"";
    const size_t keyPos = s.find(key);
    if (keyPos == std::string::npos) return false;

    const size_t colonPos = s.find(':', keyPos + key.size());
    if (colonPos == std::string::npos) return false;

    const size_t firstQuote = s.find('"', colonPos + 1);
    if (firstQuote == std::string::npos) return false;

    const size_t secondQuote = s.find('"', firstQuote + 1);
    if (secondQuote == std::string::npos || secondQuote <= firstQuote + 1) return false;

    outBase64 = s.substr(firstQuote + 1, secondQuote - firstQuote - 1);
    return !outBase64.empty();
}

bool decodeBase64(const std::string &input, std::vector<BYTE> &out) {
    DWORD needed = 0;
    if (!CryptStringToBinaryA(input.c_str(), static_cast<DWORD>(input.size()), CRYPT_STRING_BASE64_ANY, nullptr, &needed, nullptr, nullptr)) {
        return false;
    }
    out.resize(needed);
    DWORD actual = needed;
    if (!CryptStringToBinaryA(input.c_str(), static_cast<DWORD>(input.size()), CRYPT_STRING_BASE64_ANY, out.data(), &actual, nullptr, nullptr)) {
        return false;
    }
    out.resize(actual);
    return !out.empty();
}

void drawAxisBadge(HBITMAP bitmap);

HRESULT createFallbackBitmap(UINT maxEdge, HBITMAP *outBitmap) {
    if (!outBitmap) return E_POINTER;
    *outBitmap = nullptr;

    const UINT dim = std::max<UINT>(64, maxEdge > 0 ? maxEdge : 256);

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = static_cast<LONG>(dim);
    bmi.bmiHeader.biHeight = -static_cast<LONG>(dim);
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void *bits = nullptr;
    HBITMAP hBitmap = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!hBitmap || !bits) {
        return E_OUTOFMEMORY;
    }

    auto *px = static_cast<BYTE *>(bits);
    for (UINT y = 0; y < dim; ++y) {
        for (UINT x = 0; x < dim; ++x) {
            const size_t idx = (static_cast<size_t>(y) * dim + x) * 4;
            const BYTE r = static_cast<BYTE>(14 + (40 * x) / dim);
            const BYTE g = static_cast<BYTE>(22 + (120 * y) / dim);
            const BYTE b = static_cast<BYTE>(36 + (160 * x) / dim);
            px[idx + 0] = b;
            px[idx + 1] = g;
            px[idx + 2] = r;
            px[idx + 3] = 255;
        }
    }

    drawAxisBadge(hBitmap);
    *outBitmap = hBitmap;
    return S_OK;
}

void drawAxisBadge(HBITMAP bitmap) {
    if (!bitmap) return;

    BITMAP bm{};
    if (!GetObject(bitmap, sizeof(bm), &bm)) return;
    if (bm.bmWidth <= 0 || bm.bmHeight <= 0) return;

    HDC hdc = CreateCompatibleDC(nullptr);
    if (!hdc) return;

    HGDIOBJ oldBmp = SelectObject(hdc, bitmap);

    const int minDim = std::min(bm.bmWidth, bm.bmHeight);
    const int badgeSize = std::max(18, minDim / 5);
    const int margin = 6;
    RECT r{
        bm.bmWidth - badgeSize - margin,
        bm.bmHeight - badgeSize - margin,
        bm.bmWidth - margin,
        bm.bmHeight - margin
    };

    HBRUSH brush = CreateSolidBrush(RGB(64, 180, 255));
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(25, 90, 150));
    HGDIOBJ oldBrush = SelectObject(hdc, brush);
    HGDIOBJ oldPen = SelectObject(hdc, pen);

    RoundRect(hdc, r.left, r.top, r.right, r.bottom, 8, 8);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(245, 252, 255));
    HFONT font = CreateFontW(
        static_cast<int>(badgeSize * 0.58), 0, 0, 0,
        FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
        CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    HGDIOBJ oldFont = SelectObject(hdc, font);

    DrawTextW(hdc, L"A", 1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, oldFont);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldBmp);

    DeleteObject(font);
    DeleteObject(pen);
    DeleteObject(brush);
    DeleteDC(hdc);
}

HRESULT createBitmapFromPng(const std::vector<BYTE> &pngBytes, UINT maxEdge, HBITMAP *outBitmap) {
    if (!outBitmap) return E_POINTER;
    *outBitmap = nullptr;

    IWICImagingFactory *factory = nullptr;
    IWICStream *wicStream = nullptr;
    IWICBitmapDecoder *decoder = nullptr;
    IWICBitmapFrameDecode *frame = nullptr;
    IWICBitmapSource *source = nullptr;
    IWICBitmapScaler *scaler = nullptr;
    IWICFormatConverter *converter = nullptr;
    BITMAPINFO bmi{};

    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&factory));
    if (FAILED(hr)) goto cleanup;

    hr = factory->CreateStream(&wicStream);
    if (FAILED(hr)) goto cleanup;

    hr = wicStream->InitializeFromMemory(const_cast<BYTE *>(pngBytes.data()), static_cast<DWORD>(pngBytes.size()));
    if (FAILED(hr)) goto cleanup;

    hr = factory->CreateDecoderFromStream(wicStream, nullptr, WICDecodeMetadataCacheOnLoad, &decoder);
    if (FAILED(hr)) goto cleanup;

    hr = decoder->GetFrame(0, &frame);
    if (FAILED(hr)) goto cleanup;

    UINT w = 0, h = 0;
    hr = frame->GetSize(&w, &h);
    if (FAILED(hr) || w == 0 || h == 0) goto cleanup;

    UINT targetW = w;
    UINT targetH = h;
    const UINT maxDim = std::max(w, h);
    if (maxDim > maxEdge && maxEdge > 0) {
        const double scale = static_cast<double>(maxEdge) / static_cast<double>(maxDim);
        targetW = std::max<UINT>(1, static_cast<UINT>(w * scale));
        targetH = std::max<UINT>(1, static_cast<UINT>(h * scale));
    }

    source = frame;
    source->AddRef();

    if (targetW != w || targetH != h) {
        hr = factory->CreateBitmapScaler(&scaler);
        if (FAILED(hr)) goto cleanup;
        hr = scaler->Initialize(frame, targetW, targetH, WICBitmapInterpolationModeFant);
        if (FAILED(hr)) goto cleanup;
        source->Release();
        source = scaler;
        source->AddRef();
    }

    hr = factory->CreateFormatConverter(&converter);
    if (FAILED(hr)) goto cleanup;

    hr = converter->Initialize(source, GUID_WICPixelFormat32bppPBGRA,
                               WICBitmapDitherTypeNone, nullptr, 0.0,
                               WICBitmapPaletteTypeCustom);
    if (FAILED(hr)) goto cleanup;

    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = static_cast<LONG>(targetW);
    bmi.bmiHeader.biHeight = -static_cast<LONG>(targetH);
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void *bits = nullptr;
    HBITMAP hBitmap = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!hBitmap || !bits) {
        hr = E_OUTOFMEMORY;
        goto cleanup;
    }

    const UINT stride = targetW * 4;
    const UINT imageSize = stride * targetH;
    hr = converter->CopyPixels(nullptr, stride, imageSize, static_cast<BYTE *>(bits));
    if (FAILED(hr)) {
        DeleteObject(hBitmap);
        goto cleanup;
    }

    drawAxisBadge(hBitmap);
    *outBitmap = hBitmap;
    hr = S_OK;

cleanup:
    if (converter) converter->Release();
    if (source) source->Release();
    if (scaler) scaler->Release();
    if (frame) frame->Release();
    if (decoder) decoder->Release();
    if (wicStream) wicStream->Release();
    if (factory) factory->Release();
    return hr;
}

class AxisGlamThumbnailProvider final : public IThumbnailProvider, public IInitializeWithStream {
public:
    AxisGlamThumbnailProvider() : refCount_(1), stream_(nullptr) { InterlockedIncrement(&g_dllRefCount); }
    ~AxisGlamThumbnailProvider() {
        if (stream_) stream_->Release();
        InterlockedDecrement(&g_dllRefCount);
    }

    IFACEMETHODIMP QueryInterface(REFIID riid, void **ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (riid == IID_IUnknown || riid == IID_IThumbnailProvider) {
            *ppv = static_cast<IThumbnailProvider *>(this);
        } else if (riid == IID_IInitializeWithStream) {
            *ppv = static_cast<IInitializeWithStream *>(this);
        }
        if (!*ppv) return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }

    IFACEMETHODIMP_(ULONG) AddRef() { return static_cast<ULONG>(InterlockedIncrement(&refCount_)); }

    IFACEMETHODIMP_(ULONG) Release() {
        ULONG c = static_cast<ULONG>(InterlockedDecrement(&refCount_));
        if (c == 0) delete this;
        return c;
    }

    IFACEMETHODIMP Initialize(IStream *stream, DWORD) override {
        if (stream_) return HRESULT_FROM_WIN32(ERROR_ALREADY_INITIALIZED);
        if (!stream) return E_INVALIDARG;
        stream_ = stream;
        stream_->AddRef();
        return S_OK;
    }

    IFACEMETHODIMP GetThumbnail(UINT cx, HBITMAP *phbmp, WTS_ALPHATYPE *pdwAlpha) override {
        if (!phbmp || !pdwAlpha) return E_POINTER;
        *phbmp = nullptr;
        *pdwAlpha = WTSAT_UNKNOWN;
        if (!stream_) {
            if (SUCCEEDED(createFallbackBitmap(cx, phbmp)) && *phbmp) {
                *pdwAlpha = WTSAT_ARGB;
                return S_OK;
            }
            return E_FAIL;
        }

        std::vector<BYTE> bytes;
        if (!readAllBytes(stream_, bytes)) {
            if (SUCCEEDED(createFallbackBitmap(cx, phbmp)) && *phbmp) {
                *pdwAlpha = WTSAT_ARGB;
                return S_OK;
            }
            return E_FAIL;
        }

        std::string b64;
        if (!extractThumbnailBase64(bytes, b64)) {
            if (SUCCEEDED(createFallbackBitmap(cx, phbmp)) && *phbmp) {
                *pdwAlpha = WTSAT_ARGB;
                return S_OK;
            }
            return E_FAIL;
        }

        std::vector<BYTE> png;
        if (!decodeBase64(b64, png)) {
            if (SUCCEEDED(createFallbackBitmap(cx, phbmp)) && *phbmp) {
                *pdwAlpha = WTSAT_ARGB;
                return S_OK;
            }
            return E_FAIL;
        }

        HRESULT hr = createBitmapFromPng(png, cx, phbmp);
        if (FAILED(hr) || !*phbmp) {
            if (SUCCEEDED(createFallbackBitmap(cx, phbmp)) && *phbmp) {
                *pdwAlpha = WTSAT_ARGB;
                return S_OK;
            }
            return E_FAIL;
        }

        *pdwAlpha = WTSAT_ARGB;
        return S_OK;
    }

private:
    LONG refCount_;
    IStream *stream_;
};

class AxisGlamClassFactory final : public IClassFactory {
public:
    AxisGlamClassFactory() : refCount_(1) { InterlockedIncrement(&g_dllRefCount); }
    ~AxisGlamClassFactory() { InterlockedDecrement(&g_dllRefCount); }

    IFACEMETHODIMP QueryInterface(REFIID riid, void **ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (riid == IID_IUnknown || riid == IID_IClassFactory) {
            *ppv = static_cast<IClassFactory *>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }

    IFACEMETHODIMP_(ULONG) AddRef() { return static_cast<ULONG>(InterlockedIncrement(&refCount_)); }

    IFACEMETHODIMP_(ULONG) Release() {
        ULONG c = static_cast<ULONG>(InterlockedDecrement(&refCount_));
        if (!c) delete this;
        return c;
    }

    IFACEMETHODIMP CreateInstance(IUnknown *outer, REFIID riid, void **ppv) override {
        if (outer) return CLASS_E_NOAGGREGATION;
        AxisGlamThumbnailProvider *provider = new (std::nothrow) AxisGlamThumbnailProvider();
        if (!provider) return E_OUTOFMEMORY;
        HRESULT hr = provider->QueryInterface(riid, ppv);
        provider->Release();
        return hr;
    }

    IFACEMETHODIMP LockServer(BOOL lock) override {
        if (lock) InterlockedIncrement(&g_dllRefCount);
        else InterlockedDecrement(&g_dllRefCount);
        return S_OK;
    }

private:
    LONG refCount_;
};

} // namespace

extern "C" BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) {
    return TRUE;
}

extern "C" HRESULT __stdcall DllCanUnloadNow(void) {
    return (g_dllRefCount == 0) ? S_OK : S_FALSE;
}

extern "C" HRESULT __stdcall DllGetClassObject(REFCLSID clsid, REFIID riid, void **ppv) {
    if (!ppv) return E_POINTER;
    *ppv = nullptr;

    if (clsid != CLSID_AxisGlamThumbnailProvider) {
        return CLASS_E_CLASSNOTAVAILABLE;
    }

    AxisGlamClassFactory *factory = new (std::nothrow) AxisGlamClassFactory();
    if (!factory) return E_OUTOFMEMORY;

    const HRESULT hr = factory->QueryInterface(riid, ppv);
    factory->Release();
    return hr;
}
