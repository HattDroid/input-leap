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

#include "ipc/IpcServerProxy.h"

#include "ipc/IpcMessage.h"
#include "ipc/Ipc.h"
#include "inputleap/ProtocolUtil.h"
#include "inputleap/protocol_types.h"
#include "io/IStream.h"
#include "base/Log.h"

#include <cstring>

namespace inputleap {

IpcServerProxy::IpcServerProxy(inputleap::IStream& stream, IEventQueue* events) :
    m_stream(stream),
    m_events(events)
{
    m_events->add_handler(EventType::STREAM_INPUT_READY, stream.get_event_target(),
                          [this](const auto& e){ handle_data(); });
}

IpcServerProxy::~IpcServerProxy()
{
    m_events->remove_handler(EventType::STREAM_INPUT_READY, m_stream.get_event_target());
}

void IpcServerProxy::handle_data()
{
    LOG_DEBUG("start ipc handle data");

    // take all that has arrived: a message may come in several pieces, and
    // the stream says input is ready again only once it has been emptied
    std::uint8_t chunk[4096];
    std::uint32_t n;
    while ((n = m_stream.read(chunk, sizeof(chunk))) != 0) {
        read_buffer_.append(reinterpret_cast<const char*>(chunk), n);
    }

    while (read_buffer_.size() >= 4) {
        const char* data = read_buffer_.data();
        LOG_DEBUG("ipc read: %c%c%c%c", data[0], data[1], data[2], data[3]);

        std::size_t size = 0;
        EventDataBase* event_data = nullptr;
        if (memcmp(data, kIpcMsgLogLine, 4) == 0) {
            // code, 4 byte length, text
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
            if (read_buffer_.size() < 8 + static_cast<std::size_t>(len)) {
                break;
            }
            event_data = create_event_data<IpcLogLineMessage>(
                        IpcLogLineMessage(read_buffer_.substr(8, len)));
            size = 8 + static_cast<std::size_t>(len);
        }
        else if (memcmp(data, kIpcMsgShutdown, 4) == 0) {
            event_data = create_event_data<IpcShutdownMessage>(IpcShutdownMessage{});
            size = 4;
        }
        else {
            LOG_ERR("invalid ipc message");
            read_buffer_.clear();
            disconnect();
            return;
        }

        read_buffer_.erase(0, size);
        m_events->add_event(EventType::IPC_SERVER_PROXY_MESSAGE_RECEIVED, this, event_data);
    }

    LOG_DEBUG("finished ipc handle data");
}

void
IpcServerProxy::send(const IpcMessage& message)
{
    LOG_DEBUG4("ipc write: %d", message.type());

    switch (message.type()) {
    case kIpcHello: {
        const IpcHelloMessage& hm = static_cast<const IpcHelloMessage&>(message);
        ProtocolUtil::writef(&m_stream, kIpcMsgHello, hm.clientType());
        break;
    }

    case kIpcCommand: {
        const IpcCommandMessage& cm = static_cast<const IpcCommandMessage&>(message);
        std::string command = cm.command();
        ProtocolUtil::writef(&m_stream, kIpcMsgCommand, &command,
                             static_cast<std::uint32_t>(cm.elevate() ? 1 : 0));
        break;
    }

    default:
        LOG_ERR("ipc message not supported: %d", message.type());
        break;
    }
}

void
IpcServerProxy::disconnect()
{
    LOG_DEBUG("ipc disconnect, closing stream");
    m_stream.close();
}

} // namespace inputleap
