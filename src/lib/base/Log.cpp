/*
 * InputLeap -- mouse and keyboard sharing utility
 * Copyright (C) 2012-2016 Symless Ltd.
 * Copyright (C) 2002 Chris Schoeneman
 *
 * This package is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * found in the file LICENSE that should have accompanied this file.
 *
 * This package is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.    See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.    If not, see <http://www.gnu.org/licenses/>.
 */

#include "arch/Arch.h"
#include "arch/XArch.h"
#include "base/Log.h"
#include "base/log_outputters.h"
#include "common/Version.h"

#include <cstdio>
#include <cstring>
#include <iostream>
#include <ctime>
#include <string>
#include <vector>

namespace inputleap {

// names of priorities
static const char*        g_priority[] = {
    "FATAL",
    "ERROR",
    "WARNING",
    "NOTE",
    "INFO",
    "DEBUG",
    "DEBUG1",
    "DEBUG2",
    "DEBUG3",
    "DEBUG4",
    "DEBUG5"
};

// number of priorities
static const int g_numPriority = static_cast<int>(sizeof(g_priority) / sizeof(g_priority[0]));

// the default priority
#ifndef NDEBUG
static const int        g_defaultMaxPriority = kDEBUG;
#else
static const int        g_defaultMaxPriority = kINFO;
#endif

//
// Log
//

Log* Log::s_log = nullptr;

Log::Log()
{
    assert(s_log == nullptr);

    // other initialization
    m_maxPriority = g_defaultMaxPriority;
    insert(new ConsoleLogOutputter);

    s_log = this;
}

Log::Log(Log* src)
{
    s_log = src;
}

Log::~Log()
{
    // clean up
    for (auto index= m_outputters.begin(); index != m_outputters.end(); ++index) {
        delete *index;
    }
    for (auto index = m_alwaysOutputters.begin(); index != m_alwaysOutputters.end(); ++index) {
        delete *index;
    }
}

Log*
Log::getInstance()
{
    assert(s_log != nullptr);
    return s_log;
}

const char*
Log::getFilterName() const
{
    return getFilterName(getFilter());
}

const char*
Log::getFilterName(int level) const
{
    if (level < 0) {
        return "Message";
    }
    return g_priority[level];
}

void
Log::print(ELevel priority, const char* file, int line, const char* fmt, ...)
{
    // done if below priority threshold
    if (priority > getFilter()) {
        return;
    }

    // the prefix: time and level, not for kPRINT (CLOG_PRINT)
    char prefix[64];
    prefix[0] = '\0';
    if (priority != kPRINT) {
        time_t t;
        time(&t);
        struct tm tm;
#if defined(_WIN32)
        localtime_s(&tm, &t);
#else
        localtime_r(&t, &tm);
#endif
        std::snprintf(prefix, sizeof(prefix), "[%04i-%02i-%02iT%02i:%02i:%02i] %s: ",
                      tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min,
                      tm.tm_sec, g_priority[priority]);
    }

    // the message: on the stack if it fits, else as large as needed
    char fixed[1024];
    std::vector<char> dynamic;
    char* message = fixed;
    va_list args;
    va_start(args, fmt);
    int n = std::vsnprintf(fixed, sizeof(fixed), fmt, args);
    va_end(args);
    if (n < 0) {
        output(kERROR, "Failed to print to log (invalid arguments)");
        return;
    }
    if (static_cast<std::size_t>(n) >= sizeof(fixed)) {
        dynamic.resize(static_cast<std::size_t>(n) + 1);
        va_start(args, fmt);
        std::vsnprintf(dynamic.data(), dynamic.size(), fmt, args);
        va_end(args);
        message = dynamic.data();
    }

    std::string line_text;
    line_text.reserve(std::strlen(prefix) + static_cast<std::size_t>(n) + 64);
    line_text += prefix;
    line_text += message;
#ifndef NDEBUG
    if (file != nullptr) {
        line_text += "\n\t";
        line_text += file;
        line_text += ",";
        line_text += std::to_string(line);
    }
#else
    (void) file;
    (void) line;
#endif

    output(priority, line_text.c_str());
}

void
Log::insert(ILogOutputter* outputter, bool alwaysAtHead)
{
    assert(outputter != nullptr);

    std::lock_guard<std::mutex> lock(m_mutex);
    if (alwaysAtHead) {
        m_alwaysOutputters.push_front(outputter);
    }
    else {
        m_outputters.push_front(outputter);
    }

    outputter->open(kAppVersion);

    // Issue 41
    // don't show log unless user requests it, as some users find this
    // feature irritating (i.e. when they lose network connectivity).
    // in windows the log window can be displayed by selecting "show log"
    // from the InputLeap system tray icon.
    // if this causes problems for other architectures, then a different
    // work around should be attempted.
    //outputter->show(false);
}

void
Log::remove(ILogOutputter* outputter)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_outputters.remove(outputter);
    m_alwaysOutputters.remove(outputter);
}

void
Log::pop_front(bool alwaysAtHead)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    OutputterList* list = alwaysAtHead ? &m_alwaysOutputters : &m_outputters;
    if (!list->empty()) {
        delete list->front();
        list->pop_front();
    }
}

bool
Log::setFilter(const char* maxPriority)
{
    if (maxPriority != nullptr) {
        for (int i = 0; i < g_numPriority; ++i) {
            if (strcmp(maxPriority, g_priority[i]) == 0) {
                setFilter(i);
                return true;
            }
        }
        return false;
    }
    return true;
}

void
Log::setFilter(int maxPriority)
{
    m_maxPriority = maxPriority;
}

void
Log::output(ELevel priority, const char* msg)
{
    assert(priority >= -1 && priority < g_numPriority);
    assert(msg != nullptr);
    if (!msg) return;

    std::lock_guard<std::mutex> lock(m_mutex);

    OutputterList::const_iterator i;

    for (i = m_alwaysOutputters.begin(); i != m_alwaysOutputters.end(); ++i) {

        // write to outputter
        (*i)->write(priority, msg);
    }

    for (i = m_outputters.begin(); i != m_outputters.end(); ++i) {

        // write to outputter and break out of loop if it returns false
        if (!(*i)->write(priority, msg)) {
            break;
        }
    }
}

} // namespace inputleap
