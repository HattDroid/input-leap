/*
 * Quantum vKVM -- mouse and keyboard sharing utility
 * Copyright (C) 2012-2016 Symless Ltd.
 * Copyright (C) 2004 Chris Schoeneman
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

#include "qvkvm/IClipboard.h"

#include <Carbon/Carbon.h>
#include <memory>
#include <string>
#include <vector>

namespace qvkvm {

class IOSXClipboardConverter;

//! OS X clipboard implementation
/*!
The general pasteboard.  Text and HTML go through the converters; images
are read from and written as PNG and BMP, converting between image types
as needed (see get() and close()).
*/
class OSXClipboard : public IClipboard {
public:
    OSXClipboard();
    ~OSXClipboard() override;

    // IClipboard overrides
    bool clear() override;
    void add(EFormat, const std::string& data) override;
    bool open(Time) const override;
    void close() const override;
    Time getTime() const override;
    bool has(EFormat) const override;
    std::string get(EFormat) const override;

    //! Check for a change by another program
    /*!
    Returns true if another program put something on the pasteboard since
    the last call.  Our own changes don't count.
    */
    bool synchronize();

    //! Send images as PNG only
    /*!
    If \c true, an image isn't also converted to a bitmap when read: every
    screen can receive PNG.
    */
    void setPngOnly(bool pngOnly) { m_pngOnly = pngOnly; }

private:
    bool getFirstItem(PasteboardItemID& item) const;
    bool hasFlavor(PasteboardItemID item, CFStringRef flavor) const;
    std::string getFlavor(PasteboardItemID item, CFStringRef flavor) const;
    void putFlavor(CFStringRef flavor, const std::string& data) const;
    CFStringRef findImageFlavor(PasteboardItemID item) const;
    std::string getPNG(PasteboardItemID item) const;
    std::string getBitmap(PasteboardItemID item) const;

private:
    typedef std::vector<std::unique_ptr<IOSXClipboardConverter>> ConverterList;

    mutable Time m_time;
    ConverterList m_converters;
    PasteboardRef m_pboard;
    bool m_pngOnly = false;

    // images added since the last clear(): one without a PNG gets a PNG too
    // in close()
    mutable std::string m_addedImage;
    mutable bool m_addedPNG = false;
};

//! Clipboard format converter interface
/*!
This interface defines the methods common to all Scrap book format
*/
class IOSXClipboardConverter {
public:
    virtual ~IOSXClipboardConverter() { }
    //! @name accessors
    //@{

    //! Get clipboard format
    /*!
    Return the clipboard format this object converts from/to.
    */
    virtual IClipboard::EFormat
                        getFormat() const = 0;

    //! returns the scrap flavor type that this object converts from/to
    virtual CFStringRef getOSXFormat() const = 0;

    //! Convert from IClipboard format
    /*!
    Convert from the IClipboard format to the Carbon scrap format.
    The input data must be in the IClipboard format returned by
    getFormat().  The return data will be in the scrap
    format returned by getOSXFormat().
    */
    virtual std::string fromIClipboard(const std::string&) const = 0;

    //! Convert to IClipboard format
    /*!
    Convert from the carbon scrap format to the IClipboard format
    (i.e., the reverse of fromIClipboard()).
    */
    virtual std::string toIClipboard(const std::string&) const = 0;

    //@}
};

} // namespace qvkvm
