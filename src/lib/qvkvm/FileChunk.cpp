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

#include "qvkvm/FileChunk.h"

#include "qvkvm/ProtocolUtil.h"
#include "qvkvm/protocol_types.h"
#include "io/IStream.h"
#include "base/Stopwatch.h"
#include "base/String.h"
#include "base/Log.h"

#include <algorithm>

namespace qvkvm {

// the largest file accepted from the other computer (held in memory)
static const std::size_t kMaxFileSize = static_cast<std::size_t>(2) * 1024 * 1024 * 1024 - 1;

static const std::uint16_t kIntervalThreshold = 1;

FileChunk FileChunk::start(std::size_t size)
{
    FileChunk chunk;
    chunk.mark_ = kDataStart;
    chunk.data_ = std::to_string(size);
    return chunk;
}

FileChunk FileChunk::data(std::uint8_t* data, size_t dataSize)
{
    FileChunk chunk;
    chunk.mark_ = kDataChunk;
    chunk.data_ = std::string(reinterpret_cast<char*>(data), dataSize);
    return chunk;
}

FileChunk FileChunk::end()
{
    FileChunk chunk;
    chunk.mark_ = kDataEnd;
    return chunk;
}

int FileChunk::assemble(qvkvm::IStream* stream, std::string& dataReceived, size_t& expectedSize)
{
    // parse
    std::uint8_t mark = 0;
    std::string content;
    static size_t receivedDataSize;
    static double elapsedTime;
    static Stopwatch stopwatch;

    if (!ProtocolUtil::readf(stream, kMsgDFileTransfer + 4, &mark, &content)) {
        return kError;
    }

    switch (mark) {
    case kDataStart:
        dataReceived.clear();
        expectedSize = qvkvm::string::stringToSizeType(content);
        // the size comes from the other computer, and the file is held in
        // memory: without a limit it could send until memory ran out
        if (expectedSize > kMaxFileSize) {
            LOG_ERR("refused a file transfer of %zu bytes, more than the limit of %zu",
                    expectedSize, kMaxFileSize);
            expectedSize = 0;
            return kError;
        }
        receivedDataSize = 0;
        elapsedTime = 0;
        stopwatch.reset();

        if (CLOG->getFilter() >= kDEBUG2) {
            LOG_DEBUG2("recv file size=%s", content.c_str());
            stopwatch.start();
        }
        return kStart;

    case kDataChunk:
        // the peer said how much it sends: more than that grew the buffer
        // without limit, and only failed at the end
        if (content.size() > expectedSize - (std::min)(expectedSize, dataReceived.size())) {
            LOG_ERR("file transfer data exceeds the expected size=%zu", expectedSize);
            return kError;
        }
        dataReceived.append(content);
        if (CLOG->getFilter() >= kDEBUG2) {
                LOG_DEBUG2("recv file chunk size=%zi", content.size());
                double interval = stopwatch.getTime();
                receivedDataSize += content.size();
                LOG_DEBUG2("recv file interval=%f s", interval);
                if (interval >= kIntervalThreshold) {
                    double averageSpeed = receivedDataSize / interval / 1000;
                    LOG_DEBUG2("recv file average speed=%f kb/s", averageSpeed);

                    receivedDataSize = 0;
                    elapsedTime += interval;
                    stopwatch.reset();
                }
            }
        return kNotFinish;

    case kDataEnd:
        if (expectedSize != dataReceived.size()) {
            LOG_ERR("corrupted file data, expected size=%zd actual size=%zd", expectedSize, dataReceived.size());
            return kError;
        }

        if (CLOG->getFilter() >= kDEBUG2) {
            LOG_DEBUG2("file transfer finished");
            elapsedTime += stopwatch.getTime();
            double averageSpeed = expectedSize / elapsedTime / 1000;
            LOG_DEBUG2("file transfer finished: total time consumed=%f s", elapsedTime);
            LOG_DEBUG2("file transfer finished: total data received=%zi kb", expectedSize / 1000);
            LOG_DEBUG2("file transfer finished: total average speed=%f kb/s", averageSpeed);
        }
        return kFinish;
        default:
            break;
    }

    return kError;
}

} // namespace qvkvm
