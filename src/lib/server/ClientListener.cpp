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

#include "server/ClientListener.h"

#include "server/ClientProxy.h"
#include "server/ClientProxyUnknown.h"
#include "qvkvm/PacketStreamFilter.h"
#include "net/IDataSocket.h"
#include "net/IListenSocket.h"
#include "net/ISocketFactory.h"
#include "net/XSocket.h"
#include "base/Log.h"
#include "base/IEventQueue.h"

namespace qvkvm {

ClientListener::ClientListener(const NetworkAddress& address,
                               std::unique_ptr<ISocketFactory> socket_factory,
                IEventQueue* events,
                               ConnectionSecurityLevel security_level) :
    socket_factory_{std::move(socket_factory)},
    m_server(nullptr),
    m_events(events),
    security_level_{security_level}
{
    try {
        listen_ = socket_factory_->create_listen(ARCH->getAddrFamily(address.getAddress()),
                                                 security_level);

        // setup event handler
        m_events->add_handler(EventType::LISTEN_SOCKET_CONNECTING, listen_->get_event_target(),
                              [this](const auto& e){ handle_client_connecting(); });

        // bind listen address
        LOG_DEBUG1("binding listen socket");
        listen_->bind(address);
    }
    catch (XSocketAddressInUse&) {
        cleanupListenSocket();
        socket_factory_.reset();
        throw;
    }
    catch (XBase&) {
        cleanupListenSocket();
        socket_factory_.reset();
        throw;
    }
    LOG_DEBUG1("listening for clients");
}

ClientListener::~ClientListener()
{
    LOG_DEBUG1("stop listening for clients");

    // discard already connected clients
    for (auto index = m_newClients.begin(); index != m_newClients.end(); ++index) {
        ClientProxyUnknown* client = *index;
        m_events->remove_handler(EventType::CLIENT_PROXY_UNKNOWN_SUCCESS, client);
        m_events->remove_handler(EventType::CLIENT_PROXY_UNKNOWN_FAILURE, client);
        m_events->remove_handler(EventType::CLIENT_PROXY_DISCONNECTED, client);
        delete client;
    }

    // discard waiting clients
    ClientProxy* client = getNextClient();
    while (client != nullptr) {
        delete client;
        client = getNextClient();
    }

    cleanupListenSocket();
    cleanupClientSockets();
}

void
ClientListener::setServer(Server* server)
{
    assert(server != nullptr);
    m_server = server;
}

ClientProxy*
ClientListener::getNextClient()
{
    ClientProxy* client = nullptr;
    if (!m_waitingClients.empty()) {
        client = m_waitingClients.front();
        m_waitingClients.pop_front();
        m_events->remove_handler(EventType::CLIENT_PROXY_DISCONNECTED, client);
    }
    return client;
}

void ClientListener::handle_client_connecting()
{
    // accept client connection
    auto socket = listen_->accept();

    if (!socket) {
        return;
    }

    // with the handshake timeout below, this bounds the sockets anyone who
    // can reach the port can hold open (a real client is accepted at once)
    static const std::size_t kMaxPendingConnections = 64;
    if (accept_timers_.size() >= kMaxPendingConnections) {
        LOG_WARN("too many connections waiting for the secure handshake, dropping a new one");
        return;
    }

    auto socket_ptr = socket.get();
    client_sockets_.insert(std::move(socket));

    m_events->add_handler(EventType::CLIENT_LISTENER_ACCEPTED, socket_ptr->get_event_target(),
                          [this, socket_ptr](const auto& e)
    {
        handle_client_accepted(socket_ptr);
    });

    // a failed secure accept, e.g. a client that doesn't trust us yet and
    // retries, disconnects instead: the socket used to be kept until the
    // server stopped, one more open socket per attempt
    m_events->add_handler(EventType::SOCKET_DISCONNECTED, socket_ptr->get_event_target(),
                          [this, socket_ptr](const auto& e)
    {
        handle_client_accept_failed(socket_ptr);
    });

    // a connection that never completes the secure handshake was kept until
    // the server stopped: anyone who can reach the port could open them
    // until the server ran out of sockets.  (the client's own hello has its
    // timeout once it is accepted.)
    accept_timers_[socket_ptr] = m_events->newOneShotTimer(30.0, socket_ptr->get_event_target());
    m_events->add_handler(EventType::TIMER, socket_ptr->get_event_target(),
                          [this, socket_ptr](const auto& e)
    {
        handle_accept_timeout(socket_ptr);
    });

    // When using non SSL, server accepts clients immediately, while SSL
    // has to call secure accept which may require retry
    if (security_level_ == ConnectionSecurityLevel::PLAINTEXT) {
        m_events->add_event(EventType::CLIENT_LISTENER_ACCEPTED, socket_ptr->get_event_target());
    }
}

void ClientListener::handle_client_accepted(IDataSocket* socket_ptr)
{
    auto socket = client_sockets_.erase(socket_ptr);
    if (!socket) {
        // already accepted (or dropped): throwing here, inside an event
        // handler, took the whole server down
        LOG_WARN("ignoring a repeated accept of a client connection");
        return;
    }
    LOG_NOTE("accepted client connection");

    // the stream and the client proxy handle disconnection from now on
    m_events->remove_handler(EventType::SOCKET_DISCONNECTED, socket_ptr->get_event_target());
    remove_accept_timer(socket_ptr);

    // filter socket messages, including a packetizing filter
    auto stream = std::make_unique<PacketStreamFilter>(m_events, std::move(socket));
    assert(m_server != nullptr);

    // create proxy for unknown client
    ClientProxyUnknown* client = new ClientProxyUnknown(std::move(stream), 30.0, m_server,
                                                        m_events);

    m_newClients.insert(client);

    // watch for events from unknown client
    m_events->add_handler(EventType::CLIENT_PROXY_UNKNOWN_SUCCESS, client,
                          [this, client](const auto& e){ handle_unknown_client(client); });
    m_events->add_handler(EventType::CLIENT_PROXY_UNKNOWN_FAILURE, client,
                          [this, client](const auto& e){ handle_unknown_client(client); });
}

void ClientListener::handle_client_accept_failed(IDataSocket* socket_ptr)
{
    // still ours: it never got to the accepted state
    remove_accept_timer(socket_ptr);
    auto socket = client_sockets_.erase(socket_ptr);
    if (socket) {
        LOG_DEBUG("dropping client connection that failed before being accepted");
        // destroying the socket removes its handlers, this one included
        socket.reset();
    }
}

void ClientListener::remove_accept_timer(IDataSocket* socket_ptr)
{
    auto it = accept_timers_.find(socket_ptr);
    if (it == accept_timers_.end()) {
        return;
    }
    m_events->deleteTimer(it->second);
    m_events->remove_handler(EventType::TIMER, socket_ptr->get_event_target());
    accept_timers_.erase(it);
}

void ClientListener::handle_accept_timeout(IDataSocket* socket_ptr)
{
    if (accept_timers_.count(socket_ptr) == 0) {
        return;
    }
    LOG_NOTE("dropping client connection that didn't complete the secure handshake in time");
    handle_client_accept_failed(socket_ptr);
}

void ClientListener::handle_unknown_client(ClientProxyUnknown* unknownClient)
{
    // we should have the client in our new client list
    assert(m_newClients.count(unknownClient) == 1);

    // get the real client proxy and install it
    ClientProxy* client = unknownClient->orphanClientProxy();
    if (client != nullptr) {
        // handshake was successful
        m_waitingClients.push_back(client);
        m_events->add_event(EventType::CLIENT_LISTENER_CONNECTED, this);

        // watch for client to disconnect while it's in our queue
        m_events->add_handler(EventType::CLIENT_PROXY_DISCONNECTED, client,
                              [this, client](const auto& e) { handle_client_disconnected(client); });

    } else {
        auto* stream = unknownClient->getStream();
        if (stream) {
            stream->close();
        }
    }

    // now finished with unknown client (its handlers were removed from the
    // new client proxy instead, which doesn't have them)
    m_events->remove_handler(EventType::CLIENT_PROXY_UNKNOWN_SUCCESS, unknownClient);
    m_events->remove_handler(EventType::CLIENT_PROXY_UNKNOWN_FAILURE, unknownClient);
    m_newClients.erase(unknownClient);

    delete unknownClient;
}

void ClientListener::handle_client_disconnected(ClientProxy* client)
{
    // find client in waiting clients queue
    for (auto i = m_waitingClients.begin(), n = m_waitingClients.end(); i != n; ++i) {
        if (*i == client) {
            m_waitingClients.erase(i);
            m_events->remove_handler(EventType::CLIENT_PROXY_DISCONNECTED, client);

            // FIXME: there are multiple dangling pointers in handlers left for the socket
            delete client;
            break;
        }
    }
}

void
ClientListener::cleanupListenSocket()
{
    // (none if creating it failed)
    if (listen_) {
        m_events->remove_handler(EventType::LISTEN_SOCKET_CONNECTING, listen_->get_event_target());
    }
    listen_.reset();
}

void
ClientListener::cleanupClientSockets()
{
    for (const auto& entry : accept_timers_) {
        m_events->deleteTimer(entry.second);
        m_events->remove_handler(EventType::TIMER, entry.first->get_event_target());
    }
    accept_timers_.clear();
    client_sockets_.clear();
}

} // namespace qvkvm
