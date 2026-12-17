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

#include "platform/MSWindowsWatchdog.h"
#include "base/finally.h"

#include "ipc/IpcLogOutputter.h"
#include "ipc/IpcServer.h"
#include "ipc/IpcMessage.h"
#include "ipc/Ipc.h"
#include "qvkvm/App.h"
#include "qvkvm/ArgsBase.h"
#include "mt/Thread.h"
#include "arch/win32/ArchDaemonWindows.h"
#include "arch/win32/XArchWindows.h"
#include "arch/Arch.h"
#include "base/log_outputters.h"
#include "base/Log.h"
#include "base/Time.h"
#include "common/Version.h"

#include <sstream>
#include <vector>
#include <UserEnv.h>
#include <Shellapi.h>

namespace qvkvm {

#define MAXIMUM_WAIT_TIME 3
enum {
    kOutputBufferSize = 4096
};

typedef VOID (WINAPI *SendSas)(BOOL asUser);

namespace {

// startup info that makes the child inherit only the given handle (the
// write end of the output pipe): with every inheritable handle of the
// service it also got, for example, its log file
class InheritOnly {
public:
    InheritOnly(const STARTUPINFO& si, HANDLE handle) : handle_(handle)
    {
        ZeroMemory(&six_, sizeof(six_));
        six_.StartupInfo = si;
        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
        buffer_.resize(size);
        auto attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(buffer_.data());
        initialized_ = size != 0 &&
            InitializeProcThreadAttributeList(attributes, 1, 0, &size);
        if (initialized_ &&
            UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                      &handle_, sizeof(handle_), nullptr, nullptr)) {
            six_.lpAttributeList = attributes;
            six_.StartupInfo.cb = sizeof(six_);
        }
    }
    ~InheritOnly()
    {
        if (initialized_) {
            DeleteProcThreadAttributeList(
                reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(buffer_.data()));
        }
    }
    InheritOnly(const InheritOnly&) = delete;
    InheritOnly& operator=(const InheritOnly&) = delete;

    LPSTARTUPINFO startupInfo() { return reinterpret_cast<LPSTARTUPINFO>(&six_); }
    DWORD creationFlags() const
    {
        return six_.lpAttributeList != nullptr ? EXTENDED_STARTUPINFO_PRESENT : 0;
    }

private:
    HANDLE handle_;
    STARTUPINFOEX six_;
    std::vector<char> buffer_;
    bool initialized_ = false;
};

} // namespace

MSWindowsWatchdog::MSWindowsWatchdog(
    bool daemonized,
    bool autoDetectCommand,
    IpcServer& ipcServer,
    IpcLogOutputter& ipcLogOutputter) :
    m_thread(nullptr),
    m_autoDetectCommand(autoDetectCommand),
    m_monitoring(true),
    m_commandChanged(false),
    m_stdOutWrite(nullptr),
    m_stdOutRead(nullptr),
    m_ipcServer(ipcServer),
    m_ipcLogOutputter(ipcLogOutputter),
    m_elevateProcess(false),
    m_processFailures(0),
    m_processRunning(false),
    m_fileLogOutputter(nullptr),
    m_autoElevated(false),
    m_daemonized(daemonized)
{
}

void
MSWindowsWatchdog::startAsync()
{
    m_thread = new Thread([this](){ main_loop(); });
    m_outputThread = new Thread([this](){ output_loop(); });
}

void
MSWindowsWatchdog::stop()
{
    m_monitoring = false;

    // both threads use this object: they were deleted (and this object
    // with them, by the caller) after waiting 5 s, while the main loop can
    // take longer (a backoff of up to 10 s, a 20 s process shutdown) and
    // the output loop blocks in ReadFile for as long as the pipe is open,
    // which it always is as we hold its write end.  wait for them to end.
    if (m_thread != nullptr) {
        m_thread->wait(-1);
        delete m_thread;
        m_thread = nullptr;
    }

    if (m_outputThread != nullptr) {
        // the child is gone: with our write end closed the read ends
        // (unless a leftover process still holds the pipe, so cancel the
        // read until the thread notices it should stop)
        if (m_stdOutWrite != nullptr) {
            CloseHandle(m_stdOutWrite);
            m_stdOutWrite = nullptr;
        }
        while (!m_outputThread->wait(1)) {
            HANDLE handle = output_thread_handle_.load();
            if (handle != nullptr) {
                CancelSynchronousIo(handle);
            }
        }
        delete m_outputThread;
        m_outputThread = nullptr;
    }

    HANDLE handle = output_thread_handle_.exchange(nullptr);
    if (handle != nullptr) {
        CloseHandle(handle);
    }
    if (m_stdOutRead != nullptr) {
        CloseHandle(m_stdOutRead);
        m_stdOutRead = nullptr;
    }
}

