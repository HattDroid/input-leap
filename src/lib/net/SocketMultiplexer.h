/*
 * InputLeap -- mouse and keyboard sharing utility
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

#include "Fwd.h"
#include "arch/IArchNetwork.h"
#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <vector>

namespace inputleap {

class Thread;

//! Socket multiplexer
/*!
A socket multiplexer services multiple sockets simultaneously.
*/
class SocketMultiplexer {
public:
    SocketMultiplexer();
    ~SocketMultiplexer();

    //! @name manipulators
    //@{

    //! Service \p socket with \p job, replacing any job it had
    void addSocket(ISocket*, std::unique_ptr<ISocketMultiplexerJob>&& job);

    //! Stop servicing \p socket
    /*!
    Once this returns, the socket's job is deleted and is not run again.
    */
    void removeSocket(ISocket*);

    //@}

private:
    struct Entry {
        ISocket* socket;
        std::unique_ptr<ISocketMultiplexerJob> job;
    };

    // the service thread polls the sockets and runs their jobs while
    // holding m_mutex, so a job is never run after removeSocket() returns.
    // other threads count themselves in m_waiting and break the thread
    // out of its poll; it then lets them have the mutex before polling
    // again.  jobs must not call addSocket() or removeSocket(): they
    // return their new job instead.
    void service_thread();

    // takes m_mutex from the service thread, which may be polling
    std::unique_lock<std::timed_mutex> lockJobs();

private:
    std::timed_mutex m_mutex;
    std::condition_variable_any m_cv;
    std::atomic<int> m_waiting{0};
    bool m_quit = false;

    // true when m_jobs changed and the poll entries must be rebuilt
    bool m_update = false;
    std::vector<Entry> m_jobs;

    Thread* m_thread = nullptr;
};

} // namespace inputleap
