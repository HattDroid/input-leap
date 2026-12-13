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

#include "base/EventTarget.h"
#include "inputleap/Fwd.h"
#include "inputleap/IClient.h"

namespace inputleap {

class IClientConnection;
class IStream;

//! Generic proxy for client or primary
class BaseClientProxy : public IClient, public EventTarget {
public:
    /*!
    \c name is the name of the client.
    */
    BaseClientProxy(const std::string& name);
    ~BaseClientProxy();

    //! @name manipulators
    //@{

    //! Save cursor position
    /*!
    Save the position of the cursor when jumping from client.
    */
    void setJumpCursorPos(std::int32_t x, std::int32_t y);

    //! Set the image formats the screen can receive
    /*!
    Bitmask of (1 << IClipboard::EFormat), as reported by the screen.
    */
    void setClipboardImageFormats(std::uint32_t formats) { m_clipboardImageFormats = formats; }

    //! Set the clipboard features of the screen (EClipboardFeatures)
    void setClipboardFeatures(std::uint32_t features) { m_clipboardFeatures = features; }

    //! Tell the screen a clipboard has the same contents as another
    /*!
    Used instead of setClipboard() when the clipboard is the same single
    clipboard as \c source on the screen it came from. The screen fills it
    in from \c source if \c fill is true, otherwise leaves it alone. Only
    called for screens that reported kClipboardFeatureMirror.
    */
    virtual void mirrorClipboard(ClipboardID id, ClipboardID source, bool fill)
    {
        (void) id; (void) source; (void) fill;
    }

    //! Send a clipboard given its marshalled contents \c data
    /*!
    Like setClipboard().  By default \c data is unmarshalled into a
    temporary clipboard for setClipboard().
    */
    virtual void setClipboardData(ClipboardID id, const std::string& data);

    //! Hand over the marshalled clipboard received from the screen
    /*!
    Returns the contents of clipboard \c id last received from the screen
    and forgets them, so that they are not kept twice, or an empty string
    if they must be read with getClipboard().
    */
    virtual std::string takeClipboardData(ClipboardID id)
    {
        (void) id;
        return {};
    }

    //@}
    //! @name accessors
    //@{

    //! Get cursor position
    /*!
    Get the position of the cursor when last jumping from client.
    */
    void getJumpCursorPos(std::int32_t& x, std::int32_t& y) const;

    //! Get cursor position
    /*!
    Return if this proxy is for client or primary.
    */
    virtual bool isPrimary() const { return false; }

    //! Get the image formats the screen can receive
    /*!
    Bitmask of (1 << IClipboard::EFormat); 0 if the screen did not report
    them, which older versions and other programs don't.
    */
    std::uint32_t getClipboardImageFormats() const { return m_clipboardImageFormats; }

    //! Get the clipboard features of the screen (EClipboardFeatures)
    std::uint32_t getClipboardFeatures() const { return m_clipboardFeatures; }

    //@}

    // IClient overrides
    virtual void sendDragInfo(std::uint32_t fileCount, const char* info, size_t size) = 0;
    virtual void file_chunk_sending(const FileChunk& chunk) = 0;
    std::string getName() const override;
    virtual IClientConnection& get_conn() const = 0;

private:
    std::string m_name;
    std::int32_t m_x, m_y;
    std::uint32_t m_clipboardImageFormats = 0;
    std::uint32_t m_clipboardFeatures = 0;
};

} // namespace inputleap
