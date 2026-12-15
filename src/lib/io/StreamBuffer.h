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

#include <cstddef>
#include <cstdint>
#include <vector>

//! FIFO of bytes
/*!
This class maintains a FIFO (first-in, first-out) buffer of bytes, kept
contiguous so that any number of bytes can be read without copying.
*/
class StreamBuffer {
public:
    //! @name manipulators
    //@{

    //! Read data without removing from buffer
    /*!
    Return a pointer to memory with the next \c n bytes in the buffer
    (which must be <= getSize()).  The caller must not modify the returned
    memory nor delete it.  The pointer is valid until the next pop() or
    write().
    */
    const void* peek(std::uint32_t n);

    //! Discard data
    /*!
    Discards the next \c n bytes.  If \c n >= getSize() then the buffer
    is cleared.
    */
    void pop(std::uint32_t n);

    //! Write data to buffer
    /*!
    Appends \c n bytes from \c data to the buffer.
    */
    void write(const void* data, std::uint32_t n);

    //@}
    //! @name accessors
    //@{

    //! Get size of buffer
    /*!
    Returns the number of bytes in the buffer.
    */
    std::uint32_t getSize() const
    {
        return static_cast<std::uint32_t>(m_data.size() - m_head);
    }

    //@}

private:
    void clear();

    // the bytes before m_head were already read
    std::vector<std::uint8_t> m_data;
    std::size_t m_head = 0;
};