HANDLE
MSWindowsWatchdog::duplicateProcessToken(HANDLE process, LPSECURITY_ATTRIBUTES security)
{
    HANDLE sourceToken;

    BOOL tokenRet = OpenProcessToken(
        process,
        TOKEN_ASSIGN_PRIMARY | TOKEN_ALL_ACCESS,
        &sourceToken);

    if (!tokenRet) {
        LOG_ERR("could not open token, process handle: %p", process);
        throw std::runtime_error(error_code_to_string_windows(GetLastError()));
    }

    LOG_DEBUG("got token %p, duplicating", sourceToken);

    HANDLE newToken;
    BOOL duplicateRet = DuplicateTokenEx(
        sourceToken, TOKEN_ASSIGN_PRIMARY | TOKEN_ALL_ACCESS, security,
        SecurityImpersonation, TokenPrimary, &newToken);

    if (!duplicateRet) {
        DWORD error = GetLastError();
        LOG_ERR("could not duplicate token %p", sourceToken);
        CloseHandle(sourceToken);
        throw std::runtime_error(error_code_to_string_windows(error));
    }
    CloseHandle(sourceToken);

    LOG_DEBUG("duplicated, new token: %p", newToken);
    return newToken;
}

HANDLE
MSWindowsWatchdog::getUserToken(LPSECURITY_ATTRIBUTES security, bool elevate)
{
    // always elevate if we are at the vista/7 login screen. we could also
    // elevate for the uac dialog (consent.exe) but this would be pointless,
    // since Quantum vKVM would re-launch as non-elevated after the desk switch,
    // and so would be unusable with the new elevated process taking focus.
    if (elevate || m_autoElevated) {
        LOG_DEBUG("getting elevated token, %s",
            (elevate ? "elevation required" : "at login screen"));

        HANDLE process;
        if (!m_session.isProcessInSession("winlogon.exe", &process)) {
            throw XMSWindowsWatchdogError("cannot get user token without winlogon.exe");
        }
        if (process == nullptr) {
            throw std::runtime_error(error_code_to_string_windows(GetLastError()));
        }
        // the process handle was leaked on every start
        auto close_process = qvkvm::finally([process]() { CloseHandle(process); });

        return duplicateProcessToken(process, security);
    } else {
        LOG_DEBUG("getting non-elevated token");
        return m_session.getUserToken(security);
    }
}

void MSWindowsWatchdog::main_loop()
{
    shutdownExistingProcesses();

    SendSas sendSasFunc = nullptr;
    // from System32 only: the program's folder is searched first otherwise,
    // and this runs in the service
    HINSTANCE sasLib = LoadLibraryExA("sas.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (sasLib) {
        LOG_DEBUG("found sas.dll");
        sendSasFunc = (SendSas)GetProcAddress(sasLib, "SendSAS");
    }

    SECURITY_ATTRIBUTES saAttr;
    saAttr.nLength = sizeof(SECURITY_ATTRIBUTES);
    saAttr.bInheritHandle = TRUE;
    saAttr.lpSecurityDescriptor = nullptr;

    if (!CreatePipe(&m_stdOutRead, &m_stdOutWrite, &saAttr, 0)) {
        throw std::runtime_error(error_code_to_string_windows(GetLastError()));
    }
    // only the write end is for the child: holding the read end too, it kept
    // the pipe open on both sides
    SetHandleInformation(m_stdOutRead, HANDLE_FLAG_INHERIT, 0);

    ZeroMemory(&m_processInfo, sizeof(PROCESS_INFORMATION));

    while (m_monitoring) {
        try {

            if (m_processRunning && getCommand().empty()) {
                LOG_INFO("process started but command is empty, shutting down");
                // stop the process we started, then any others left over
                shutdownProcess(m_processInfo.hProcess, m_processInfo.dwProcessId, 10);
                shutdownExistingProcesses();
                m_processRunning = false;
                continue;
            }

            if (m_processFailures != 0) {
                // increasing backoff period, maximum of 10 seconds.
                int failures = m_processFailures.load();
                int timeout = (failures * 2) < 10 ? (failures * 2) : 10;
                LOG_INFO("backing off, wait=%ds, failures=%d", timeout, failures);
                // in steps: stopping the service waited out the whole wait
                for (int i = 0; i < timeout * 10 && m_monitoring; ++i) {
                    qvkvm::this_thread_sleep(0.1);
                }
                if (!m_monitoring) {
                    continue;
                }
            }

            if (!getCommand().empty() && ((m_processFailures != 0) || m_session.hasChanged() || m_commandChanged)) {
                startProcess();
            }

            if (m_processRunning && !isProcessActive()) {

                m_processFailures++;
                m_processRunning = false;

                LOG_WARN("detected application not running, pid=%d",
                    m_processInfo.dwProcessId);
            }

            if (sendSasFunc != nullptr) {

                HANDLE sendSasEvent = CreateEvent(nullptr, FALSE, FALSE, "Global\\SendSAS");
                if (sendSasEvent != nullptr) {

                    // use SendSAS event to wait for next session (timeout 1 second).
                    if (WaitForSingleObject(sendSasEvent, 1000) == WAIT_OBJECT_0) {
                        LOG_DEBUG("calling SendSAS");
                        sendSasFunc(FALSE);
                    }

                    CloseHandle(sendSasEvent);
                    continue;
                }
            }

            // if the sas event failed, wait by sleeping, in steps for a stop
            for (int i = 0; i < 10 && m_monitoring; ++i) {
                qvkvm::this_thread_sleep(0.1);
            }

        }
        catch (std::exception& e) {
            LOG_ERR("failed to launch, error: %s", e.what());
            m_processFailures++;
            m_processRunning = false;
            continue;
        }
        catch (...) {
            LOG_ERR("failed to launch, unknown error.");
            m_processFailures++;
            m_processRunning = false;
            continue;
        }
    }

    if (m_processRunning) {
        LOG_DEBUG("terminated running process on exit");
        shutdownProcess(m_processInfo.hProcess, m_processInfo.dwProcessId, 20);
    }
    closeProcessHandles();

    LOG_DEBUG("watchdog main thread finished");
}

