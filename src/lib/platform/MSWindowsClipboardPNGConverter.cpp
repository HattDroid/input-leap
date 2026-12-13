/*
 * InputLeap -- mouse and keyboard sharing utility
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

#include "platform/MSWindowsClipboardPNGConverter.h"

#include <cstring>

namespace inputleap {

MSWindowsClipboardPNGConverter::MSWindowsClipboardPNGConverter() = default;

UINT MSWindowsClipboardPNGConverter::win32Format()
{
    static const UINT format = RegisterClipboardFormat(TEXT("PNG"));
    return format;
}

IClipboard::EFormat MSWindowsClipboardPNGConverter::getFormat() const
{
    return IClipboard::kPNG;
}

UINT MSWindowsClipboardPNGConverter::getWin32Format() const
{
    return win32Format();
}

HANDLE MSWindowsClipboardPNGConverter::fromIClipboard(const std::string& data) const
{
    HGLOBAL gData = GlobalAlloc(GMEM_MOVEABLE | GMEM_DDESHARE, data.size());
    if (gData == nullptr) {
        return nullptr;
    }
    void* dst = GlobalLock(gData);
    if (dst == nullptr) {
        GlobalFree(gData);
        return nullptr;
    }
    std::memcpy(dst, data.data(), data.size());
    GlobalUnlock(gData);
    return gData;
}

std::string MSWindowsClipboardPNGConverter::toIClipboard(HANDLE data) const
{
    const void* src = GlobalLock(data);
    if (src == nullptr) {
        return {};
    }
    std::string png(static_cast<const char*>(src), GlobalSize(data));
    GlobalUnlock(data);
    return png;
}

} // namespace inputleap
