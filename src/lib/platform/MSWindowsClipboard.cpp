/*
 * Quantum vKVM -- mouse and keyboard sharing utility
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

#include "platform/MSWindowsClipboard.h"

#include "platform/MSWindowsClipboardTextConverter.h"
#include "platform/MSWindowsClipboardUTF16Converter.h"
#include "platform/MSWindowsClipboardBitmapConverter.h"
#include "platform/MSWindowsClipboardHTMLConverter.h"
#include "platform/MSWindowsClipboardPNGConverter.h"
#include "platform/MSWindowsClipboardFacade.h"
#include "arch/win32/ArchMiscWindows.h"
#include "base/Log.h"

namespace qvkvm {

UINT                    MSWindowsClipboard::s_ownershipFormat = 0;
std::string             MSWindowsClipboard::s_delayedPng;

MSWindowsClipboard::MSWindowsClipboard(HWND window) :
    m_window(window),
    m_time(0),
    m_facade(new MSWindowsClipboardFacade()),
    m_deleteFacade(true)
{
    // add converters, most desired first
    m_converters.push_back(new MSWindowsClipboardUTF16Converter);
    m_converters.push_back(new MSWindowsClipboardBitmapConverter);
    m_converters.push_back(new MSWindowsClipboardHTMLConverter);
    m_converters.push_back(new MSWindowsClipboardPNGConverter);
}

MSWindowsClipboard::~MSWindowsClipboard()
{
    clearConverters();

    // dependency injection causes confusion over ownership, so we need
    // logic to decide whether or not we delete the facade. there must
    // be a more elegant way of doing this.
    if (m_deleteFacade)
        delete m_facade;
}

void
MSWindowsClipboard::setFacade(IMSWindowsClipboardFacade& facade)
{
    delete m_facade;
    m_facade = &facade;
    m_deleteFacade = false;
}

bool
MSWindowsClipboard::emptyUnowned()
{
    LOG_DEBUG("empty clipboard");

    // empty the clipboard (and take ownership)
    if (!EmptyClipboard()) {
        // unable to cause this in integ tests, but this error has never
        // actually been reported by users.
        LOG_DEBUG("failed to grab clipboard");
        return false;
    }

    return true;
}

bool
MSWindowsClipboard::clear()
{
    m_addedBitmap = false;
    s_delayedPng.clear();

    if (!emptyUnowned()) {
        return false;
    }

    // mark clipboard as being owned by Quantum vKVM
    HGLOBAL data = GlobalAlloc(GMEM_MOVEABLE | GMEM_DDESHARE, 1);
    if (nullptr == SetClipboardData(getOwnershipFormat(), data)) {
        LOG_DEBUG("failed to set clipboard data");
        GlobalFree(data);
        return false;
    }

    return true;
}

void
MSWindowsClipboard::add(EFormat format, const std::string& data)
{
    LOG_DEBUG("add %zu bytes to clipboard format: %d", data.size(), format);

    // convert data to win32 form
    for (auto index = m_converters.begin(); index != m_converters.end(); ++index) {
        IMSWindowsClipboardConverter* converter = *index;

        // skip converters for other formats
        if (converter->getFormat() == format) {
            HANDLE win32Data = converter->fromIClipboard(data);
            if (win32Data != nullptr) {
                UINT win32Format = converter->getWin32Format();
                m_facade->write(win32Data, win32Format);
            }
        }
    }

    // formats are added in EFormat order, so a bitmap that came along with
    // the PNG has been added already. without one, promise a bitmap that is
    // only decoded if an app asks for it (see renderFormat()).
    if (format == kBitmap) {
        m_addedBitmap = true;
    }
    else if (format == kPNG && !m_addedBitmap && !data.empty()) {
        s_delayedPng = data;
        SetClipboardData(CF_DIB, nullptr);
    }
}

void
MSWindowsClipboard::renderFormat(UINT format)
{
    // the requesting app has the clipboard open
    if (format != CF_DIB || s_delayedPng.empty()) {
        return;
    }
    HANDLE dib = MSWindowsClipboardPNGConverter::decodeToDIB(s_delayedPng);
    if (dib != nullptr && SetClipboardData(CF_DIB, dib) == nullptr) {
        GlobalFree(dib);
    }
}

void
MSWindowsClipboard::renderAllFormats(HWND window)
{
    // we're going away while still owning the clipboard: render now so the
    // bitmap stays available
    if (s_delayedPng.empty() || !OpenClipboard(window)) {
        return;
    }
    if (GetClipboardOwner() == window) {
        renderFormat(CF_DIB);
    }
    CloseClipboard();
}

void
MSWindowsClipboard::discardDelayedFormats()
{
    s_delayedPng.clear();
}

bool
MSWindowsClipboard::open(Time time) const
{
    LOG_DEBUG("open clipboard");

    // the clipboard can be open in one place at a time.  right after it
    // changed, the program that changed it (e.g. a screenshot tool still
    // writing the image) or others reacting to the change may have it
    // open: error 5 (access denied).  when asked to (setOpenRetry()),
    // retry for a moment instead of failing at once.
    const int attempts = m_openRetry ? 30 : 1;   // 10 ms apart
    DWORD error = 0;
    for (int attempt = 0; attempt < attempts; ++attempt) {
        if (attempt > 0) {
            Sleep(10);
        }
        if (OpenClipboard(m_window)) {
            if (attempt > 0) {
                LOG_DEBUG("opened clipboard after %d attempts", attempt + 1);
            }
            m_time = time;
            return true;
        }
        error = GetLastError();
        if (error != ERROR_ACCESS_DENIED) {
            break;
        }
    }

    // say who has it open, to tell a busy clipboard from a stuck program
    DWORD holderProcess = 0;
    HWND holder = GetOpenClipboardWindow();
    if (holder != nullptr) {
        GetWindowThreadProcessId(holder, &holderProcess);
    }
    LOG_WARN("failed to open clipboard: %lu (open by process %lu)",
             static_cast<unsigned long>(error), static_cast<unsigned long>(holderProcess));
    return false;
}

void
MSWindowsClipboard::close() const
{
    LOG_DEBUG("close clipboard");
    CloseClipboard();
}

IClipboard::Time
MSWindowsClipboard::getTime() const
{
    return m_time;
}

bool
MSWindowsClipboard::has(EFormat format) const
{
    // send images as PNG only when the copying app provides it and every
    // screen can receive it: a 4K screenshot is a few MB as PNG instead of
    // ~33 MB as an uncompressed bitmap
    if (format == kBitmap && m_pngOnly &&
            IsClipboardFormatAvailable(MSWindowsClipboardPNGConverter::win32Format())) {
        return false;
    }

    for (auto index = m_converters.begin(); index != m_converters.end(); ++index) {
        IMSWindowsClipboardConverter* converter = *index;
        if (converter->getFormat() == format) {
            if (IsClipboardFormatAvailable(converter->getWin32Format())) {
                return true;
            }
        }
    }
    return false;
}

std::string MSWindowsClipboard::get(EFormat format) const
{
    // find the converter for the first clipboard format we can handle
    IMSWindowsClipboardConverter* converter = nullptr;
    for (auto index = m_converters.begin(); index != m_converters.end(); ++index) {

        converter = *index;
        if (converter->getFormat() == format) {
            break;
        }
        converter = nullptr;
    }

    // if no converter then we don't recognize any formats
    if (converter == nullptr) {
        LOG_WARN("no converter for format %d", format);
        return {};
    }

    // get a handle to the clipboard data
    HANDLE win32Data = GetClipboardData(converter->getWin32Format());
    if (win32Data == nullptr) {
        // nb: can't cause this using integ tests; this is only caused when
        // the selected converter returns an invalid format -- which you
        // cannot cause using public functions.
        return {};
    }

    // convert
    return converter->toIClipboard(win32Data);
}

void
MSWindowsClipboard::clearConverters()
{
    for (auto index = m_converters.begin(); index != m_converters.end(); ++index) {
        delete *index;
    }
    m_converters.clear();
}

bool MSWindowsClipboard::is_owned_by_us()
{
    // create ownership format if we haven't yet
    if (s_ownershipFormat == 0) {
        s_ownershipFormat = RegisterClipboardFormat(TEXT("QuantumvKVMOwnership"));
    }
    return (IsClipboardFormatAvailable(getOwnershipFormat()) != 0);
}

UINT
MSWindowsClipboard::getOwnershipFormat()
{
    // create ownership format if we haven't yet
    if (s_ownershipFormat == 0) {
        s_ownershipFormat = RegisterClipboardFormat(TEXT("QuantumvKVMOwnership"));
    }

    // return the format
    return s_ownershipFormat;
}

} // namespace qvkvm
