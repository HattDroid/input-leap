/*
 * InputLeap -- mouse and keyboard sharing utility
 * Copyright (C) 2012-2016 Symless Ltd.
 * Copyright (C) 2002 Chris Schoeneman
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

#include "platform/XWindowsClipboardTextConverter.h"

#include "base/Unicode.h"

#include <cstdint>
#include <cstring>

namespace inputleap {

XWindowsClipboardTextConverter::XWindowsClipboardTextConverter(
                Display* display, const char* name, bool latin1) :
    m_atom(XInternAtom(display, name, False)),
    m_latin1(latin1)
{
    // do nothing
}

XWindowsClipboardTextConverter::~XWindowsClipboardTextConverter()
{
    // do nothing
}

IClipboard::EFormat
XWindowsClipboardTextConverter::getFormat() const
{
    return IClipboard::kText;
}

Atom
XWindowsClipboardTextConverter::getAtom() const
{
    return m_atom;
}

int
XWindowsClipboardTextConverter::getDataSize() const
{
    return 8;
}

std::string XWindowsClipboardTextConverter::fromIClipboard(const std::string& data) const
{
    if (!m_latin1) {
        return data;
    }

    // UTF-8 to Latin-1: its characters are U+0000 to U+00FF
    std::string ucs4 = Unicode::UTF8ToUCS4(data);
    std::string latin1;
    latin1.reserve(ucs4.size() / 4);
    for (std::size_t i = 0; i + 4 <= ucs4.size(); i += 4) {
        std::uint32_t c;
        std::memcpy(&c, ucs4.data() + i, 4);
        latin1.push_back(c <= 0xff ? static_cast<char>(c) : '?');
    }
    return latin1;
}

std::string XWindowsClipboardTextConverter::toIClipboard(const std::string& data) const
{
    if (data.empty()) {
        return {};
    }

    // many programs put UTF-8 here whatever the target says: use it as is
    // when it is valid UTF-8 (Latin-1 text with accents practically never
    // is, and plain ASCII is the same in both)
    if (Unicode::isUTF8(data)) {
        return data;
    }

    // otherwise Latin-1: each byte is the character with that code
    std::string utf8;
    utf8.reserve(data.size() * 2);
    for (unsigned char c : data) {
        if (c < 0x80) {
            utf8.push_back(static_cast<char>(c));
        } else {
            utf8.push_back(static_cast<char>(0xc0 | (c >> 6)));
            utf8.push_back(static_cast<char>(0x80 | (c & 0x3f)));
        }
    }
    return utf8;
}

} // namespace inputleap
