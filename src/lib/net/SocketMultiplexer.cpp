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

#include "net/SocketMultiplexer.h"

#include "net/ISocketMultiplexerJob.h"
#include "mt/Thread.h"
#include "arch/Arch.h"
#include "arch/XArch.h"
#include "base/Log.h"

#include <algorithm>
#include <cassert>
#include <chrono>

namespace inputleap {

SocketMultiplexer::SocketMultiplexer()
{
    m_thread = new Thread([this](){ service_thread(); });
}

SocketMultiplexer::~SocketMultiplexer()
{
    {
        auto lock = lockJobs();
        m_quit = true;
    }
    m_cv.notify_all();
    m_thread->cancel();
    m_thread->unblockPollSocket();
    m_thread->wait();
    delete m_thread;
}

std::unique_lock<std::timed_mutex> SocketMultiplexer::lockJobs()
{
    // the service thread holds the mutex while it polls: tell it we're
    // waiting before breaking it out of the poll, so it lets us have the
    // mutex before polling again.  the thread only gets its means of
    // being unblocked in its first poll, so a request made just before
    // that is lost: repeat it until we get the mutex.
    ++m_waiting;
    std::unique_lock<std::timed_mutex> lock(m_mutex, std::defer_lock);
    do {
        m_thread->unblockPollSocket();
    } while (!lock.try_lock_for(std::chrono::milliseconds(50)));
    --m_waiting;
    return lock;
}

void SocketMultiplexer::addSocket(ISocket* socket, std::unique_ptr<ISocketMultiplexerJob>&& job)
{
    assert(socket != nullptr);
    assert(job != nullptr);

    {
        auto lock = lockJobs();
        auto i = std::find_if(m_jobs.begin(), m_jobs.end(),
                              [socket](const Entry& e) { return e.socket == socket; });
        if (i == m_jobs.end()) {
            m_jobs.push_back(Entry{socket, std::move(job)});
        } else {
            i->job = std::move(job);
        }
        m_update = true;
    }
    m_cv.notify_all();
}

void SocketMultiplexer::removeSocket(ISocket* socket)
{
    assert(socket != nullptr);

    {
        auto lock = lockJobs();
        auto i = std::find_if(m_jobs.begin(), m_jobs.end(),
                              [socket](const Entry& e) { return e.socket == socket; });
        if (i != m_jobs.end()) {
            m_jobs.erase(i);
            m_update = true;
        }
    }
    m_cv.notify_all();
}

void SocketMultiplexer::service_thread()
{
    std::vector<IArchNetwork::PollEntry> pfds;

    for (;;) {
        Thread::testCancel();

        std::unique_lock<std::timed_mutex> lock(m_mutex);

        // let waiting threads change the jobs first, and sleep while
        // there is nothing to poll
        m_cv.wait(lock, [this]() {
            return m_quit || (m_waiting == 0 && !m_jobs.empty());
        });
        if (m_quit) {
            return;
        }

        // one poll entry per job, in the same order
        if (m_update) {
            m_update = false;
            pfds.resize(m_jobs.size());
            for (std::size_t i = 0; i < m_jobs.size(); ++i) {
                const auto& job = m_jobs[i].job;
                pfds[i].m_socket = job->getSocket();
                pfds[i].m_events = 0;
                if (job->isReadable()) {
                    pfds[i].m_events |= IArchNetwork::kPOLLIN;
                }
                if (job->isWritable()) {
                    pfds[i].m_events |= IArchNetwork::kPOLLOUT;
                }
            }
        }

        int poll_status;
        try {
            poll_status = ARCH->pollSocket(pfds.data(), static_cast<int>(pfds.size()), -1);
        }
        catch (XArchNetwork& e) {
            LOG_WARN("error in socket multiplexer: %s", e.what());
            poll_status = 0;
        }
        if (poll_status <= 0) {
            continue;
        }

        // run the jobs of the sockets that are ready.  jobs that stop
        // servicing are removed afterwards, to keep the indices valid
        bool removed = false;
        for (std::size_t i = 0; i < pfds.size(); ++i) {
            unsigned short revents = pfds[i].m_revents;
            if (revents == 0) {
                continue;
            }
            bool read  = (revents & IArchNetwork::kPOLLIN) != 0;
            bool write = (revents & IArchNetwork::kPOLLOUT) != 0;
            bool error = (revents & (IArchNetwork::kPOLLERR |
                                     IArchNetwork::kPOLLNVAL)) != 0;

            MultiplexerJobStatus status = m_jobs[i].job->run(read, write, error);

            if (!status.continue_servicing) {
                m_jobs[i].job.reset();
                removed = true;
                m_update = true;
            } else if (status.new_job) {
                m_jobs[i].job = std::move(status.new_job);
                m_update = true;
            }
        }
        if (removed) {
            m_jobs.erase(std::remove_if(m_jobs.begin(), m_jobs.end(),
                                        [](const Entry& e) { return !e.job; }),
                         m_jobs.end());
        }
    }
}

} // namespace inputleap