bool
MSWindowsWatchdog::isProcessActive()
{
    DWORD exitCode = 0;   // stays 0 (not active) if the call fails
    GetExitCodeProcess(m_processInfo.hProcess, &exitCode);
    return exitCode == STILL_ACTIVE;
}

void
MSWindowsWatchdog::setFileLogOutputter(FileLogOutputter* outputter)
{
    m_fileLogOutputter = outputter;
}

void
MSWindowsWatchdog::startProcess()
{
    // a copy: setCommand() changes it from the service's main thread
    std::string command;
    bool elevate;
    {
        std::lock_guard<std::mutex> lock(m_commandMutex);
        command = m_command;
        elevate = m_elevateProcess;
        m_commandChanged = false;
    }
    if (command.empty()) {
        throw XMSWindowsWatchdogError("cannot start process, command is empty");
    }

    if (m_processRunning) {
        LOG_DEBUG("closing existing process to make way for new one");
        shutdownProcess(m_processInfo.hProcess, m_processInfo.dwProcessId, 20);
        m_processRunning = false;
    }
    // the handles of the previous process were leaked on every restart
    closeProcessHandles();

    m_session.updateActiveSession();

    BOOL createRet;
    if (!m_daemonized) {
        createRet = doStartProcessAsSelf(command);
    } else {
        // only "elevate as needed" (which adds --stop-on-desk-switch) may
        // elevate on its own, at the login or lock screen; with "never" the
        // process always runs as the user.  the service runs in session 0
        // and cannot open the user's input desktop to check its name, but it
        // can see that LogonUI.exe, which shows those screens, is running.
        // the process is restarted when the desktop switches, so this is
        // decided again after unlocking.
        m_autoElevated = command.find("--stop-on-desk-switch") != std::string::npos &&
                         m_session.isProcessInSession("LogonUI.exe", nullptr);

        SECURITY_ATTRIBUTES sa{ 0 };
        HANDLE userToken = getUserToken(&sa, elevate);
        m_autoElevated = false;

        // patch by Jack Zhou and Henry Tung
        // set UIAccess to fix Windows 8 GUI interaction
        // http://symless.com/spit/issues/details/3338/#c70
        DWORD uiAccess = 1;
        SetTokenInformation(userToken, TokenUIAccess, &uiAccess, sizeof(DWORD));

        createRet = doStartProcessAsUser(command, userToken, &sa);
    }

    if (!createRet) {
        // the error of the launch: it was read after another call (on the
        // handle of a process that never started), which replaced it
        DWORD error = GetLastError();
        LOG_ERR("could not launch");
        throw std::runtime_error(error_code_to_string_windows(error));
    }
    else {
        // wait for program to fail.
        qvkvm::this_thread_sleep(1);
        if (!isProcessActive()) {
            throw XMSWindowsWatchdogError("process immediately stopped");
        }

        m_processRunning = true;
        m_processFailures = 0;

        LOG_DEBUG("started process, session=%i, elevated: %s, command=%s",
            m_session.getActiveSessionId(),
            elevate ? "yes" : "no",
            command.c_str());
    }
}

