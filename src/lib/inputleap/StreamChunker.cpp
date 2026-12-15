/*
 * InputLeap -- mouse and keyboard sharing utility
 * Copyright (C) 2013-2016 Symless Ltd.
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

#include "inputleap/StreamChunker.h"

#include "inputleap/FileChunk.h"
#include "inputleap/ClipboardChunk.h"
#include "inputleap/protocol_types.h"
#include "base/EventTypes.h"
#include "base/Event.h"
#include "base/IEventQueue.h"
#include "base/EventTypes.h"
#include "base/Log.h"
#include "base/String.h"
#include "io/filesystem.h"

#include <fstream>
#include <stdexcept>

namespace inputleap {

static const size_t g_chunkSize = 32 * 1024; //32kb
static const std::size_t g_chunksPerKeepAlive = 16;

std::atomic<bool> StreamChunker::s_isChunkingFile{false};
std::atomic<bool> StreamChunker::s_interruptFile{false};

void StreamChunker::sendFile(const char* filename, IEventQueue* events,
                             const EventTarget* event_target)
{
    // an interruption meant for an earlier transfer that had already ended
    // would abort this one
    s_interruptFile = false;
    s_isChunkingFile = true;

    // a UTF-8 name, see DragInformation::isFileValid()
    std::fstream file;
    open_utf8_path(file, fs::u8path(filename), std::ios::in | std::ios::binary);

    if (!file.is_open()) {
        // (this stayed set, so a later interruption hit the next transfer)
        s_isChunkingFile = false;
        throw std::runtime_error("failed to open file");
    }

    // check file size
    file.seekg (0, std::ios::end);
    size_t size = static_cast<size_t>(file.tellg());

    // send first message (file size)
    auto size_message = FileChunk::start(size);

    events->add_event(EventType::FILE_CHUNK_SENDING, event_target,
                      create_event_data<FileChunk>(size_message));

    // send chunk messages with a fixed chunk size
    size_t sentLength = 0;
    size_t chunkSize = g_chunkSize;
    file.seekg (0, std::ios::beg);

    while (true) {
        if (s_interruptFile) {
            s_interruptFile = false;
            LOG_DEBUG("file transmission interrupted");
            break;
        }

        events->add_event(EventType::FILE_KEEPALIVE, event_target);

        // make sure we don't read too much from the mock data.
        if (sentLength + chunkSize > size) {
            chunkSize = size - sentLength;
        }

        char* chunkData = new char[chunkSize];
        file.read(chunkData, chunkSize);
        std::uint8_t* data = reinterpret_cast<std::uint8_t*>(chunkData);
        FileChunk fileChunk = FileChunk::data(data, chunkSize);
        delete[] chunkData;

        events->add_event(EventType::FILE_CHUNK_SENDING, event_target,
                          create_event_data<FileChunk>(fileChunk));

        sentLength += chunkSize;
        file.seekg (sentLength, std::ios::beg);

        if (sentLength == size) {
            break;
        }
    }

    // send last message
    FileChunk end = FileChunk::end();

    events->add_event(EventType::FILE_CHUNK_SENDING, event_target,
                      create_event_data<FileChunk>(end));

    file.close();

    s_isChunkingFile = false;
}

void StreamChunker::sendClipboard(const std::string& data, std::size_t size, ClipboardID id,
                                  std::uint32_t sequence, IEventQueue* events,
                                  const EventTarget* event_target)
{
    // send first message (data size)
    ClipboardChunk size_message = ClipboardChunk::start(id, sequence, size);

    events->add_event(EventType::CLIPBOARD_SENDING, event_target,
                      create_event_data<ClipboardChunk>(std::move(size_message)));

    // send clipboard chunk with a fixed size
    size_t sentLength = 0;
    size_t chunkSize = g_chunkSize;
    std::size_t chunkCount = 0;

    while (true) {
        // the receiver resets its keep alive alarm on these: one per
        // 512 KiB is plenty for that, a keep alive (and its echo) per
        // 32 KiB chunk was a message more each way for every chunk
        if (chunkCount++ % g_chunksPerKeepAlive == 0) {
            events->add_event(EventType::FILE_KEEPALIVE, event_target);
        }

        // make sure we don't read too much from the mock data.
        if (sentLength + chunkSize > size) {
            chunkSize = size - sentLength;
        }

        // the only copy of the data: into the chunk, which is then moved
        ClipboardChunk data_chunk =
            ClipboardChunk::data(id, sequence, data.substr(sentLength, chunkSize));

        events->add_event(EventType::CLIPBOARD_SENDING, event_target,
                          create_event_data<ClipboardChunk>(std::move(data_chunk)));

        sentLength += chunkSize;
        if (sentLength == size) {
            break;
        }
    }

    // send last message
    ClipboardChunk end = ClipboardChunk::end(id, sequence);

    events->add_event(EventType::CLIPBOARD_SENDING, event_target,
                      create_event_data<ClipboardChunk>(std::move(end)));

    LOG_DEBUG("sent clipboard size=%zd", sentLength);
}

void
StreamChunker::interruptFile()
{
    if (s_isChunkingFile) {
        s_interruptFile = true;
        LOG_INFO("previous dragged file has become invalid");
    }
}

} // namespace inputleap
