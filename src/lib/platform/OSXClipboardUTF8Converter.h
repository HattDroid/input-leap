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

#include "platform/OSXClipboardAnyTextConverter.h"

namespace qvkvm {

//! Convert to/from UTF-8 text (public.utf8-plain-text)
/*!
The type of text in the pasteboard of Cocoa apps (NSPasteboardTypeString).
*/
class OSXClipboardUTF8Converter : public OSXClipboardAnyTextConverter {
public:
    CFStringRef getOSXFormat() const override;

protected:
    std::string doFromIClipboard(const std::string&) const override;
    std::string doToIClipboard(const std::string&) const override;
};

} // namespace qvkvm