BOOL MSWindowsWatchdog::doStartProcessAsSelf(std::string& command)
{
    DWORD creationFlags =
        NORMAL_PRIORITY_CLASS |
        CREATE_NO_WINDOW |
        CREATE_UNICODE_ENVIRONMENT;

    STARTUPINFO si;
    ZeroMemory(&si, sizeof(STARTUPINFO));
    si.cb = sizeof(STARTUPINFO);
    si.lpDesktop = const_cast<char*>("winsta0\\Default"); // TODO: maybe this should be \winlogon if we have logonui.exe?
    si.hStdError = m_stdOutWrite;
    si.hStdOutput = m_stdOutWrite;
    si.dwFlags |= STARTF_USESTDHANDLES;

    // the output pipe was given as the standard handles without letting the
    // child inherit it, so its output was lost
    InheritOnly inherit(si, m_stdOutWrite);

    LOG_INFO("starting new process as self");
    return CreateProcess(nullptr, LPSTR(command.c_str()), nullptr, nullptr, TRUE,
                         creationFlags | inherit.creationFlags(), nullptr, nullptr,
                         inherit.startupInfo(), &m_processInfo);
}

BOOL MSWindowsWatchdog::doStartProcessAsUser(std::string& command, HANDLE userToken,
                                             LPSECURITY_ATTRIBUTES sa)
{
    // clear, as we're reusing process info struct
    ZeroMemory(&m_processInfo, sizeof(PROCESS_INFORMATION));

    STARTUPINFO si;
    ZeroMemory(&si, sizeof(STARTUPINFO));
    si.cb = sizeof(STARTUPINFO);
    si.lpDesktop = const_cast<char*>("winsta0\\Default"); // TODO: maybe this should be \winlogon if we have logonui.exe?
    si.hStdError = m_stdOutWrite;
    si.hStdOutput = m_stdOutWrite;
    si.dwFlags |= STARTF_USESTDHANDLES;

    LPVOID environment;
    BOOL blockRet = CreateEnvironmentBlock(&environment, userToken, FALSE);
    if (!blockRet) {
        DWORD error = GetLastError();
        LOG_ERR("could not create environment block");
        CloseHandle(userToken);
        throw std::runtime_error(error_code_to_string_windows(error));
    }

    DWORD creationFlags =
        NORMAL_PRIORITY_CLASS |
        CREATE_NO_WINDOW |
        CREATE_UNICODE_ENVIRONMENT;

    // the child inherits only the write end of the output pipe, not every
    // inheritable handle of the service (its log file, which the user
    // could then write to)
    InheritOnly inherit(si, m_stdOutWrite);

    // re-launch in current active user session
    LOG_INFO("starting new process as privileged user");
    BOOL createRet = CreateProcessAsUser(userToken, nullptr, LPSTR(command.c_str()),
                                         sa, nullptr, TRUE,
                                         creationFlags | inherit.creationFlags(),
                                         environment, nullptr,
                                         inherit.startupInfo(), &m_processInfo);

    DestroyEnvironmentBlock(environment);
    CloseHandle(userToken);

    return createRet;
}

void
MSWindowsWatchdog::setCommand(const std::string& command, bool elevate)
{
    LOG_INFO("service command updated");
    std::lock_guard<std::mutex> lock(m_commandMutex);
    m_command = command;
    m_elevateProcess = elevate;
    m_commandChanged = true;
    m_processFailures = 0;
}

std::string
MSWindowsWatchdog::getCommand() const
{
    if (!m_autoDetectCommand) {
        std::lock_guard<std::mutex> lock(m_commandMutex);
        return m_command;
    }

    // seems like a fairly convoluted way to get the process name
    const char* launchName = App::instance().argsBase().m_exename.c_str();
    std::string args = ARCH->commandLine();

    // build up a full command line
    std::stringstream cmdTemp;
    cmdTemp << launchName << args;

    std::string cmd = cmdTemp.str();

    size_t i;
    std::string find = "--relaunch";
    while ((i = cmd.find(find)) != std::string::npos) {
        cmd.replace(i, find.length(), "");
    }

    return cmd;
}

