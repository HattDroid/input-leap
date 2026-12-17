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
#include <cassert>
#include "platform/XWindowsEventQueueBuffer.h"

#include "mt/Thread.h"
#include "base/Event.h"
#include "base/IEventQueue.h"

#include <cerrno>
#include <chrono>
#include <cstring>
#include <stdexcept>
#include <string>
#include <fcntl.h>
#include <unistd.h>
#include <poll.h>

namespace qvkvm {

XWindowsEventQueueBuffer::XWindowsEventQueueBuffer(IXWindowsImpl* impl,
        Display* display, Window window, IEventQueue* events) :
    m_display(display),
    m_window(window),
    m_waiting(false),
    m_events(events)
{
    m_impl = impl;
    assert(m_display != nullptr);
    assert(m_window  != None);

    m_userEvent = m_impl->XInternAtom(m_display, "QVKVM_USER_EVENT", False);
    // set up for pipe hack
    // (close-on-exec: not for the programs we start; and not just asserted,
    // a release build went on with whatever the descriptors held)
    if (pipe2(m_pipefd, O_NONBLOCK | O_CLOEXEC) != 0) {
        throw std::runtime_error(std::string("cannot create the event pipe: ") +
                                 std::strerror(errno));
    }
}

XWindowsEventQueueBuffer::~XWindowsEventQueueBuffer()
{
    // release pipe hack resources
    close(m_pipefd[0]);
    close(m_pipefd[1]);
}

int XWindowsEventQueueBuffer::getPendingCountLocked()
{
    std::lock_guard<std::mutex> lock(mutex_);
    // work around a bug in old libx11 which causes the first XPending not to read events under
    // certain conditions. The issue happens when libx11 has not yet received replies for all
    // flushed events. In that case, internally XPending will not try to process received events
    // as the reply for the last event was not found. As a result, XPending will return the number
    // of pending events without regard to the events it has just read.
    // https://gitlab.freedesktop.org/xorg/lib/libx11/-/merge_requests/1 fixes this on libx11 side.
    m_impl->XPending(m_display);
    return m_impl->XPending(m_display);
}

void
XWindowsEventQueueBuffer::waitForEvent(double dtimeout)
{
    Thread::testCancel();

    // clear out the pipe in preparation for waiting.

    char buf[16];
    ssize_t read_response = read(m_pipefd[0], buf, 15);
    if (read_response < 0)
    {
        // todo: handle read response
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        // we're now waiting for events
        m_waiting = true;

        // push out pending events
        flush();
    }
    // calling flush may have queued up a new event.
    if (!XWindowsEventQueueBuffer::isEmpty()) {
        Thread::testCancel();
        return;
    }

    // use poll() to wait for a message from the X server or for timeout.
    // this is a good deal more efficient than polling and sleeping.
    struct pollfd pfds[2];
    pfds[0].fd     = ConnectionNumber(m_display);
    pfds[0].events = POLLIN;
    pfds[1].fd     = m_pipefd[0];
    pfds[1].events = POLLIN;
    // events that Xlib read into its own buffer without the socket being
    // readable any more are caught by checking the pending count before
    // each poll: while we wait, only addEvent() uses the display, and it
    // wakes us through the pipe.  so we can sleep until something happens
    // instead of waking up every few milliseconds.
    auto deadline = std::chrono::steady_clock::now() +
                    std::chrono::duration<double>(dtimeout < 0.0 ? 0.0 : dtimeout);
    while (getPendingCountLocked() == 0) {
        int timeout = -1;
        if (dtimeout >= 0.0) {
            auto left = std::chrono::duration_cast<std::chrono::microseconds>(
                            deadline - std::chrono::steady_clock::now()).count();
            if (left <= 0) {
                break;
            }
            // round up, so that we don't wake up just before the deadline
            timeout = static_cast<int>((left + 999) / 1000);
        }
        int retval = poll(pfds, 2, timeout);
        if (retval < 0 && errno != EINTR) {
            break;
        }
        if (retval > 0 && (pfds[1].revents & POLLIN) != 0) {
            // woken by addEvent(): drain the pipe
            while (read(m_pipefd[0], buf, sizeof(buf)) > 0) {
            }
        }
        if (retval > 0) {
            break;
        }
    }

    {
        // we're no longer waiting for events
        std::lock_guard<std::mutex> lock(mutex_);
        m_waiting = false;
    }

    Thread::testCancel();
}

IEventQueueBuffer::Type XWindowsEventQueueBuffer::getEvent(Event& event, std::uint32_t& dataID)
{
    std::lock_guard<std::mutex> lock(mutex_);

    // push out pending events
    flush();

    // get next event
    m_impl->XNextEvent(m_display, &m_event);

    // process event
    if (m_event.xany.type == ClientMessage &&
        m_event.xclient.message_type == m_userEvent) {
        dataID = static_cast<std::uint32_t>(m_event.xclient.data.l[0]);
        return kUser;
    }
    else {
        event = Event(EventType::SYSTEM, m_events->getSystemTarget(),
                      create_event_data<XEvent*>(&m_event));
        return kSystem;
    }
}

bool XWindowsEventQueueBuffer::addEvent(std::uint32_t dataID)
{
    // prepare a message
    // zeroed: the fields not set here went to the X server uninitialized
    XEvent xevent = {};
    xevent.xclient.type         = ClientMessage;
    xevent.xclient.window       = m_window;
    xevent.xclient.message_type = m_userEvent;
    xevent.xclient.format       = 32;
    xevent.xclient.data.l[0]    = static_cast<long>(dataID);

    // save the message
    std::lock_guard<std::mutex> lock(mutex_);
    m_postedEvents.push_back(xevent);

    // if we're currently waiting for an event then send saved events to
    // the X server now.  if we're not waiting then some other thread
    // might be using the display connection so we can't safely use it
    // too.
    if (m_waiting) {
        flush();
        // Send a character through the round-trip pipe to wake a thread
        // that is waiting for a ConnectionNumber() socket to be readable.
        // The flush call can read incoming data from the socket and put
        // it in Xlib's input buffer.  That sneaks it past the other thread.
        ssize_t write_response = write(m_pipefd[1], "!", 1);
        if (write_response < 0)
        {
            // todo: handle write response
        }
    }

    return true;
}

bool
XWindowsEventQueueBuffer::isEmpty() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return (m_impl->XPending(m_display) == 0 );
}

void
XWindowsEventQueueBuffer::flush()
{
    // note -- mutex_ must be locked on entry

    // flush the posted event list to the X server
    for (size_t i = 0; i < m_postedEvents.size(); ++i) {
        m_impl->XSendEvent(m_display, m_window, False, 0, &m_postedEvents[i]);
    }
    m_impl->XFlush(m_display);
    m_postedEvents.clear();
}

} // namespace qvkvm
