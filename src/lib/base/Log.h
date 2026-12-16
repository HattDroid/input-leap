/*
 * Quantum vKVM -- mouse and keyboard sharing utility
 * Copyright (C) 2012-2016 Symless Ltd.
 * Copyright (C) 2002 Chris Schoeneman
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

#include <atomic>
#include "Fwd.h"
#include "arch/IArchMultithread.h"
#include "arch/Arch.h"
#include "common/common.h"

#include <stdarg.h>
#include <list>
#include <mutex>

#define CLOG (Log::getInstance())
#define BYE "\nTry `%s --help' for more information."

namespace qvkvm {

class Thread;

//! Logging facility
/*!
The logging class;  all console output should go through this class.
It supports multithread safe operation, several message priority levels,
filtering by priority, and output redirection.  The macros LOG_DEBUG(),
LOG_INFO() etc. provide convenient access.
*/
class Log {
public:
    Log();
    ~Log();

    //! @name manipulators
    //@{

    //! Add an outputter to the head of the list
    /*!
    Inserts an outputter to the head of the outputter list.  When the
    logger writes a message, it goes to the outputter at the head of
    the outputter list.  If that outputter's \c write() method returns
    true then it also goes to the next outputter, as so on until an
    outputter returns false or there are no more outputters.  Outputters
    still in the outputter list when the log is destroyed will be
    deleted.  If \c alwaysAtHead is true then the outputter is always
    called before all outputters with \c alwaysAtHead false and the
    return value of the outputter is ignored.

    By default, the logger has one outputter installed which writes to
    the console.
    */
    void insert(ILogOutputter* adopted, bool alwaysAtHead = false);

    //! Remove an outputter from the list
    /*!
    Removes the first occurrence of the given outputter from the
    outputter list.  It does nothing if the outputter is not in the
    list.  The outputter is not deleted.
    */
    void remove(ILogOutputter* orphaned);

    //! Remove the outputter from the head of the list
    /*!
    Removes and deletes the outputter at the head of the outputter list.
    This does nothing if the outputter list is empty.  Only removes
    outputters that were inserted with the matching \c alwaysAtHead.
    */
    void pop_front(bool alwaysAtHead = false);

    //! Set the minimum priority filter.
    /*!
    Set the filter.  Messages below this priority are discarded.
    The default priority is 4 (INFO) (unless built without NDEBUG
    in which case it's 5 (DEBUG)).   setFilter(const char*) returns
    true if the priority \c name was recognized;  if \c name is nullptr
    then it simply returns true.
    */
    bool setFilter(const char* name);

    //! Set the minimum priority filter (by ordinal).
    void setFilter(int);

    //@}
    //! @name accessors
    //@{

    //! Print a log message
    /*!
    Print a log message using the printf-like \c format and arguments
    preceded by the filename and line number.  If \c file is nullptr then
    neither the file nor the line are printed.
    */
    QVKVM_ATTRIBUTE_PRINTF(5, 6)
    void print(ELevel priority,
               const char* file, int line,
               const char* format, ...);

    //! Get the minimum priority level.
    int getFilter() const { return m_maxPriority.load(std::memory_order_relaxed); }

    //! Get the filter name of the current filter level.
    const char* getFilterName() const;

    //! Get the filter name of a specified filter level.
    const char* getFilterName(int level) const;

    //! Get the singleton instance of the log
    static Log* getInstance();

    //! Get the console filter level (messages above this are not sent to console).
    int getConsoleMaxLevel() const { return kDEBUG2; }

    //@}

private:
    void output(ELevel priority, const char* msg);

private:
    typedef std::list<ILogOutputter*> OutputterList;

    static Log*        s_log;

    mutable std::mutex m_mutex;
    OutputterList m_outputters;
    OutputterList m_alwaysOutputters;
    std::atomic<int> m_maxPriority;
};

// LOG(kXXX, format, ...) writes to the log; LOG_XXX(format, ...) are the
// shortcuts.  kPRINT (LOG_PRINT) is never filtered and has no time or level
// prefix.  debug builds add the source file and line.  defining NOLOGGING
// removes all logging.
// the level is checked before the arguments are evaluated, so that a
// filtered message costs nothing, e.g. building a name for a debug message
// on every mouse motion
#if defined(NOLOGGING)
#define LOG(...) do { } while(0)
#elif defined(NDEBUG)
#define LOG(pri_, ...) do { if ((pri_) <= CLOG->getFilter()) \
    CLOG->print(pri_, nullptr, 0, __VA_ARGS__); } while (0)
#else
#define LOG(pri_, ...) do { if ((pri_) <= CLOG->getFilter()) \
    CLOG->print(pri_, __FILE__, __LINE__, __VA_ARGS__); } while (0)
#endif

#define LOG_PRINT(...)  LOG(kPRINT, __VA_ARGS__)
#define LOG_CRIT(...)   LOG(kFATAL, __VA_ARGS__)
#define LOG_ERR(...)    LOG(kERROR, __VA_ARGS__)
#define LOG_WARN(...)   LOG(kWARNING, __VA_ARGS__)
#define LOG_NOTE(...)   LOG(kNOTE, __VA_ARGS__)
#define LOG_INFO(...)   LOG(kINFO, __VA_ARGS__)
#define LOG_DEBUG(...)  LOG(kDEBUG, __VA_ARGS__)
#define LOG_DEBUG1(...) LOG(kDEBUG1, __VA_ARGS__)
#define LOG_DEBUG2(...) LOG(kDEBUG2, __VA_ARGS__)
#define LOG_DEBUG3(...) LOG(kDEBUG3, __VA_ARGS__)
#define LOG_DEBUG4(...) LOG(kDEBUG4, __VA_ARGS__)
#define LOG_DEBUG5(...) LOG(kDEBUG5, __VA_ARGS__)

} // namespace qvkvm
