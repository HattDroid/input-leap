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

#pragma once

#include "platform/XWindowsClipboard.h"

namespace inputleap {

//! Convert to/from text in an unspecified or legacy encoding
/*!
For STRING, which the ICCCM defines as ISO Latin-1, and text/plain, which
names no charset.  Text read is taken as UTF-8 when it is valid UTF-8 (many
programs put UTF-8 in both) and as Latin-1 otherwise.  Text written is
Latin-1 when \c latin1 is true (characters outside it become '?') and UTF-8
otherwise.

This used the C library's locale conversions, but nothing sets the locale,
so it was the "C" locale: every non-ASCII character was lost.
*/
class XWindowsClipboardTextConverter : public IXWindowsClipboardConverter {
public:
    /*!
    \c name is converted to an atom and that is reported by getAtom().
    */
    XWindowsClipboardTextConverter(Display* display, const char* name, bool latin1);
    ~XWindowsClipboardTextConverter() override;

    // IXWindowsClipboardConverter overrides
    IClipboard::EFormat getFormat() const override;
    Atom getAtom() const override;
    int getDataSize() const override;
    std::string fromIClipboard(const std::string&) const override;
    std::string toIClipboard(const std::string&) const override;

private:
    Atom m_atom;
    bool m_latin1;
};

} // namespace inputleap
