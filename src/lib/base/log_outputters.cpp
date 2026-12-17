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

#include "base/log_outputters.h"
#include "arch/Arch.h"
#include "base/String.h"
#include "io/filesystem.h"
#if SYSAPI_WIN32
#include "common/win32/encoding_utilities.h"
#endif
#include <fstream>
#include <iostream>

namespace qvkvm {

enum EFileLogOutputter {
    kFileSizeLimit = 1024 // kb
};

StopLogOutputter::StopLogOutputter()
{
    // do nothing
}

StopLogOutputter::~StopLogOutputter()
{
    // do nothing
}

void
StopLogOutputter::open(const char*)
{
    // do nothing
}

void
StopLogOutputter::close()
{
    // do nothing
}

void
StopLogOutputter::show(bool)
{
    // do nothing
}

bool
StopLogOutputter::write(ELevel, const char*)
{
    return false;
}


//
// ConsoleLogOutputter
//

ConsoleLogOutputter::ConsoleLogOutputter()
{
}

ConsoleLogOutputter::~ConsoleLogOutputter()
{
}

void
ConsoleLogOutputter::open(const char* title)
{
}

void
ConsoleLogOutputter::close()
{
}

void
ConsoleLogOutputter::show(bool showIfEmpty)
{
}

bool
ConsoleLogOutputter::write(ELevel level, const char* msg)
{
    // flushed per line: the GUI shows a child's output as it comes.
    // cerr is unbuffered.
    if ((level >= kFATAL) && (level <= kWARNING))
        std::cerr << msg << '\n';
    else
        std::cout << msg << std::endl;
    return true;
}

void
ConsoleLogOutputter::flush()
{

}


//
// SystemLogOutputter
//

SystemLogOutputter::SystemLogOutputter()
{
    // do nothing
}

SystemLogOutputter::~SystemLogOutputter()
{
    // do nothing
}

void
SystemLogOutputter::open(const char* title)
{
    // once: SystemLogger opens it with the program's name, then inserting
    // it in the log opens it again with the version string, which on unix
    // replaced the name syslog shows (later calls to openlog() win)
    if (opened_) {
        return;
    }
    opened_ = true;
    ARCH->openLog(title);
}

void
SystemLogOutputter::close()
{
    opened_ = false;
    ARCH->closeLog();
}

void
SystemLogOutputter::show(bool showIfEmpty)
{
    ARCH->showLog(showIfEmpty);
}

bool
SystemLogOutputter::write(ELevel level, const char* msg)
{
    ARCH->writeLog(level, msg);
    return true;
}

//
// SystemLogger
//

SystemLogger::SystemLogger(const char* title, bool blockConsole) :
    m_stop(nullptr)
{
    // redirect log messages
    if (blockConsole) {
        m_stop = new StopLogOutputter;
        CLOG->insert(m_stop);
    }
    m_syslog = new SystemLogOutputter;
    m_syslog->open(title);
    CLOG->insert(m_syslog);
}

SystemLogger::~SystemLogger()
{
    CLOG->remove(m_syslog);
    delete m_syslog;
    if (m_stop != nullptr) {
        CLOG->remove(m_stop);
        delete m_stop;
    }
}


//
// BufferedLogOutputter
//

BufferedLogOutputter::BufferedLogOutputter(std::uint32_t maxBufferSize) :
    m_maxBufferSize(maxBufferSize)
{
    // do nothing
}

BufferedLogOutputter::~BufferedLogOutputter()
{
    // do nothing
}

std::string BufferedLogOutputter::getText() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::size_t size = 0;
    for (const auto& line : m_buffer) {
        size += line.size() + 1;
    }
    std::string text;
    text.reserve(size);
    for (const auto& line : m_buffer) {
        text += line;
        text += '\n';
    }
    return text;
}

void
BufferedLogOutputter::open(const char*)
{
    // do nothing
}

void
BufferedLogOutputter::close()
{
    // remove all elements from the buffer
    std::lock_guard<std::mutex> lock(mutex_);
    m_buffer.clear();
}

void
BufferedLogOutputter::show(bool)
{
    // do nothing
}

