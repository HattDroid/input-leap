/*
 * InputLeap -- mouse and keyboard sharing utility
 * Copyright (C) 2012-2016 Symless Ltd.
 * Copyright (C) 2012 Nick Bolton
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

#include "ipc/IpcClientProxy.h"

#include "ipc/Ipc.h"
#include "ipc/IpcMessage.h"
#include "inputleap/ProtocolUtil.h"
#include "inputleap/protocol_types.h"
#include "io/IStream.h"
#include "arch/Arch.h"
#include "base/Log.h"

#include <cstring>

namespace inputleap {

IpcClientProxy::IpcClientProxy(std::unique_ptr<IStream>&& stream, IEventQueue* events) :
    stream_(std::move(stream)),
    m_clientType(kIpcClientUnknown),
    m_disconnecting(false),
    m_events(events)
{
    m_events->add_handler(EventType::STREAM_INPUT_READY, stream_->get_event_target(),
                          [this](const auto& e){ handle_data(); });
    m_events->add_handler(EventType::STREAM_OUTPUT_ERROR, stream_->get_event_target(),
                          [this](const auto& e){ handle_write_error(); });
    m_events->add_handler(EventType::STREAM_INPUT_SHUTDOWN, stream_->get_event_target(),
                          [this](const auto& e){ handle_disconnect(); });
    m_events->add_handler(EventType::STREAM_OUTPUT_SHUTDOWN, stream_->get_event_target(),
                          [this](const auto& e){ handle_write_error(); });
}

IpcClientProxy::~IpcClientProxy()
{
    m_events->remove_handler(EventType::STREAM_INPUT_READY, stream_->get_event_target());
    m_events->remove_handler(EventType::STREAM_OUTPUT_ERROR, stream_->get_event_target());
    m_events->remove_handler(EventType::STREAM_INPUT_SHUTDOWN, stream_->get_event_target());
    m_events->remove_handler(EventType::STREAM_OUTPUT_SHUTDOWN, stream_->get_event_target());

    // Ensure that client proxy is not deleted from below some active client feet
    {
        std::lock_guard<std::mutex> lock_read(m_readMutex);
        std::lock_guard<std::mutex> lock_write(m_writeMutex);
    }
}

void IpcClientProxy::handle_disconnect()
{
    disconnect();
    LOG_DEBUG("ipc client disconnected");
}

void IpcClientProxy::handle_write_error()
{
    disconnect();
    LOG_DEBUG("ipc client write error");
}

void IpcClientProxy::handle_data()
{
    // don't allow the dtor to destroy the stream while we're using it.
    std::lock_guard<std::mutex> lock(m_readMutex);

    LOG_DEBUG("start ipc handle data");

    // take all that has arrived: a message may come in several pieces, and
    // the stream says input is ready again only once it has been emptied
    // (a partial code or body used to be taken for an invalid message or a
    // hang-up)
    std::uint8_t chunk[4096];
    std::uint32_t n;
    while ((n = stream_->read(chunk, sizeof(chunk))) != 0) {
        read_buffer_.append(reinterpret_cast<const char*>(chunk), n);
    }

    while (read_buffer_.size() >= 4) {
        const char* data = read_buffer_.data();
        LOG_DEBUG("ipc read: %c%c%c%c", data[0], data[1], data[2], data[3]);

        std::size_t size = 0;
        EventDataBase* event_data = nullptr;
        if (memcmp(data, kIpcMsgHello, 4) == 0) {
            // code, 1 byte client type
            if (read_buffer_.size() < 5) {
                break;
            }
            m_clientType = static_cast<EIpcClientType>(static_cast<std::uint8_t>(data[4]));
            event_data = create_event_data<IpcHelloMessage>(IpcHelloMessage(m_clientType));
            size = 5;
        }
        else if (memcmp(data, kIpcMsgCommand, 4) == 0) {
            // code, 4 byte length, command, 1 byte elevate
            if (read_buffer_.size() < 8) {
                break;
            }
            std::uint32_t len = ipc_read_uint32(data + 4);
            if (len > PROTOCOL_MAX_STRING_LENGTH) {
                LOG_ERR("ipc message too long");
                read_buffer_.clear();
                disconnect();
                return;
            }
            if (read_buffer_.size() < 9 + static_cast<std::size_t>(len)) {
                break;
            }
            event_data = create_event_data<IpcCommandMessage>(
                        IpcCommandMessage(read_buffer_.substr(8, len), data[8 + len] != 0));
            size = 9 + static_cast<std::size_t>(len);
        }
        else {
            // the stream is closed: don't post an empty message or read on
            LOG_ERR("invalid ipc message");
            read_buffer_.clear();
            disconnect();
            return;
        }

        read_buffer_.erase(0, size);
        m_events->add_event(EventType::IPC_CLIENT_PROXY_MESSAGE_RECEIVED, this, event_data);
    }

    LOG_DEBUG("finished ipc handle data");
}

void
IpcClientProxy::send(const IpcMessage& message)
{
    // don't allow other threads to write until we've finished the entire
    // message. stream write is locked, but only for that single write.
    // also, don't allow the dtor to destroy the stream while we're using it.
    std::lock_guard<std::mutex> lock(m_writeMutex);

    LOG_DEBUG4("ipc write: %d", message.type());

    switch (message.type()) {
    case kIpcLogLine: {
        const IpcLogLineMessage& llm = static_cast<const IpcLogLineMessage&>(message);
        const std::string logLine = llm.logLine();
        ProtocolUtil::writef(stream_.get(), kIpcMsgLogLine, &logLine);
        break;
    }

    case kIpcShutdown:
        ProtocolUtil::writef(stream_.get(), kIpcMsgShutdown);
        break;

    default:
        LOG_ERR("ipc message not supported: %d", message.type());
        break;
    }
}

void
IpcClientProxy::disconnect()
{
    // once: a write error and the input shutdown that follows it both
    // end up here
    if (m_disconnecting) {
        return;
    }
    LOG_DEBUG("ipc disconnect, closing stream");
    m_disconnecting = true;
    stream_->close();
    m_events->add_event(EventType::IPC_CLIENT_PROXY_DISCONNECTED, this);
}

} // namespace inputleap
