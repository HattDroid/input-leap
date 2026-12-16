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

#include "platform/OSXClipboard.h"

#include "qvkvm/Clipboard.h"
#include "platform/OSXClipboardUTF8Converter.h"
#include "platform/OSXClipboardUTF16Converter.h"
#include "platform/OSXClipboardTextConverter.h"
#include "platform/OSXClipboardBMPConverter.h"
#include "platform/OSXClipboardHTMLConverter.h"
#include "platform/OSXClipboardImage.h"
#include "base/Log.h"

namespace qvkvm {

namespace {

CFStringRef pngFlavor() { return CFSTR("public.png"); }
CFStringRef bmpFlavor() { return CFSTR("com.microsoft.bmp"); }

} // namespace

OSXClipboard::OSXClipboard() :
    m_time(0),
    m_pboard(nullptr)
{
    // for each format, the first converter whose type is on the pasteboard
    // is used to read it; all of them write it
    m_converters.emplace_back(new OSXClipboardHTMLConverter);
    m_converters.emplace_back(new OSXClipboardUTF8Converter);
    m_converters.emplace_back(new OSXClipboardUTF16Converter);
    m_converters.emplace_back(new OSXClipboardTextConverter);

    OSStatus createErr = PasteboardCreate(kPasteboardClipboard, &m_pboard);
    if (createErr != noErr) {
        LOG_DEBUG("failed to create clipboard reference: error %i", createErr);
        LOG_ERR("unable to connect to pasteboard, clipboard sharing disabled");
        m_pboard = nullptr;
        return;
    }

    PasteboardSynchronize(m_pboard);
}

OSXClipboard::~OSXClipboard()
{
    if (m_pboard != nullptr) {
        CFRelease(m_pboard);
    }
}

bool
OSXClipboard::clear()
{
    LOG_DEBUG("emptying clipboard");
    m_addedImage.clear();
    m_addedPNG = false;

    if (m_pboard == nullptr)
        return false;

    OSStatus err = PasteboardClear(m_pboard);
    if (err != noErr) {
        LOG_DEBUG("failed to clear clipboard: error %i", err);
        return false;
    }

    return true;
}

bool
OSXClipboard::synchronize()
{
    if (m_pboard == nullptr)
        return false;

    PasteboardSyncFlags flags = PasteboardSynchronize(m_pboard);
    LOG_DEBUG2("flags: %x", flags);

    // a change we made (data received from another screen) is not a new
    // clipboard: it was sent back to the server as if copied here
    return (flags & kPasteboardModified) != 0 && (flags & kPasteboardClientIsOwner) == 0;
}

void OSXClipboard::putFlavor(CFStringRef flavor, const std::string& data) const
{
    CFDataRef dataRef = CFDataCreate(kCFAllocatorDefault,
                                     reinterpret_cast<const UInt8*>(data.data()),
                                     static_cast<CFIndex>(data.size()));
    if (dataRef == nullptr) {
        return;
    }

    // the pasteboard keeps its own reference: this one was never released
    OSStatus err = PasteboardPutItemFlavor(m_pboard, (PasteboardItemID)0, flavor, dataRef,
                                           kPasteboardFlavorNoFlags);
    CFRelease(dataRef);
    if (err != noErr) {
        LOG_DEBUG("failed to add clipboard data: error %i", err);
    }
}

void OSXClipboard::add(EFormat format, const std::string& data)
{
    if (m_pboard == nullptr)
        return;

    LOG_DEBUG("add %zu bytes to clipboard format: %d", data.size(), format);

    if (format == IClipboard::kPNG) {
        if (!data.empty()) {
            putFlavor(pngFlavor(), data);
            m_addedPNG = true;
        }
        return;
    }

    if (format == IClipboard::kBitmap) {
        OSXClipboardBMPConverter converter;
        std::string file = converter.fromIClipboard(data);
        if (!file.empty()) {
            // few apps read BMP: a PNG is added in close() unless one comes
            putFlavor(bmpFlavor(), file);
            m_addedImage = std::move(file);
        }
        return;
    }

    // images sent from X11 screens without a PNG
    CFStringRef imageFlavor = nullptr;
    switch (format) {
    case IClipboard::kJpeg: imageFlavor = CFSTR("public.jpeg"); break;
    case IClipboard::kTiff: imageFlavor = CFSTR("public.tiff"); break;
    case IClipboard::kWebp: imageFlavor = CFSTR("org.webmproject.webp"); break;
    default: break;
    }
    if (imageFlavor != nullptr) {
        if (!data.empty()) {
            putFlavor(imageFlavor, data);
            if (m_addedImage.empty()) {
                m_addedImage = data;
            }
        }
        return;
    }

    for (const auto& converter : m_converters) {
        if (converter->getFormat() == format) {
            putFlavor(converter->getOSXFormat(), converter->fromIClipboard(data));
        }
    }
}

bool
OSXClipboard::open(Time time) const
{
    if (m_pboard == nullptr)
        return false;

    LOG_DEBUG("opening clipboard");
    m_time = time;
    return true;
}

void
OSXClipboard::close() const
{
    LOG_DEBUG("closing clipboard");

    // an image came without a PNG: most apps only read PNG or TIFF, not BMP
    if (!m_addedImage.empty() && !m_addedPNG && m_pboard != nullptr) {
        std::string png = osxConvertImage(m_addedImage, pngFlavor());
        if (!png.empty()) {
            putFlavor(pngFlavor(), png);
        }
    }
    m_addedImage.clear();
    m_addedPNG = false;
}

IClipboard::Time
OSXClipboard::getTime() const
{
    return m_time;
}

bool OSXClipboard::getFirstItem(PasteboardItemID& item) const
{
    if (m_pboard == nullptr) {
        return false;
    }

    // an empty pasteboard has no item: the item was used uninitialized
    ItemCount count = 0;
    if (PasteboardGetItemCount(m_pboard, &count) != noErr || count == 0) {
        return false;
    }
    return PasteboardGetItemIdentifier(m_pboard, 1, &item) == noErr;
}

bool OSXClipboard::hasFlavor(PasteboardItemID item, CFStringRef flavor) const
{
    PasteboardFlavorFlags flags;
    return PasteboardGetItemFlavorFlags(m_pboard, item, flavor, &flags) == noErr;
}

std::string OSXClipboard::getFlavor(PasteboardItemID item, CFStringRef flavor) const
{
    std::string result;
    CFDataRef buffer = nullptr;
    OSStatus err = PasteboardCopyItemFlavorData(m_pboard, item, flavor, &buffer);
    if (err != noErr) {
        LOG_DEBUG("failed to read clipboard data: error %i", err);
        return result;
    }
    if (buffer != nullptr) {
        result.assign(reinterpret_cast<const char*>(CFDataGetBytePtr(buffer)),
                      static_cast<std::size_t>(CFDataGetLength(buffer)));
        CFRelease(buffer);
    }
    return result;
}

CFStringRef OSXClipboard::findImageFlavor(PasteboardItemID item) const
{
    // PNG first, it needs no conversion.  screenshots are PNG, Preview and
    // Safari copy TIFF, which wasn't read at all: only BMP was, which almost
    // no app puts on the pasteboard.
    static const CFStringRef s_flavors[] = {
        CFSTR("public.png"),
        CFSTR("public.tiff"),
        CFSTR("com.microsoft.bmp"),
        CFSTR("public.jpeg"),
    };
    for (CFStringRef flavor : s_flavors) {
        if (hasFlavor(item, flavor)) {
            return flavor;
        }
    }
    return nullptr;
}

std::string OSXClipboard::getPNG(PasteboardItemID item) const
{
    CFStringRef flavor = findImageFlavor(item);
    if (flavor == nullptr) {
        return {};
    }
    std::string image = getFlavor(item, flavor);
    if (CFStringCompare(flavor, pngFlavor(), 0) == kCFCompareEqualTo) {
        return image;
    }
    return osxConvertImage(image, pngFlavor());
}

std::string OSXClipboard::getBitmap(PasteboardItemID item) const
{
    if (hasFlavor(item, bmpFlavor())) {
        OSXClipboardBMPConverter converter;
        return converter.toIClipboard(getFlavor(item, bmpFlavor()));
    }

    // for screens that can't receive PNG
    CFStringRef flavor = findImageFlavor(item);
    if (flavor == nullptr) {
        return {};
    }
    return osxImageToDIB(getFlavor(item, flavor));
}

bool
OSXClipboard::has(EFormat format) const
{
    PasteboardItemID item;
    if (!getFirstItem(item)) {
        return false;
    }

    if (format == IClipboard::kPNG) {
        return findImageFlavor(item) != nullptr;
    }
    if (format == IClipboard::kBitmap) {
        // with PNG only, images are sent as PNG (see has(kPNG))
        return !m_pngOnly && findImageFlavor(item) != nullptr;
    }

    for (const auto& converter : m_converters) {
        if (converter->getFormat() == format && hasFlavor(item, converter->getOSXFormat())) {
            return true;
        }
    }
    return false;
}

std::string OSXClipboard::get(EFormat format) const
{
    PasteboardItemID item;
    if (!getFirstItem(item)) {
        return {};
    }

    if (format == IClipboard::kPNG) {
        return getPNG(item);
    }
    if (format == IClipboard::kBitmap) {
        return getBitmap(item);
    }

    // the first converter for the format whose type is there
    for (const auto& converter : m_converters) {
        if (converter->getFormat() == format && hasFlavor(item, converter->getOSXFormat())) {
            return converter->toIClipboard(getFlavor(item, converter->getOSXFormat()));
        }
    }

    LOG_DEBUG("Unable to find converter for data");
    return {};
}

} // namespace qvkvm
