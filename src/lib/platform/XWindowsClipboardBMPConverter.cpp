/*
 * InputLeap -- mouse and keyboard sharing utility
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

#include "base/BitUtilities.h"
#include "platform/XWindowsClipboardBMPConverter.h"

namespace inputleap {

// BMP file header structure
struct CBMPHeader {
public:
    std::uint16_t type;
    std::uint32_t size;
    std::uint16_t reserved1;
    std::uint16_t reserved2;
    std::uint32_t offset;
};

XWindowsClipboardBMPConverter::XWindowsClipboardBMPConverter(
                Display* display) :
    m_atom(XInternAtom(display, "image/bmp", False))
{
    // do nothing
}

XWindowsClipboardBMPConverter::~XWindowsClipboardBMPConverter()
{
    // do nothing
}

IClipboard::EFormat
XWindowsClipboardBMPConverter::getFormat() const
{
    return IClipboard::kBitmap;
}

Atom
XWindowsClipboardBMPConverter::getAtom() const
{
    return m_atom;
}

int
XWindowsClipboardBMPConverter::getDataSize() const
{
    return 8;
}

std::string XWindowsClipboardBMPConverter::fromIClipboard(const std::string& bmp) const
{
    if (bmp.size() < 40) {
        return {};
    }

    // the pixels follow the info header and the color table, if any.  the
    // offset was always written as if both were the minimal size.
    const std::uint8_t* info = reinterpret_cast<const std::uint8_t*>(bmp.data());
    std::uint32_t infoSize = load_little_endian_u32(info);
    std::uint32_t colors = load_little_endian_u32(info + 32);
    std::uint16_t bits = load_little_endian_u16(info + 14);
    if (colors == 0 && bits != 0 && bits <= 8) {
        colors = 1u << bits;
    }
    std::uint64_t offset = 14 + static_cast<std::uint64_t>(infoSize) + 4ull * colors;
    if (infoSize == 40 && load_little_endian_u32(info + 16) == 3) {
        // BI_BITFIELDS: three color masks follow the basic header
        offset += 12;
    }
    if (infoSize < 40 || offset > 14 + bmp.size()) {
        offset = 14 + 40;
    }

    // create BMP image
    std::uint8_t header[14];
    std::uint8_t* dst = header;
    store_little_endian_u8(dst, 'B');
    store_little_endian_u8(dst, 'M');
    store_little_endian_u32(dst, 14 + bmp.size());
    store_little_endian_u16(dst, 0);
    store_little_endian_u16(dst, 0);
    store_little_endian_u32(dst, static_cast<std::uint32_t>(offset));
    return std::string(reinterpret_cast<const char*>(header), 14) + bmp;
}

std::string XWindowsClipboardBMPConverter::toIClipboard(const std::string& bmp) const
{
    if (bmp.empty()) {
        return {};
    }

    // make sure data is big enough for a BMP file
    if (bmp.size() <= 14 + 40) {
        return {};
    }

    // check BMP file header
    const std::uint8_t* rawBMPHeader = reinterpret_cast<const std::uint8_t*>(bmp.data());
    if (rawBMPHeader[0] != 'B' || rawBMPHeader[1] != 'M') {
        return {};
    }

    // get offset to image data
    std::uint32_t offset = load_little_endian_u32(rawBMPHeader + 10);

    // the offset is from the file: refuse one outside it, substr() threw
    if (offset < 14 + 40 || offset > bmp.size()) {
        return {};
    }

    // construct BMP
    if (offset == 14 + 40) {
        return bmp.substr(14);
    }

    // a DIB is its header, then the color masks and palette if any, then
    // the pixels.  keep all of those: only the first 40 bytes were kept,
    // which broke images with a palette (8 bits or less), masks or a larger
    // header (the header still gave its full size, so the pixels were read
    // from the wrong place).  whatever is between them and the pixels in
    // the file is dropped.
    const std::uint8_t* info = rawBMPHeader + 14;
    std::uint64_t infoSize = load_little_endian_u32(info);
    std::uint64_t colors = load_little_endian_u32(info + 32);
    std::uint16_t bits = load_little_endian_u16(info + 14);
    if (colors == 0 && bits != 0 && bits <= 8) {
        colors = 1u << bits;
    }
    std::uint64_t dibHeaderSize = infoSize + 4 * colors;
    if (infoSize == 40 && load_little_endian_u32(info + 16) == 3) {
        dibHeaderSize += 12;   // BI_BITFIELDS masks after a 40 byte header
    }
    if (infoSize >= 40 && 14 + dibHeaderSize <= offset) {
        return bmp.substr(14, static_cast<std::size_t>(dibHeaderSize)) + bmp.substr(offset);
    }

    // (the old way, for headers that don't add up)
    return bmp.substr(14, 40) + bmp.substr(offset, bmp.size() - offset);
}

} // namespace inputleap
