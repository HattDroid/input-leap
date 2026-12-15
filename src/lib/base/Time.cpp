/*
    InputLeap -- mouse and keyboard sharing utility
    Copyright (C) InputLeap contributors

    This package is free software; you can redistribute it and/or
    modify it under the terms of the GNU General Public License
    found in the file LICENSE that should have accompanied this file.

    This package is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include "Time.h"
#include "arch/Arch.h"
#include <chrono>
#include <cstdint>
#include <thread>

namespace inputleap {

void this_thread_sleep(double timeout_seconds)
{
    ARCH->testCancelThread();
    if (timeout_seconds < 0.0) {
        return;
    }

    // a zero timeout is a request to yield the CPU (e.g. when warping the
    // cursor on Windows), which sleep_for(0) doesn't do everywhere.  and
    // keep sub-millisecond timeouts: they were truncated to no sleep.
    auto microseconds = static_cast<std::int64_t>(timeout_seconds * 1000000);
    if (microseconds <= 0) {
        std::this_thread::yield();
        return;
    }
    std::this_thread::sleep_for(std::chrono::microseconds(microseconds));
}

double current_time_seconds()
{
    auto since_epoch = std::chrono::steady_clock::now().time_since_epoch();
    auto us_since_epoch = std::chrono::duration_cast<std::chrono::microseconds>(since_epoch).count();
    return us_since_epoch / 1000000.0;
}

} // namespace inputleap
