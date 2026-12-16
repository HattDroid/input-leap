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

#include "platform/OSXClipboardImage.h"

#include "base/BitUtilities.h"
#include "base/Log.h"

#include <ApplicationServices/ApplicationServices.h>
#include <ImageIO/ImageIO.h>

namespace qvkvm {

namespace {

CGImageSourceRef createImageSource(const std::string& image)
{
    if (image.empty()) {
        return nullptr;
    }
    CFDataRef input = CFDataCreate(kCFAllocatorDefault,
                                   reinterpret_cast<const UInt8*>(image.data()),
                                   static_cast<CFIndex>(image.size()));
    if (input == nullptr) {
        return nullptr;
    }
    CGImageSourceRef source = CGImageSourceCreateWithData(input, nullptr);
    CFRelease(input);
    if (source != nullptr && CGImageSourceGetCount(source) == 0) {
        CFRelease(source);
        return nullptr;
    }
    return source;
}

} // namespace

std::string osxConvertImage(const std::string& image, CFStringRef toType)
{
    CGImageSourceRef source = createImageSource(image);
    if (source == nullptr) {
        LOG_DEBUG("could not read a %zu byte clipboard image", image.size());
        return {};
    }

    std::string result;
    CFMutableDataRef output = CFDataCreateMutable(kCFAllocatorDefault, 0);
    if (output != nullptr) {
        CGImageDestinationRef destination =
            CGImageDestinationCreateWithData(output, toType, 1, nullptr);
        if (destination != nullptr) {
            CGImageDestinationAddImageFromSource(destination, source, 0, nullptr);
            if (CGImageDestinationFinalize(destination)) {
                result.assign(reinterpret_cast<const char*>(CFDataGetBytePtr(output)),
                              static_cast<std::size_t>(CFDataGetLength(output)));
            }
            CFRelease(destination);
        }
        CFRelease(output);
    }
    CFRelease(source);

    if (result.empty()) {
        LOG_DEBUG("could not convert a %zu byte clipboard image", image.size());
    }
    return result;
}

std::string osxImageToDIB(const std::string& image)
{
    CGImageSourceRef source = createImageSource(image);
    if (source == nullptr) {
        LOG_DEBUG("could not read a %zu byte clipboard image", image.size());
        return {};
    }
    CGImageRef cgImage = CGImageSourceCreateImageAtIndex(source, 0, nullptr);
    CFRelease(source);
    if (cgImage == nullptr) {
        return {};
    }

    const std::size_t width = CGImageGetWidth(cgImage);
    const std::size_t height = CGImageGetHeight(cgImage);
    if (width == 0 || height == 0 || width > 0x7fff || height > 0x7fff ||
            width * height > 0x4000000) {
        LOG_DEBUG("not converting a %zux%zu clipboard image to a bitmap", width, height);
        CGImageRelease(cgImage);
        return {};
    }

    const std::size_t stride = 4 * width;
    const std::size_t pixelsSize = stride * height;
    std::string dib(40 + pixelsSize, '\0');

    // BITMAPINFOHEADER
    std::uint8_t* header = reinterpret_cast<std::uint8_t*>(&dib[0]);
    store_little_endian_u32(header, 40);                                    // biSize
    store_little_endian_u32(header, static_cast<std::uint32_t>(width));     // biWidth
    store_little_endian_u32(header, static_cast<std::uint32_t>(height));    // biHeight, bottom-up
    store_little_endian_u16(header, 1);                                     // biPlanes
    store_little_endian_u16(header, 32);                                    // biBitCount
    store_little_endian_u32(header, 0);                                     // BI_RGB
    store_little_endian_u32(header, static_cast<std::uint32_t>(pixelsSize)); // biSizeImage
    // the rest (resolution and colors) stays 0

    // draw it as B, G, R, A bytes.  the context's first row is the top one:
    // flipped, it is the bottom one, as in the bitmap.
    bool drawn = false;
    CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
    if (colorSpace != nullptr) {
        CGContextRef context = CGBitmapContextCreate(&dib[40], width, height, 8, stride, colorSpace,
                                    kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
        if (context != nullptr) {
            const CGRect rect = CGRectMake(0, 0, width, height);
            CGContextTranslateCTM(context, 0, height);
            CGContextScaleCTM(context, 1, -1);
            CGContextSetRGBFillColor(context, 1, 1, 1, 1);
            CGContextFillRect(context, rect);
            CGContextDrawImage(context, rect, cgImage);
            CGContextRelease(context);
            drawn = true;
        }
        CGColorSpaceRelease(colorSpace);
    }
    CGImageRelease(cgImage);

    if (!drawn) {
        return {};
    }
    return dib;
}

} // namespace qvkvm
