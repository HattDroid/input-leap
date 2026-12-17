/*
 * Quantum vKVM -- mouse and keyboard sharing utility
 *
 * This package is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * found in the file LICENSE that should have accompanied this file.
 *
 * This package is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "platform/MSWindowsClipboardPNGConverter.h"

#include "base/Log.h"

#include <cstring>
#include <vector>
#include <objbase.h>
#include <shlwapi.h>
#include <wincodec.h>
#include <wrl/client.h>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "shlwapi.lib")

namespace qvkvm {

namespace {

using Microsoft::WRL::ComPtr;

// initializes COM on this thread for the lifetime of the object, unless the
// thread already uses COM with another threading model, which is fine too
class ComInit {
public:
    ComInit() : hr_(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)) {}
    ~ComInit() { if (SUCCEEDED(hr_)) CoUninitialize(); }
    bool ok() const { return SUCCEEDED(hr_) || hr_ == RPC_E_CHANGED_MODE; }
private:
    HRESULT hr_;
};

} // namespace

MSWindowsClipboardPNGConverter::MSWindowsClipboardPNGConverter() = default;

UINT MSWindowsClipboardPNGConverter::win32Format()
{
    static const UINT format = RegisterClipboardFormat(TEXT("PNG"));
    return format;
}

IClipboard::EFormat MSWindowsClipboardPNGConverter::getFormat() const
{
    return IClipboard::kPNG;
}

UINT MSWindowsClipboardPNGConverter::getWin32Format() const
{
    return win32Format();
}

HANDLE MSWindowsClipboardPNGConverter::fromIClipboard(const std::string& data) const
{
    HGLOBAL gData = GlobalAlloc(GMEM_MOVEABLE | GMEM_DDESHARE, data.size());
    if (gData == nullptr) {
        return nullptr;
    }
    void* dst = GlobalLock(gData);
    if (dst == nullptr) {
        GlobalFree(gData);
        return nullptr;
    }
    std::memcpy(dst, data.data(), data.size());
    GlobalUnlock(gData);
    return gData;
}

std::string MSWindowsClipboardPNGConverter::toIClipboard(HANDLE data) const
{
    const void* src = GlobalLock(data);
    if (src == nullptr) {
        return {};
    }
    std::string png(static_cast<const char*>(src), GlobalSize(data));
    GlobalUnlock(data);
    return png;
}

HANDLE MSWindowsClipboardPNGConverter::decodeToDIB(const std::string& png)
{
    ComInit com;
    if (!com.ok()) {
        return nullptr;
    }

    ComPtr<IStream> stream;
    stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(png.data()),
                                    static_cast<UINT>(png.size())));
    if (!stream) {
        return nullptr;
    }

    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> converter;
    UINT w = 0;
    UINT h = 0;

    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateDecoderFromStream(stream.Get(), nullptr,
                                                WICDecodeMetadataCacheOnDemand, &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) ||
        FAILED(factory->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppBGRA,
                                     WICBitmapDitherTypeNone, nullptr, 0.0,
                                     WICBitmapPaletteTypeCustom)) ||
        FAILED(converter->GetSize(&w, &h)) || w == 0 || h == 0 ||
        w > 0x7fff || h > 0x7fff) {
        LOG_DEBUG("failed to decode PNG clipboard data");
        return nullptr;
    }

    // WIC delivers rows top-down; DIBs are conventionally bottom-up, which
    // is also what older applications expect.  the rows are decoded in
    // order straight into place: decoding the whole image into a buffer
    // first took as much memory again (33 MB for a 4K screenshot).
    const UINT stride = w * 4;
    const size_t imageSize = static_cast<size_t>(stride) * h;
    // a small PNG can claim a huge size: no more than the clipboard itself
    // may carry (1 GiB) instead of up to 4 GiB
    if (imageSize > (static_cast<size_t>(1) << 30)) {
        LOG_DEBUG("PNG clipboard image too large to decode: %ux%u", w, h);
        return nullptr;
    }

    BITMAPINFOHEADER info = {};
    info.biSize        = sizeof(BITMAPINFOHEADER);
    info.biWidth       = static_cast<LONG>(w);
    info.biHeight      = static_cast<LONG>(h);
    info.biPlanes      = 1;
    info.biBitCount    = 32;
    info.biCompression = BI_RGB;
    info.biSizeImage   = static_cast<DWORD>(imageSize);

    HGLOBAL gData = GlobalAlloc(GMEM_MOVEABLE | GMEM_DDESHARE, sizeof(info) + imageSize);
    if (gData == nullptr) {
        return nullptr;
    }
    BYTE* dst = static_cast<BYTE*>(GlobalLock(gData));
    if (dst == nullptr) {
        GlobalFree(gData);
        return nullptr;
    }
    std::memcpy(dst, &info, sizeof(info));
    dst += sizeof(info);
    for (UINT y = 0; y < h; ++y) {
        const WICRect row = { 0, static_cast<INT>(y), static_cast<INT>(w), 1 };
        if (FAILED(converter->CopyPixels(&row, stride, stride,
                                         dst + static_cast<size_t>(h - 1 - y) * stride))) {
            LOG_DEBUG("failed to decode PNG clipboard data");
            GlobalUnlock(gData);
            GlobalFree(gData);
            return nullptr;
        }
    }
    GlobalUnlock(gData);
    return gData;
}

} // namespace qvkvm
