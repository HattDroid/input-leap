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

#pragma once

#include "platform/MSWindowsClipboard.h"

namespace inputleap {

//! Convert to/from PNG
/*!
Uses the "PNG" clipboard format that browsers, Office and the Windows
screenshot tools put on the clipboard. The data is passed through as is.
*/
class MSWindowsClipboardPNGConverter : public IMSWindowsClipboardConverter {
public:
    MSWindowsClipboardPNGConverter();

    // IMSWindowsClipboardConverter overrides
    IClipboard::EFormat getFormat() const override;
    UINT getWin32Format() const override;
    HANDLE fromIClipboard(const std::string&) const override;
    std::string toIClipboard(HANDLE) const override;

    //! Decode PNG data into a CF_DIB handle
    /*!
    Returns a GlobalAlloc()ed 32bpp BI_RGB DIB, for applications that only
    accept bitmaps, or nullptr if the data could not be decoded.
    */
    static HANDLE decodeToDIB(const std::string& png);

    //! The registered "PNG" clipboard format
    static UINT win32Format();
};

} // namespace inputleap
