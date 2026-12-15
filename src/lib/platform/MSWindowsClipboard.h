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

#pragma once

#include "platform/MSWindowsClipboardFacade.h"
#include "qvkvm/IClipboard.h"

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

#include <vector>

namespace qvkvm {

class IMSWindowsClipboardConverter;
class IMSWindowsClipboardFacade;

//! Microsoft windows clipboard implementation
class MSWindowsClipboard : public IClipboard {
public:
    MSWindowsClipboard(HWND window);
    MSWindowsClipboard(HWND window, IMSWindowsClipboardFacade &facade);
    virtual ~MSWindowsClipboard();

    //! Empty clipboard without ownership
    /*!
    Take ownership of the clipboard and clear all data from it.
    This must be called between a successful open() and close().
    Return false if the clipboard ownership could not be taken;
    the clipboard should not be emptied in this case.  Unlike
    empty(), is_owned_by_us() will return false when emptied
    this way.  This is useful when Quantum vKVM wants to put data on
    clipboard but pretend (to itself) that some other app did it.
    When using empty(), Quantum vKVM assumes the data came from the
    server and doesn't need to be sent back.  emptyUnowned()
    makes Quantum vKVM send the data to the server.
    */
    bool emptyUnowned();

    //! Test if clipboard is owned by Quantum vKVM
    static bool is_owned_by_us();

    // IClipboard overrides
    virtual bool clear();
    virtual void add(EFormat, const std::string& data);
    using IClipboard::add;   // converts the data anyway: nothing to move
    virtual bool open(Time) const;
    virtual void close() const;
    virtual Time getTime() const;
    virtual bool has(EFormat) const;
    virtual std::string get(EFormat) const;

    void setFacade(IMSWindowsClipboardFacade& facade);

    //! Read images as PNG only
    /*!
    When true and the copying app offers PNG, images are read as PNG only,
    without the much larger bitmap. Only allowed when every screen can
    receive PNG (see kOptionClipboardPngOnly).
    */
    void setPngOnly(bool pngOnly) { m_pngOnly = pngOnly; }

    //! Retry open() for a moment if another program has the clipboard open
    /*!
    For reading a clipboard that just changed: the program that changed it,
    and others reacting to the change, may still have it open.
    */
    void setOpenRetry(bool retry) { m_openRetry = retry; }

    //! @name delayed rendering
    /*!
    PNG received without a bitmap is put on the clipboard together with a
    promise of a bitmap (CF_DIB), for apps that only take bitmaps. It is
    only decoded if an app asks for it. The window that owns the clipboard
    must forward these messages.
    */
    //@{
    //! Handle WM_RENDERFORMAT
    static void renderFormat(UINT format);
    //! Handle WM_RENDERALLFORMATS
    static void renderAllFormats(HWND window);
    //! Handle WM_DESTROYCLIPBOARD
    static void discardDelayedFormats();
    //@}

private:
    void clearConverters();

    UINT convertFormatToWin32(EFormat) const;
    HANDLE convertTextToWin32(const std::string& data) const;
    std::string convertTextFromWin32(HANDLE) const;

    static UINT getOwnershipFormat();

private:
    typedef std::vector<IMSWindowsClipboardConverter*> ConverterList;

    HWND m_window;
    mutable Time m_time;
    ConverterList m_converters;
    static UINT            s_ownershipFormat;
    IMSWindowsClipboardFacade* m_facade;
    bool m_deleteFacade;
    bool m_pngOnly = false;
    bool m_openRetry = false;
    bool m_addedBitmap = false;

    // PNG data a promised bitmap is decoded from
    static std::string s_delayedPng;
};

//! Clipboard format converter interface
/*!
This interface defines the methods common to all win32 clipboard format
converters.
*/
class IMSWindowsClipboardConverter {
public:
    virtual ~IMSWindowsClipboardConverter() { }
    // accessors

    // return the clipboard format this object converts from/to
    virtual IClipboard::EFormat
                        getFormat() const = 0;

    // return the atom representing the win32 clipboard format that
    // this object converts from/to
    virtual UINT getWin32Format() const = 0;

    // convert from the IClipboard format to the win32 clipboard format.
    // the input data must be in the IClipboard format returned by
    // getFormat().  the return data will be in the win32 clipboard
    // format returned by getWin32Format(), allocated by GlobalAlloc().
    virtual HANDLE fromIClipboard(const std::string&) const = 0;

    // convert from the win32 clipboard format to the IClipboard format
    // (i.e., the reverse of fromIClipboard()).
    virtual std::string toIClipboard(HANDLE data) const = 0;
};

} // namespace qvkvm
