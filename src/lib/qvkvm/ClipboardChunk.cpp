/*
 * Quantum vKVM -- mouse and keyboard sharing utility
 * Copyright (C) 2015-2016 Symless Ltd.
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

#include "qvkvm/ClipboardChunk.h"

#include "qvkvm/ProtocolUtil.h"
#include "qvkvm/protocol_types.h"
#include "io/IStream.h"
#include "base/Log.h"
#include "base/String.h"
#include <cstring>

#include <algorithm>

namespace qvkvm {

ClipboardID ClipboardChunk::s_mirrorSource = 0;

ClipboardChunk ClipboardChunk::start(ClipboardID id, std::uint32_t sequence,
                                     const std::size_t& size)
{
    ClipboardChunk chunk;
    chunk.id_ = id;
    chunk.sequence_ = sequence;
    chunk.mark_ = kDataStart;
    chunk.data_ = std::to_string(size);
    return chunk;
}

ClipboardChunk ClipboardChunk::data(ClipboardID id, std::uint32_t sequence,
                                    std::string data)
{
    ClipboardChunk chunk;
    chunk.id_ = id;
    chunk.sequence_ = sequence;
    chunk.mark_ = kDataChunk;
    chunk.data_ = std::move(data);
    return chunk;
}

ClipboardChunk ClipboardChunk::end(ClipboardID id, std::uint32_t sequence)
{
    ClipboardChunk chunk;
    chunk.id_ = id;
    chunk.sequence_ = sequence;
    chunk.mark_ = kDataEnd;
    return chunk;
}

ClipboardChunk ClipboardChunk::mirror(ClipboardID id, std::uint32_t sequence,
                                      ClipboardID source)
{
    ClipboardChunk chunk;
    chunk.id_ = id;
    chunk.sequence_ = sequence;
    chunk.mark_ = kDataMirror;
    chunk.data_ = std::string(1, static_cast<char>(source));
    return chunk;
}

// the expected size used to be kept here, one for all connections: on the
// server, clipboards coming from two clients at once (one leaving while the
// other's large transfer is still arriving) overwrote each other's, and both
// transfers failed
int ClipboardChunk::assemble(qvkvm::IStream* stream, std::string& dataCached,
                             std::size_t& expectedSize, ClipboardID& id,
                             std::uint32_t& sequence)
{
    std::uint8_t mark;
    std::string data;

    if (!ProtocolUtil::readf(stream, kMsgDClipboard + 4, &id, &sequence, &mark, &data)) {
        return kError;
    }

    if (mark == kDataStart) {
        expectedSize = qvkvm::string::stringToSizeType(data);
        LOG_DEBUG("start receiving clipboard data");
        dataCached.clear();
        // the size comes from the other computer: without a limit it could
        // send until memory ran out
        static const std::size_t kMaxClipboardSize = 1024 * 1024 * 1024;
        if (expectedSize > kMaxClipboardSize) {
            LOG_ERR("refused clipboard data of %zu bytes, more than the limit of %zu",
                    expectedSize, kMaxClipboardSize);
            expectedSize = 0;
            return kError;
        }
        // make room for all of it at once: growing it chunk by chunk copied
        // a large image many times and left up to twice the memory in use.
        // (bounded, since the size comes from the other computer.)
        static const std::size_t kMaxReserve = 256 * 1024 * 1024;
        dataCached.reserve((std::min)(expectedSize, kMaxReserve));
        return kStart;
    }
    else if (mark == kDataChunk) {
        // more than announced grew the buffer without limit, and only
        // failed at the end
        if (data.size() > expectedSize - (std::min)(expectedSize, dataCached.size())) {
            LOG_ERR("clipboard data exceeds the expected size=%zu", expectedSize);
            return kError;
        }
        dataCached.append(data);
        return kNotFinish;
    }
    else if (mark == kDataMirror) {
        // the source clipboard id is the data; dataCached is left alone
        if (id >= kClipboardEnd || data.size() != 1 ||
            static_cast<ClipboardID>(data[0]) >= kClipboardEnd) {
            return kError;
        }
        s_mirrorSource = static_cast<ClipboardID>(data[0]);
        return kMirror;
    }
    else if (mark == kDataEnd) {
        // validate
        if (id >= kClipboardEnd) {
            return kError;
        }
        else if (expectedSize != dataCached.size()) {
            LOG_ERR("corrupted clipboard data, expected size=%zd actual size=%zd", expectedSize, dataCached.size());
            return kError;
        }
        return kFinish;
    }

    LOG_ERR("clipboard transmission failed: unknown error");
    return kError;
}

} // namespace qvkvm
