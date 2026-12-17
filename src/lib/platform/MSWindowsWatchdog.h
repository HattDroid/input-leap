/*
 * Quantum vKVM -- mouse and keyboard sharing utility
 * Copyright (C) 2012-2016 Symless Ltd.
 * Copyright (C) 2009 Chris Schoeneman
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

#include "platform/MSWindowsSession.h"
#include "base/Fwd.h"
#include "qvkvm/Exceptions.h"
#include "arch/IArchMultithread.h"

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <atomic>
#include <mutex>
#include <string>

namespace qvkvm {

class Thread;
class IpcLogOutputter;
class IpcServer;

class MSWindowsWatchdog {
public:
    MSWindowsWatchdog(
        bool daemonized,
        bool autoDetectCommand,
        IpcServer& ipcServer,
        IpcLogOutputter& ipcLogOutputter);

    void startAsync();
    std::string getCommand() const;
    void setCommand(const std::string& command, bool elevate);
    void stop();
    bool isProcessActive();
    void setFileLogOutputter(FileLogOutputter* outputter);

private:
    void main_loop();
    void output_loop();
    void shutdownProcess(HANDLE handle, DWORD pid, int timeout);
    void closeProcessHandles();
    void shutdownExistingProcesses();
    HANDLE duplicateProcessToken(HANDLE process, LPSECURITY_ATTRIBUTES security);
    HANDLE getUserToken(LPSECURITY_ATTRIBUTES security, bool elevate);
    void startProcess();
    BOOL doStartProcessAsUser(std::string& command, HANDLE userToken, LPSECURITY_ATTRIBUTES sa);
    BOOL doStartProcessAsSelf(std::string& command);

private:
    Thread* m_thread;
    bool m_autoDetectCommand;
    // set by the service's main thread (setCommand()), read by main_loop()
    mutable std::mutex m_commandMutex;
    std::string m_command;
    std::atomic<bool> m_monitoring;
    std::atomic<bool> m_commandChanged;
    HANDLE m_stdOutWrite;
    HANDLE m_stdOutRead;
    Thread* m_outputThread = nullptr;
    // the output thread's own handle, to cancel its blocking pipe read
    std::atomic<HANDLE> output_thread_handle_{nullptr};
    IpcServer& m_ipcServer;
    IpcLogOutputter& m_ipcLogOutputter;
    bool m_elevateProcess;   // guarded by m_commandMutex
    MSWindowsSession m_session;
    PROCESS_INFORMATION m_processInfo;
    std::atomic<int> m_processFailures;
    bool m_processRunning;
    FileLogOutputter* m_fileLogOutputter;
    bool m_autoElevated;
    bool m_daemonized;
};

//! Relauncher error
/*!
An error occurred in the process watchdog.
*/
class XMSWindowsWatchdogError : public XBase {
public:
    XMSWindowsWatchdogError(const std::string& msg) : XBase(msg) { }

    // XBase overrides
    virtual std::string getWhat() const noexcept { return what(); }
};

} // namespace qvkvm
