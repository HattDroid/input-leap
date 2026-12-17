/*
 * Quantum vKVM -- mouse and keyboard sharing utility
 * Copyright (C) 2012-2016 Symless Ltd.
 * Copyright (C) 2012 Nick Bolton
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

#include "qvkvm/win32/DaemonApp.h"

#include "qvkvm/App.h"
#include "qvkvm/ArgParser.h"
#include "qvkvm/ServerArgs.h"
#include "qvkvm/ClientArgs.h"
#include "ipc/IpcClientProxy.h"
#include "ipc/IpcMessage.h"
#include "ipc/IpcLogOutputter.h"
#include "net/SocketMultiplexer.h"
#include "arch/XArch.h"
#include "base/Log.h"
#include "base/EventQueue.h"
#include "base/log_outputters.h"
#include "common/DataDirectories.h"
#include "common/win32/encoding_utilities.h"
#include "io/filesystem.h"

#include "arch/win32/ArchMiscWindows.h"
#include "arch/win32/XArchWindows.h"
#include "qvkvm/Screen.h"
#include "platform/MSWindowsScreen.h"
#include "platform/MSWindowsDebugOutputter.h"
#include "platform/MSWindowsWatchdog.h"
#include "platform/MSWindowsEventQueueBuffer.h"

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <WtsApi32.h>
#include <ShlObj.h>
#include <KnownFolders.h>

#include <sddl.h>

#include <functional>
#include <string>
#include <iostream>
#include <sstream>
#include <vector>

#pragma comment(lib, "advapi32.lib")

namespace qvkvm {

// let interactive users start and stop this service, so that the GUI, which
// runs as the user, can stop it with Stop or Quit and start it with Start.
// the service runs as SYSTEM, which may change its own permissions.
static void allowInteractiveUsersToControlService()
{
    static const char* const kAce = "(A;;RPWP;;;IU)";  // start, stop

    SC_HANDLE manager = OpenSCManager(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (manager == nullptr) {
        return;
    }
    SC_HANDLE service = OpenServiceA(manager, "QuantumvKVM", READ_CONTROL | WRITE_DAC);
    if (service == nullptr) {
        CloseServiceHandle(manager);
        return;
    }

    DWORD needed = 0;
    QueryServiceObjectSecurity(service, DACL_SECURITY_INFORMATION, nullptr, 0, &needed);
    std::vector<BYTE> current(needed);
    LPSTR text = nullptr;
    if (needed != 0 &&
            QueryServiceObjectSecurity(service, DACL_SECURITY_INFORMATION, current.data(),
                                       needed, &needed) &&
            ConvertSecurityDescriptorToStringSecurityDescriptorA(
                current.data(), SDDL_REVISION_1, DACL_SECURITY_INFORMATION, &text, nullptr)) {
        std::string sddl(text);
        LocalFree(text);
        if (sddl.find(kAce) == std::string::npos) {
            sddl += kAce;
            PSECURITY_DESCRIPTOR updated = nullptr;
            if (ConvertStringSecurityDescriptorToSecurityDescriptorA(
                    sddl.c_str(), SDDL_REVISION_1, &updated, nullptr)) {
                if (SetServiceObjectSecurity(service, DACL_SECURITY_INFORMATION, updated)) {
                    LOG_DEBUG("allowed interactive users to start and stop the service");
                }
                else {
                    LOG_WARN("could not allow users to start and stop the service: %d",
                             GetLastError());
                }
                LocalFree(updated);
            }
        }
    }

    CloseServiceHandle(service);
    CloseServiceHandle(manager);
}

// the folder of a log file (UTF-8), created if missing
static void create_log_folder(const std::string& logFilename)
{
    std::error_code ec;
    fs::create_directories(fs::u8path(logFilename).parent_path(), ec);
}

// runs fn with the rights of the user signed in at the console, for a log
// file that user chose: with the service's own rights it could be any file.
// false if nobody is signed in or the rights couldn't be taken.
static bool as_console_user(const std::function<void()>& fn)
{
    HANDLE token = nullptr;
    if (!WTSQueryUserToken(WTSGetActiveConsoleSessionId(), &token)) {
        return false;
    }
    const bool impersonated = ImpersonateLoggedOnUser(token) != FALSE;
    if (impersonated) {
        try {
            fn();
        }
        catch (...) {
            RevertToSelf();
            CloseHandle(token);
            throw;
        }
        RevertToSelf();
    }
    CloseHandle(token);
    return impersonated;
}

static fs::path service_program_dir()
{
    std::wstring name(MAX_PATH, L'\0');
    for (;;) {
        DWORD size = GetModuleFileNameW(nullptr, name.data(), static_cast<DWORD>(name.size()));
        if (size == 0) {
            return {};
        }
        if (size < name.size()) {
            name.resize(size);
            break;
        }
        name.resize(name.size() * 2);
    }
    return fs::path(name).parent_path();
}

// the profile folder the GUI passes: the console user's own, or the portable
// folder.  the server or client, possibly running with the service's rights,
// reads its settings there and writes to it (the screen saver restore note).
static bool is_allowed_profile_dir(const std::string& value)
{
    std::vector<fs::path> allowed;
    if (DataDirectories::portable()) {
        allowed.push_back(DataDirectories::portable_dir());
    }
    HANDLE token = nullptr;
    if (WTSQueryUserToken(WTSGetActiveConsoleSessionId(), &token)) {
        PWSTR folder = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, token, &folder))) {
            allowed.push_back(fs::path(folder) / "QuantumvKVM");
        }
        CoTaskMemFree(folder);
        CloseHandle(token);
    }

    std::error_code ec;
    const fs::path requested = fs::weakly_canonical(fs::u8path(value), ec);
    if (ec) {
        return false;
    }
    for (const auto& dir : allowed) {
        const fs::path canonical = fs::weakly_canonical(dir, ec);
        if (!ec && CompareStringOrdinal(requested.c_str(), -1, canonical.c_str(), -1, TRUE) == CSTR_EQUAL) {
            return true;
        }
    }
    return false;
}

// the arguments the GUI passes (MainWindow::startCmdApp(); everything else
// is in the settings file), and a few harmless ones.  others would have the
// server or client, possibly running with the service's rights, write or
// load files where the caller chose (--drop-dir, --plugin-dir, -l, which the
// service didn't strip as it does --log) or lower its security
// (--disable-client-cert-checking).
static bool has_only_gui_arguments(const std::vector<std::string>& args, bool check_profile)
{
    static const char* const flags[] = {
        "-f", "--no-daemon", "--no-tray", "--ipc", "--settings", "--stop-on-desk-switch",
        "-1", "--no-restart", "--restart", "--no-hooks", "--enable-crypto",
    };
    static const char* const with_value[] = {
        "--profile-dir", "--log", "-d", "--debug", "-n", "--name",
    };
    auto is_one_of = [](const std::string& arg, const auto& list) {
        for (const char* item : list) {
            if (arg == item) {
                return true;
            }
        }
        return false;
    };
    for (std::size_t i = 1; i < args.size(); ++i) {
        if (is_one_of(args[i], flags)) {
            continue;
        }
        if (is_one_of(args[i], with_value) && i + 1 < args.size()) {
            if (check_profile && args[i] == "--profile-dir" && !is_allowed_profile_dir(args[i + 1])) {
                LOG_ERR("refused profile folder for the server or client: %s", args[i + 1].c_str());
                return false;
            }
            ++i;
            continue;
        }
        LOG_ERR("refused argument for the server or client: %s", args[i].c_str());
        return false;
    }
    return true;
}

// The service starts what it is asked to, with its own rights when asked to
// elevate, and anything on this computer can ask (the IPC port is open to
// every local program). So it only starts the server or the client next to
// it, with the arguments the GUI uses: true if args[0] is one of them, which
// it is then set to, so that the command built from args runs exactly that
// program.
static bool is_allowed_command(std::vector<std::string>& args, bool check_profile)
{
    if (args.empty() || !has_only_gui_arguments(args, check_profile)) {
        return false;
    }
    const fs::path dir = service_program_dir();
    if (dir.empty()) {
        return false;
    }
    std::error_code ec;
    const fs::path requested = fs::weakly_canonical(fs::u8path(args[0]), ec);
    if (ec) {
        return false;
    }
    for (const char* name : {"qvkvms.exe", "qvkvmc.exe"}) {
        const fs::path allowed = fs::weakly_canonical(dir / name, ec);
        if (!ec && CompareStringOrdinal(requested.c_str(), -1, allowed.c_str(), -1, TRUE) == CSTR_EQUAL) {
            args[0] = allowed.u8string();
            return true;
        }
    }
    return false;
}

// the command, rebuilt from its checked parts: Windows splits a command
// line its own way, so the one checked is the one that runs. empty if it
// isn't the server or the client next to the service.
static std::string checked_command(const std::string& command)
{
    std::string copy = command;
    std::vector<std::string> args;
    ArgParser::splitCommandString(copy, args);
    // (the profile isn't checked: the stored command was checked when it
    // came, it is in a file only the service and administrators may write,
    // and at startup nobody may be signed in yet to check it against)
    if (!is_allowed_command(args, false)) {
        LOG_ERR("refused to start a command other than Quantum vKVM's server or client, as the GUI starts them: %s",
                command.c_str());
        return {};
    }
    return ArgParser::assembleCommand(args);
}

DaemonApp* DaemonApp::s_instance = nullptr;

int
mainLoopStatic()
{
    DaemonApp::s_instance->mainLoop(true);
    return kExitSuccess;
}

int
mainLoopStatic(int, const char**)
{
    return ArchMiscWindows::runDaemon(mainLoopStatic);
}

DaemonApp::DaemonApp() :
    m_watchdog(nullptr),
    m_ipcServer(nullptr),
    m_ipcLogOutputter(nullptr),
    m_events(nullptr),
    m_fileLogOutputter(nullptr)
{
    s_instance = this;
}

DaemonApp::~DaemonApp()
{
}

int
DaemonApp::run(int argc, char** argv)
{
    // win32 instance needed for threading, etc.
    ArchMiscWindows::setInstanceWin32(GetModuleHandle(nullptr));

    Arch arch;
    arch.init();

    Log log;
    EventQueue events;
    m_events = &events;

    bool uninstall = false;
    try
    {
        // sends debug messages to visual studio console window.
        log.insert(new MSWindowsDebugOutputter());

        // default log level to system setting.
        std::string logLevel = arch.setting("LogLevel");
        if (logLevel != "")
            log.setFilter(logLevel.c_str());

        bool foreground = false;

        for (int i = 1; i < argc; ++i) {
            std::string arg(argv[i]);

            if (arg == "/f" || arg == "-f") {
                foreground = true;
            }
            else if (arg == "/install") {
                uninstall = true;
                arch.installDaemon();
                return kExitSuccess;
            }
            else if (arg == "/uninstall") {
                arch.uninstallDaemon();
                return kExitSuccess;
            }
            else {
                std::stringstream ss;
                ss << "Unrecognized argument: " << arg;
                foregroundError(ss.str().c_str());
                return kExitArgs;
            }
        }

        if (foreground) {
            // add a console to catch Ctrl+C and run process in foreground
            // instead of daemonizing. useful for debugging.
            if (IsDebuggerPresent())
                AllocConsole();
            mainLoop(false);
        }
        else {
            arch.daemonize("QuantumvKVM", mainLoopStatic);
        }

        return kExitSuccess;
    }
    catch (std::runtime_error& e) {
        std::string message = e.what();
        if (uninstall && (message.find("The service has not been started") != std::string::npos)) {
            // TODO: if we're keeping this use error code instead (what is it?!).
            // HACK: this message happens intermittently, not sure where from but
            // it's quite misleading for the user. they thing something has gone
            // horribly wrong, but it's just the service manager reporting a false
            // positive (the service has actually shut down in most cases).
        }
        else {
            foregroundError(message.c_str());
        }
        return kExitFailed;
    }
    catch (std::exception& e) {
        foregroundError(e.what());
        return kExitFailed;
    }
    catch (...) {
        foregroundError("Unrecognized error.");
        return kExitFailed;
    }
}

void
DaemonApp::mainLoop(bool daemonized)
{
    try
    {
        DAEMON_RUNNING(true);

        if (daemonized) {
            // a file the user chose is written with the user's rights
            const bool userFile = !ARCH->setting("LogFilename").empty();
            m_fileLogOutputter = new FileLogOutputter(
                        logFilename().c_str(),
                        userFile ? FileLogOutputter::FileAccess(as_console_user)
                                 : FileLogOutputter::FileAccess());
            CLOG->insert(m_fileLogOutputter);
            allowInteractiveUsersToControlService();
        }

        // create socket multiplexer.  this must happen after daemonization
        // on unix because threads evaporate across a fork().
        SocketMultiplexer multiplexer;

        // uses event queue, must be created here.
        m_ipcServer = new IpcServer(m_events, &multiplexer);

        // send logging to gui via ipc, log system adopts outputter.
        m_ipcLogOutputter = new IpcLogOutputter(*m_ipcServer, kIpcClientGui, true);
        CLOG->insert(m_ipcLogOutputter);

        m_watchdog = new MSWindowsWatchdog(daemonized, false, *m_ipcServer, *m_ipcLogOutputter);
        m_watchdog->setFileLogOutputter(m_fileLogOutputter);

        m_events->add_handler(EventType::IPC_SERVER_MESSAGE_RECEIVED, m_ipcServer,
                              [this](const auto& event) { handle_ipc_message(event); });
        m_ipcServer->listen();

        // install the platform event queue to handle service stop events.
        m_events->set_buffer(std::make_unique<MSWindowsEventQueueBuffer>(m_events));

        std::string command = ARCH->setting("Command");
        bool elevate = ARCH->setting("Elevate") == "1";
        if (command != "") {
            command = checked_command(command);
        }
        if (command != "") {
            LOG_INFO("using last known command: %s", command.c_str());
            m_watchdog->setCommand(command, elevate);
        }

        m_watchdog->startAsync();

        m_events->loop();

        m_watchdog->stop();
        delete m_watchdog;

        m_events->remove_handler(EventType::IPC_SERVER_MESSAGE_RECEIVED, m_ipcServer);

        CLOG->remove(m_ipcLogOutputter);
        delete m_ipcLogOutputter;
        delete m_ipcServer;

        DAEMON_RUNNING(false);
    }
    catch (std::exception& e) {
        LOG_CRIT("An error occurred: %s", e.what());
    }
    catch (...) {
        LOG_CRIT("An unknown error occurred.\n");
    }
}

void
DaemonApp::foregroundError(const char* message)
{
    // UTF-8, as everything: the ANSI MessageBox garbled anything not ASCII
    auto text = utf8_to_win_char(message);
    MessageBoxW(nullptr, text.data(), L"Quantum vKVM Service", MB_OK | MB_ICONERROR);
}

std::string
DaemonApp::logFilename()
{
    std::string logFilename = ARCH->setting("LogFilename");
    if (logFilename.empty())
        return defaultLogFilename();
    // a file the user chose: its folder is created with the user's rights,
    // when the file is opened
    return logFilename;
}

std::string
DaemonApp::defaultLogFilename()
{
    std::string logFilename = (qvkvm::DataDirectories::global() / LOG_FILENAME).u8string();
    create_log_folder(logFilename);
    return logFilename;
}

void DaemonApp::handle_ipc_message(const Event& e)
{
    const IpcMessage& m = e.get_data_as<IpcMessage>();
    switch (m.type()) {
        case kIpcCommand: {
            const IpcCommandMessage& cm = static_cast<const IpcCommandMessage&>(m);
            std::string command = cm.command();

            // if empty quotes, clear.
            if (command == "\"\"") {
                command.clear();
            }

            if (!command.empty()) {
                LOG_DEBUG("new command, elevate=%d command=%s", cm.elevate(), command.c_str());

                std::vector<std::string> argsArray;
                ArgParser::splitCommandString(command, argsArray);
                if (!is_allowed_command(argsArray, true)) {
                    LOG_ERR("refused to start a command other than Quantum vKVM's server or client, as the GUI starts them: %s",
                            command.c_str());
                    break;
                }
                command = ArgParser::assembleCommand(argsArray);
                ArgParser argParser(nullptr);
                // (the log file of a --settings command is in the settings file)
                argParser.set_log_file_with_ipc(true);
                const char** argv = argParser.getArgv(argsArray);
                ServerArgs serverArgs;
                ClientArgs clientArgs;
                int argc = static_cast<int>(argsArray.size());
                // the file name: the folder could contain "qvkvms" too
                bool server = CompareStringOrdinal(fs::u8path(argsArray[0]).filename().c_str(), -1,
                                                   L"qvkvms.exe", -1, TRUE) == CSTR_EQUAL;
                ArgsBase* argBase = nullptr;

                if (server) {
                    argParser.parseServerArgs(serverArgs, argc, argv);
                    argBase = &serverArgs;
                }
                else {
                    argParser.parseClientArgs(clientArgs, argc, argv);
                    argBase = &clientArgs;
                }

                delete[] argv;

                // (a command without --debug has no level: a null pointer, which made
                // the string constructor crash)
                std::string logLevel(argBase->m_logFilter != nullptr ? argBase->m_logFilter : "");
                if (!logLevel.empty()) {
                    try {
                        // change log level based on that in the command string
                        // and change to that log level now.
                        ARCH->setting("LogLevel", logLevel);
                        CLOG->setFilter(logLevel.c_str());
                    }
                    catch (std::runtime_error& e) {
                        LOG_ERR("failed to save LogLevel setting, %s", e.what());
                    }
                }

                // eg. no log-to-file while running in foreground
                if (m_fileLogOutputter != nullptr) {
                    std::string logFilename;
                    if (argBase->m_logFile != nullptr) {
                        logFilename = std::string(argBase->m_logFile);
                        // (a failure here ended the service's main loop)
                        try {
                            ARCH->setting("LogFilename", logFilename);
                        }
                        catch (std::runtime_error& e) {
                            LOG_ERR("failed to save LogFilename setting, %s", e.what());
                        }
                        m_watchdog->setFileLogOutputter(m_fileLogOutputter);
                        command = ArgParser::assembleCommand(argsArray, "--log", 1);
                        LOG_DEBUG("removed log file argument and filename %s from command ", logFilename.c_str());
                        LOG_DEBUG("new command, elevate=%d command=%s", cm.elevate(), command.c_str());
                        // the user's file, with the user's rights
                        m_fileLogOutputter->setLogFilename(logFilename.c_str(), as_console_user);
                    } else {
                        m_watchdog->setFileLogOutputter(nullptr);
                        // forget the user's file: the next start of the
                        // service logged to it again
                        try {
                            ARCH->setting("LogFilename", std::string());
                        }
                        catch (std::runtime_error& e) {
                            LOG_ERR("failed to save LogFilename setting, %s", e.what());
                        }
                        // keep the service's own log going to its default
                        // file: an empty name stopped it from logging at all
                        logFilename = defaultLogFilename();
                        m_fileLogOutputter->setLogFilename(logFilename.c_str());
                    }
                }
            }
            else {
                LOG_DEBUG("empty command, elevate=%d", cm.elevate());
            }

            try {
                // store command in system settings. this is used when the daemon
                // next starts.
                ARCH->setting("Command", command);

                // TODO: it would be nice to store bools/ints...
                ARCH->setting("Elevate", std::string(cm.elevate() ? "1" : "0"));
            }
            catch (std::runtime_error& e) {
                LOG_ERR("failed to save settings, %s", e.what());
            }

            // tell the relauncher about the new command. this causes the
            // relauncher to stop the existing command and start the new
            // command.
            m_watchdog->setCommand(command, cm.elevate());

            break;
        }

        case kIpcHello:
            const auto& hm = static_cast<const IpcHelloMessage&>(m);
            std::string type;
            switch (hm.clientType()) {
                case kIpcClientGui: type = "gui"; break;
                case kIpcClientNode: type = "node"; break;
                default: type = "unknown"; break;
            }

            LOG_DEBUG("ipc hello, type=%s", type.c_str());

            const char * serverstatus = m_watchdog->isProcessActive() ? "active" : "not active";

            // using CLOG_PRINT here allows the GUI to see that the server status
            // regardless of which log level is set
            LOG_PRINT("server status: %s", serverstatus);

            m_ipcLogOutputter->notifyBuffer();
            break;
    }
}

} // namespace qvkvm