bool
BufferedLogOutputter::write(ELevel, const char* message)
{
    std::lock_guard<std::mutex> lock(mutex_);
    while (m_buffer.size() >= m_maxBufferSize) {
        m_buffer.pop_front();
    }
    m_buffer.push_back(std::string(message));
    return true;
}


//
// FileLogOutputter
//

FileLogOutputter::FileLogOutputter(const char* logFile, FileAccess access)
{
    setLogFilename(logFile, std::move(access));
}

FileLogOutputter::~FileLogOutputter()
{
    close();
}

void
FileLogOutputter::setLogFilename(const char* logFile, FileAccess access)
{
    assert(logFile != nullptr);
    // the name and its access change together: a line written between the
    // two would open the new file with the old access
    std::lock_guard<std::mutex> lock(mutex_);
    if (stream_.is_open()) {
        stream_.close();
    }
    m_fileName = logFile;
    access_ = std::move(access);
}

bool FileLogOutputter::run_file_access(const std::function<void()>& fn)
{
    if (!access_) {
        fn();
        return true;
    }
    return access_(fn);
}

bool
FileLogOutputter::write(ELevel level, const char *message)
{
    (void) level;

    // the file is kept open: it used to be opened and closed for every
    // line, which is slow (more so on Windows) with many lines a second
    std::lock_guard<std::mutex> lock(mutex_);
    if (!stream_.is_open()) {
        // the name is UTF-8: a plain conversion to a path reads it in the
        // ANSI code page on Windows
        const bool ran = run_file_access([this] {
            const auto path = qvkvm::fs::u8path(m_fileName);
            std::error_code ec;
            if (path.has_parent_path()) {
                qvkvm::fs::create_directories(path.parent_path(), ec);
            }
            qvkvm::open_utf8_path(stream_, path, std::fstream::app);
        });
        if (!ran || !stream_.is_open() || stream_.fail()) {
            stream_.close();
            stream_.clear();
            return true;
        }
    }

    // flushed per line, as before, so the file is current
    bool moveFile = false;
    stream_ << message << std::endl;
    if (stream_.fail()) {
        // e.g. the disk is full: try opening it again with the next line
        stream_.close();
        stream_.clear();
        return true;
    }

    // when file size exceeds limits, move to 'old log' filename.
    std::streamoff p = stream_.tellp();
    if (p > static_cast<std::streamoff>(kFileSizeLimit * 1024)) {
        moveFile = true;
    }

    if (moveFile) {
        stream_.close();
        run_file_access([this] {
            auto path = qvkvm::fs::u8path(m_fileName);
            auto old_path = qvkvm::fs::u8path(m_fileName + ".1");
            std::error_code ec;
            qvkvm::fs::remove(old_path, ec);
            qvkvm::fs::rename(path, old_path, ec);
        });
    }

    return true;
}

void FileLogOutputter::open(const char *title) { (void) title; }

void
FileLogOutputter::close()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (stream_.is_open()) {
        stream_.close();
    }
}

void FileLogOutputter::show(bool showIfEmpty) { (void) showIfEmpty; }

//
// MesssageBoxLogOutputter
//

MesssageBoxLogOutputter::MesssageBoxLogOutputter()
{
    // do nothing
}

MesssageBoxLogOutputter::~MesssageBoxLogOutputter()
{
    // do nothing
}

void
MesssageBoxLogOutputter::open(const char* title)
{
    (void) title;
    // do nothing
}

void
MesssageBoxLogOutputter::close()
{
    // do nothing
}

void
MesssageBoxLogOutputter::show(bool showIfEmpty)
{
    (void) showIfEmpty;
    // do nothing
}

bool
MesssageBoxLogOutputter::write(ELevel level, const char* msg)
{
    (void) msg;
    // don't spam user with messages.
    if (level > kERROR) {
        return true;
    }

#if SYSAPI_WIN32
    // the log is UTF-8: the ANSI MessageBox garbled anything not ASCII
    auto text = utf8_to_win_char(msg);
    auto title = utf8_to_win_char(CLOG->getFilterName(level));
    MessageBoxW(nullptr, text.data(), title.data(), MB_OK);
#endif

    return true;
}

} // namespace qvkvm
