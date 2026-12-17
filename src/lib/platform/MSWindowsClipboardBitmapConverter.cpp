/*
 * Quantum vKVM -- mouse and keyboard sharing utility
 * Copyright (C) 2012-2016 Symless Ltd.
 * Copyright (C) 2004 Chris Schoeneman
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

#include "platform/MSWindowsClipboardBitmapConverter.h"

#include "base/Log.h"

namespace qvkvm {

MSWindowsClipboardBitmapConverter::MSWindowsClipboardBitmapConverter()
{
    // do nothing
}

MSWindowsClipboardBitmapConverter::~MSWindowsClipboardBitmapConverter()
{
    // do nothing
}

IClipboard::EFormat
MSWindowsClipboardBitmapConverter::getFormat() const
{
    return IClipboard::kBitmap;
}

UINT
MSWindowsClipboardBitmapConverter::getWin32Format() const
{
    return CF_DIB;
}

HANDLE MSWindowsClipboardBitmapConverter::fromIClipboard(const std::string& data) const
{
    // copy to memory handle
    HGLOBAL gData = GlobalAlloc(GMEM_MOVEABLE | GMEM_DDESHARE, data.size());
    if (gData != nullptr) {
        // get a pointer to the allocated memory
        char* dst = (char*)GlobalLock(gData);
        if (dst != nullptr) {
            memcpy(dst, data.data(), data.size());
            GlobalUnlock(gData);
        }
        else {
            GlobalFree(gData);
            gData = nullptr;
        }
    }

    return gData;
}

std::string MSWindowsClipboardBitmapConverter::toIClipboard(HANDLE data) const
{
    // get datator
    LPVOID src = GlobalLock(data);
    if (src == nullptr) {
        return {};
    }
    std::uint32_t srcSize = (std::uint32_t)GlobalSize(data);
    if (srcSize < sizeof(BITMAPINFOHEADER)) {
        GlobalUnlock(data);
        return {};
    }

    // check image type
    const BITMAPINFO* bitmap = static_cast<const BITMAPINFO*>(src);
    LOG_DEBUG("bitmap: %dx%d %d", bitmap->bmiHeader.biWidth, bitmap->bmiHeader.biHeight, (int)bitmap->bmiHeader.biBitCount);
    if (bitmap->bmiHeader.biPlanes == 1 &&
        (bitmap->bmiHeader.biBitCount == 24 ||
        bitmap->bmiHeader.biBitCount == 32) &&
        bitmap->bmiHeader.biCompression == BI_RGB) {
        // already in canonical form
        std::string image(static_cast<char const*>(src), srcSize);
        GlobalUnlock(data);
        return image;
    }

    // create a destination DIB section
    LOG_DEBUG("convert image from: depth=%d comp=%d", bitmap->bmiHeader.biBitCount, bitmap->bmiHeader.biCompression);
    void* raw = nullptr;
    BITMAPINFOHEADER info;
    LONG w               = bitmap->bmiHeader.biWidth;
    LONG h               = bitmap->bmiHeader.biHeight;
    // a negative height is a top-down image: the row count is its size
    LONG rows            = (h < 0) ? -h : h;
    if (w <= 0 || rows == 0) {
        GlobalUnlock(data);
        return {};
    }
    info.biSize          = sizeof(BITMAPINFOHEADER);
    info.biWidth         = w;
    info.biHeight        = h;
    info.biPlanes        = 1;
    info.biBitCount      = 32;
    info.biCompression   = BI_RGB;
    info.biSizeImage     = 0;
    info.biXPelsPerMeter = 1000;
    info.biYPelsPerMeter = 1000;
    info.biClrUsed       = 0;
    info.biClrImportant  = 0;
    HDC dc = GetDC(nullptr);
    HBITMAP dst = CreateDIBSection(dc, (BITMAPINFO*)&info,
                                   DIB_RGB_COLORS, &raw, nullptr, 0);
    if (dst == nullptr || raw == nullptr) {
        LOG_WARN("cannot convert the clipboard image");
        if (dst != nullptr) {
            DeleteObject(dst);
        }
        ReleaseDC(nullptr, dc);
        GlobalUnlock(data);
        return {};
    }

    // find the start of the pixel data
    const BITMAPINFOHEADER& header = bitmap->bmiHeader;
    std::uint64_t offset = header.biSize;
    if (header.biBitCount >= 16) {
        // the masks follow a plain header; larger headers hold them
        if (header.biCompression == BI_BITFIELDS &&
            header.biSize == sizeof(BITMAPINFOHEADER) &&
            (header.biBitCount == 16 || header.biBitCount == 32)) {
            offset += 3 * sizeof(DWORD);
        }
    }
    else if (header.biClrUsed != 0) {
        offset += static_cast<std::uint64_t>(header.biClrUsed) * sizeof(RGBQUAD);
    }
    else {
        offset += (std::uint64_t{1} << header.biBitCount) * sizeof(RGBQUAD);
    }

    // the image comes from another program: the palette and the pixels
    // must be inside the block, which wasn't checked before handing them
    // to GDI
    std::uint64_t pixels;
    if (header.biCompression == BI_RGB || header.biCompression == BI_BITFIELDS) {
        std::uint64_t stride =
            ((static_cast<std::uint64_t>(w) * header.biBitCount + 31) / 32) * 4;
        pixels = stride * static_cast<std::uint64_t>(rows);
    }
    else {
        pixels = header.biSizeImage;
    }
    if (header.biSize < sizeof(BITMAPINFOHEADER) || header.biBitCount > 32 ||
        (header.biBitCount < 16 && header.biClrUsed > 256) || pixels == 0 || offset > srcSize ||
        pixels > srcSize - offset) {
        LOG_WARN("cannot convert the clipboard image: invalid bitmap");
        DeleteObject(dst);
        ReleaseDC(nullptr, dc);
        GlobalUnlock(data);
        return {};
    }
    const char* srcBits = (const char*)bitmap + offset;

    // copy source image to destination image
    HDC dstDC         = CreateCompatibleDC(dc);
    HGDIOBJ oldBitmap = SelectObject(dstDC, dst);
    SetDIBitsToDevice(dstDC, 0, 0, w, rows, 0, 0, 0, rows,
                            srcBits, bitmap, DIB_RGB_COLORS);
    SelectObject(dstDC, oldBitmap);
    DeleteDC(dstDC);
    GdiFlush();

    // extract data
    std::string image((const char*)&info, info.biSize);
    image.append((const char*)raw, 4 * static_cast<std::size_t>(w) * rows);

    // clean up GDI
    DeleteObject(dst);
    ReleaseDC(nullptr, dc);

    // release handle
    GlobalUnlock(data);

    return image;
}

} // namespace qvkvm
