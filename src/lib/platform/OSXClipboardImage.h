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

#pragma once

#include <CoreFoundation/CoreFoundation.h>
#include <string>

namespace qvkvm {

//! Convert an image file to another image type
/*!
Converts \p image, an image file of any type ImageIO reads (PNG, TIFF, BMP,
JPEG...), to the type \p toType (a UTI such as public.png).  Returns an
empty string if it can't.
*/
std::string osxConvertImage(const std::string& image, CFStringRef toType);

//! Convert an image file to a bitmap
/*!
Converts \p image, an image file of any type ImageIO reads, to the
clipboard's bitmap format: a 32 bit BI_RGB DIB (BITMAPINFOHEADER and
bottom-up pixels, no file header), transparent parts on white.  Returns an
empty string if it can't.
*/
std::string osxImageToDIB(const std::string& image);

} // namespace qvkvm
