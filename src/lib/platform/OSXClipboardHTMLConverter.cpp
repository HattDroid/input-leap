/*
 * Quantum vKVM -- mouse and keyboard sharing utility
 * Copyright (C) 2014-2016 Symless Ltd.
 * Patch by Ryan Chapman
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

#include "platform/OSXClipboardHTMLConverter.h"

#include "base/Unicode.h"

namespace qvkvm {

OSXClipboardHTMLConverter::OSXClipboardHTMLConverter()
{
    // do nothing
}

OSXClipboardHTMLConverter::~OSXClipboardHTMLConverter()
{
    // do nothing
}

IClipboard::EFormat
OSXClipboardHTMLConverter::getFormat() const
{
    return IClipboard::kHTML;
}

CFStringRef
OSXClipboardHTMLConverter::getOSXFormat() const
{
    return CFSTR("public.html");
}

std::string OSXClipboardHTMLConverter::doFromIClipboard(const std::string& data) const
{
    // the clipboard's HTML is UTF-8.  it was converted to the system
    // encoding (Mac OS Roman), which cut it off at the first character that
    // encoding doesn't have.  browsers write public.html as UTF-8.
    return data;
}

std::string OSXClipboardHTMLConverter::doToIClipboard(const std::string& data) const
{
    // public.html is UTF-8 from most apps, UTF-16 with a byte order mark
    // from some.  anything else is taken to be in the system encoding.
    if (data.size() >= 2 &&
        ((static_cast<unsigned char>(data[0]) == 0xff && static_cast<unsigned char>(data[1]) == 0xfe) ||
         (static_cast<unsigned char>(data[0]) == 0xfe && static_cast<unsigned char>(data[1]) == 0xff))) {
        return Unicode::UTF16ToUTF8(data);
    }
    if (data.size() >= 3 && static_cast<unsigned char>(data[0]) == 0xef &&
        static_cast<unsigned char>(data[1]) == 0xbb && static_cast<unsigned char>(data[2]) == 0xbf) {
        return data.substr(3);
    }
    if (Unicode::isUTF8(data)) {
        return data;
    }
    return convertString(data, CFStringGetSystemEncoding(), kCFStringEncodingUTF8);
}

} // namespace qvkvm
