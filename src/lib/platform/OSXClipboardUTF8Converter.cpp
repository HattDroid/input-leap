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

#include "platform/OSXClipboardUTF8Converter.h"

#include "base/Unicode.h"

namespace qvkvm {

CFStringRef OSXClipboardUTF8Converter::getOSXFormat() const
{
    return CFSTR("public.utf8-plain-text");
}

std::string OSXClipboardUTF8Converter::doFromIClipboard(const std::string& data) const
{
    return data;
}

std::string OSXClipboardUTF8Converter::doToIClipboard(const std::string& data) const
{
    if (Unicode::isUTF8(data)) {
        return data;
    }
    // not valid UTF-8: invalid bytes become replacement characters
    return Unicode::UTF16ToUTF8(Unicode::UTF8ToUTF16(data));
}

} // namespace qvkvm
