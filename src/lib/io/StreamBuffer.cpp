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

#include "io/StreamBuffer.h"

#include <cassert>
#include <cstring>

// read bytes are only dropped once there are this many and they are at
// least half of the buffer, so dropping them copies little and rarely
static const std::size_t kCompactSize = 64 * 1024;

// an empty buffer gives back its memory if it holds more than this, so
// a large transfer, e.g. a clipboard, does not keep it forever
static const std::size_t kKeepCapacity = 1024 * 1024;

const void* StreamBuffer::peek(std::uint32_t n)
{
    assert(n <= getSize());
    if (n == 0) {
        return nullptr;
    }
    return m_data.data() + m_head;
}

void StreamBuffer::pop(std::uint32_t n)
{
    if (n >= getSize()) {
        clear();
        return;
    }
    m_head += n;
    if (m_head >= kCompactSize && m_head * 2 >= m_data.size()) {
        m_data.erase(m_data.begin(), m_data.begin() + m_head);
        m_head = 0;
    }
}

void StreamBuffer::write(const void* vdata, std::uint32_t n)
{
    assert(vdata != nullptr);
    if (n == 0) {
        return;
    }
    const std::uint8_t* data = static_cast<const std::uint8_t*>(vdata);
    m_data.insert(m_data.end(), data, data + n);
}

void StreamBuffer::clear()
{
    if (m_data.capacity() > kKeepCapacity) {
        std::vector<std::uint8_t>().swap(m_data);
    } else {
        m_data.clear();
    }
    m_head = 0;
}