void MSWindowsWatchdog::output_loop()
{
    // +1 char for \0
    CHAR buffer[kOutputBufferSize + 1];

    // a real handle (GetCurrentThread() is a pseudo handle), for stop()
    HANDLE self = nullptr;
    if (DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(),
                        &self, 0, FALSE, DUPLICATE_SAME_ACCESS)) {
        output_thread_handle_ = self;
    }

    while (m_monitoring) {

        DWORD bytesRead;
        BOOL success = ReadFile(m_stdOutRead, buffer, kOutputBufferSize, &bytesRead, nullptr);

        // assume the process has gone away? slow down
        // the reads until another one turns up.
        if (!success || bytesRead == 0) {
            qvkvm::this_thread_sleep(1);
        }
        else {
            buffer[bytesRead] = '\0';
            m_ipcLogOutputter.write(kINFO, buffer);
            if (m_fileLogOutputter != nullptr) {
                m_fileLogOutputter->write(kINFO, buffer);
            }
        }
    }
}

void
MSWindowsWatchdog::shutdownProcess(HANDLE handle, DWORD pid, int timeout)
{
    DWORD exitCode = 0;   // stays 0 (not active) if the call fails
    GetExitCodeProcess(handle, &exitCode);
    if (exitCode != STILL_ACTIVE) {
        return;
    }

    IpcShutdownMessage shutdown;
    m_ipcServer.send(shutdown, kIpcClientNode);

    // wait for process to exit gracefully.  waits on the process itself
    // rather than checking once a second, which delayed every restart
    // (e.g. on each desktop switch) by up to a second.
    if (WaitForSingleObject(handle, static_cast<DWORD>(timeout) * 1000) != WAIT_TIMEOUT) {
        // yay, we got a graceful shutdown. there should be no hook in use errors!
        LOG_INFO("process %d was shutdown gracefully", pid);
    }
    else {
        // if timeout reached, kill forcefully.
        // calling TerminateProcess on Quantum vKVM is very bad!
        // it causes the hook DLL to stay loaded in some apps,
        // making it impossible to start Quantum vKVM again.
        LOG_WARN("shutdown timed out after %d secs, forcefully terminating", timeout);
        TerminateProcess(handle, kExitSuccess);
    }
}

void MSWindowsWatchdog::closeProcessHandles()
{
    if (m_processInfo.hProcess != nullptr) {
        CloseHandle(m_processInfo.hProcess);
    }
    if (m_processInfo.hThread != nullptr) {
        CloseHandle(m_processInfo.hThread);
    }
    ZeroMemory(&m_processInfo, sizeof(PROCESS_INFORMATION));
}

void
MSWindowsWatchdog::shutdownExistingProcesses()
{
    // first we need to take a snapshot of the running processes
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        LOG_ERR("could not get process snapshot");
        throw std::runtime_error(error_code_to_string_windows(GetLastError()));
    }
    // closed on every way out, errors included
    auto close_snapshot = qvkvm::finally([snapshot]() { CloseHandle(snapshot); });

    PROCESSENTRY32 entry;
    entry.dwSize = sizeof(PROCESSENTRY32);

    // get the first process, and if we can't do that then it's
    // unlikely we can go any further
    BOOL gotEntry = Process32First(snapshot, &entry);
    if (!gotEntry) {
        LOG_ERR("could not get first process entry");
        throw std::runtime_error(error_code_to_string_windows(GetLastError()));
    }

    while (gotEntry) {

        // make sure we're not checking the system process
        if (entry.th32ProcessID != 0) {

            if (_stricmp(entry.szExeFile, "qvkvmc.exe") == 0 ||
                _stricmp(entry.szExeFile, "qvkvms.exe") == 0) {

                HANDLE handle = OpenProcess(PROCESS_ALL_ACCESS, FALSE, entry.th32ProcessID);
                if (handle != nullptr) {
                    shutdownProcess(handle, entry.th32ProcessID, 10);
                    CloseHandle(handle);
                }
                else {
                    LOG_WARN("could not open process %d to shut it down", entry.th32ProcessID);
                }
            }
        }

        // now move on to the next entry (if we're not at the end)
        gotEntry = Process32Next(snapshot, &entry);
        if (!gotEntry) {

            DWORD err = GetLastError();
            if (err != ERROR_NO_MORE_FILES) {

                // only worry about error if it's not the end of the snapshot
                LOG_ERR("could not get subsequent process entry");
                throw std::runtime_error(error_code_to_string_windows(err));
            }
        }
    }

    m_processRunning = false;
}

} // namespace qvkvm
