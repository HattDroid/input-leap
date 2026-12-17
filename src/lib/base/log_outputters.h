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

#include "mt/Thread.h"
#include "base/ILogOutputter.h"

#include <cstdint>
#include <deque>
#include <list>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>

namespace qvkvm {

//! Stop traversing log chain outputter
/*!
This outputter performs no output and returns false from \c write(),
causing the logger to stop traversing the outputter chain.  Insert
this to prevent already inserted outputters from writing.
*/
class StopLogOutputter : public ILogOutputter {
public:
    StopLogOutputter();
    ~StopLogOutputter() override;

    // ILogOutputter overrides
    void open(const char* title) override;
    void close() override;
    void show(bool showIfEmpty) override;
    bool write(ELevel level, const char* message) override;
};

//! Write log to console
/*!
This outputter writes output to the console.  The level for each
message is ignored.
*/
class ConsoleLogOutputter : public ILogOutputter {
public:
    ConsoleLogOutputter();
    virtual ~ConsoleLogOutputter();

    // ILogOutputter overrides
    void open(const char* title) override;
    void close() override;
    void show(bool showIfEmpty) override;
    bool write(ELevel level, const char* message) override;
    virtual void flush();
};

//! Write log to file
/*!
This outputter writes output to the file.  The level for each
message is ignored.
*/

class FileLogOutputter : public ILogOutputter {
public:
    //! Runs the creation, opening and rotation of the file
    /*!
    Returns false if it couldn't run them; the line is then dropped.  The
    Windows service passes one that runs them as the signed-in user, for a
    file the user chose: written with the service's rights, it could be any
    file.
    */
    using FileAccess = std::function<bool(const std::function<void()>&)>;

    FileLogOutputter(const char* logFile, FileAccess access = {});
    ~FileLogOutputter() override;

    // ILogOutputter overrides
    void open(const char* title) override;
    void close() override;
    void show(bool showIfEmpty) override;
    bool write(ELevel level, const char* message) override;

    //! Writes to another file from the next line, with its own access
    void setLogFilename(const char* logFile, FileAccess access = {});

private:
    bool run_file_access(const std::function<void()>& fn);

    std::mutex mutex_;
    std::string m_fileName;
    FileAccess access_;
    std::ofstream stream_;
};

//! Write log to system log
/*!
This outputter writes output to the system log.
*/
class SystemLogOutputter : public ILogOutputter {
public:
    SystemLogOutputter();
    ~SystemLogOutputter() override;

    // ILogOutputter overrides
    void open(const char* title) override;
    void close() override;
    void show(bool showIfEmpty) override;
    bool write(ELevel level, const char* message) override;

private:
    // the first title is kept (see open())
    bool opened_ = false;
};

//! Write log to system log only
/*!
Creating an object of this type inserts a StopLogOutputter followed
by a SystemLogOutputter into Log.  The destructor removes those
outputters.  Add one of these to any scope that needs to write to
the system log (only) and restore the old outputters when exiting
the scope.
*/
class SystemLogger {
public:
    SystemLogger(const char* title, bool blockConsole);
    ~SystemLogger();

private:
    ILogOutputter* m_syslog;
    ILogOutputter* m_stop;
};

//! Save log history
/*!
This outputter records the last N log messages.
*/
class BufferedLogOutputter : public ILogOutputter {
private:
    typedef std::deque<std::string> Buffer;

public:
    typedef Buffer::const_iterator const_iterator;

    BufferedLogOutputter(std::uint32_t maxBufferSize);
    virtual ~BufferedLogOutputter();

    //! @name accessors
    //@{

    //! Get the buffered lines, each ended by a newline
    /*!
    Safe to call while other threads log: walking the buffer itself (as the
    task bar's "copy log" did) raced with the lines being added.
    */
    std::string getText() const;

    //@}

    // ILogOutputter overrides
    void open(const char* title) override;
    void close() override;
    void show(bool showIfEmpty) override;
    bool write(ELevel level, const char* message) override;
private:
    std::uint32_t m_maxBufferSize;
    mutable std::mutex mutex_;
    Buffer m_buffer;
};

//! Write log to message box
/*!
The level for each message is ignored.
*/
class MesssageBoxLogOutputter : public ILogOutputter {
public:
    MesssageBoxLogOutputter();
    ~MesssageBoxLogOutputter() override;

    // ILogOutputter overrides
    void open(const char* title) override;
    void close() override;
    void show(bool showIfEmpty) override;
    bool write(ELevel level, const char* message) override;
};

} // namespace qvkvm
