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

#include "arch/win32/ArchSystemWindows.h"

#include <map>
#include <mutex>
#include <stdexcept>
#include <string>

#include <windows.h>
#include <aclapi.h>
#include <sddl.h>
#include <shlobj.h>

// The service settings (Command, Elevate, LogLevel, LogFilename) live in
// %ProgramData%\QuantumvKVM\service.conf, one "Name=value" per line.
//
// The service launches Command, possibly elevated, so only SYSTEM and
// Administrators may ever write it. Normal users can create folders in
// ProgramData, so the folder is given a protected ACL (SYSTEM and
// Administrators full control, Users read), and a folder or file that isn't
// owned by SYSTEM or Administrators is never read or written.

namespace qvkvm {

namespace {

const wchar_t kFolderName[] = L"QuantumvKVM";
const wchar_t kFileName[] = L"service.conf";
const wchar_t kTempName[] = L"service.conf.tmp";
const wchar_t kSddl[] = L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;FRFX;;;BU)";
const DWORD kMaxFileSize = 64 * 1024;

std::mutex s_mutex;

struct Handle {
    HANDLE h = INVALID_HANDLE_VALUE;
    explicit Handle(HANDLE handle) : h(handle) {}
    ~Handle() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    bool valid() const { return h != INVALID_HANDLE_VALUE; }
};

std::wstring folder_path()
{
    std::wstring path;
    PWSTR buffer = nullptr;
    if (SHGetKnownFolderPath(FOLDERID_ProgramData, 0, nullptr, &buffer) == S_OK) {
        path = std::wstring(buffer) + L"\\" + kFolderName;
    }
    CoTaskMemFree(buffer);
    return path;
}

// opens a file or folder without following links or junctions
HANDLE open_no_follow(const std::wstring& path, DWORD access)
{
    return CreateFileW(path.c_str(), access,
                       FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                       OPEN_EXISTING,
                       FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
}

// true when it's a real file or folder (no link) owned by SYSTEM or Administrators
bool is_trusted(HANDLE handle)
{
    BY_HANDLE_FILE_INFORMATION info;
    if (!GetFileInformationByHandle(handle, &info) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        return false;
    }

    PSID owner = nullptr;
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (GetSecurityInfo(handle, SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION,
                        &owner, nullptr, nullptr, nullptr, &sd) != ERROR_SUCCESS) {
        return false;
    }
    bool trusted = owner != nullptr &&
                   (IsWellKnownSid(owner, WinLocalSystemSid) ||
                    IsWellKnownSid(owner, WinBuiltinAdministratorsSid));
    LocalFree(sd);
    return trusted;
}

// parses the file; returns no values if it's missing or can't be trusted
std::map<std::string, std::string> read_values(const std::wstring& folder)
{
    std::map<std::string, std::string> values;
    if (folder.empty())
        return values;

    Handle dir(open_no_follow(folder, READ_CONTROL | FILE_READ_ATTRIBUTES));
    if (!dir.valid() || !is_trusted(dir.h))
        return values;

    Handle file(open_no_follow(folder + L"\\" + kFileName,
                               GENERIC_READ | READ_CONTROL));
    if (!file.valid() || !is_trusted(file.h))
        return values;

    LARGE_INTEGER size;
    if (!GetFileSizeEx(file.h, &size) || size.QuadPart > kMaxFileSize)
        return values;

    std::string data(static_cast<size_t>(size.QuadPart), '\0');
    DWORD read = 0;
    if (!data.empty() &&
        !ReadFile(file.h, &data[0], static_cast<DWORD>(data.size()), &read, nullptr)) {
        return values;
    }
    data.resize(read);

    size_t pos = 0;
    while (pos < data.size()) {
        size_t end = data.find('\n', pos);
        if (end == std::string::npos)
            end = data.size();
        std::string line = data.substr(pos, end - pos);
        pos = end + 1;
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        size_t eq = line.find('=');
        if (eq == std::string::npos || eq == 0)
            continue;
        values[line.substr(0, eq)] = line.substr(eq + 1);
    }
    return values;
}

// creates the folder locked down, or locks down an existing trusted one
void prepare_folder(const std::wstring& folder)
{
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(kSddl, SDDL_REVISION_1,
                                                              &sd, nullptr)) {
        throw std::runtime_error("could not build the settings folder permissions");
    }

    SECURITY_ATTRIBUTES sa = { sizeof(sa), sd, FALSE };
    bool created = CreateDirectoryW(folder.c_str(), &sa) != 0;
    DWORD error = created ? ERROR_SUCCESS : GetLastError();
    if (!created && error != ERROR_ALREADY_EXISTS) {
        LocalFree(sd);
        throw std::runtime_error("could not create the settings folder");
    }

    Handle dir(open_no_follow(folder, READ_CONTROL | WRITE_DAC | FILE_READ_ATTRIBUTES));
    if (!dir.valid() || !is_trusted(dir.h)) {
        LocalFree(sd);
        throw std::runtime_error("the settings folder is not owned by SYSTEM or "
                                 "Administrators; remove it and try again");
    }

    if (!created) {
        // an older folder may have the default, weaker ProgramData permissions
        BOOL present = FALSE;
        BOOL defaulted = FALSE;
        PACL dacl = nullptr;
        GetSecurityDescriptorDacl(sd, &present, &dacl, &defaulted);
        DWORD result = SetSecurityInfo(dir.h, SE_FILE_OBJECT,
                                       DACL_SECURITY_INFORMATION |
                                       PROTECTED_DACL_SECURITY_INFORMATION,
                                       nullptr, nullptr, dacl, nullptr);
        if (result != ERROR_SUCCESS) {
            LocalFree(sd);
            throw std::runtime_error("could not secure the settings folder");
        }
    }
    LocalFree(sd);
}

void write_values(const std::wstring& folder,
                  const std::map<std::string, std::string>& values)
{
    std::string data;
    for (const auto& value : values) {
        data += value.first + "=" + value.second + "\r\n";
    }

    // write a new file and swap it in, so a reader never sees half a file and
    // nothing already at the target is written through
    const std::wstring temp = folder + L"\\" + kTempName;
    DeleteFileW(temp.c_str());
    {
        Handle file(CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!file.valid())
            throw std::runtime_error("could not write the service settings");
        DWORD written = 0;
        if ((!data.empty() &&
             (!WriteFile(file.h, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) ||
              written != data.size())) ||
            !FlushFileBuffers(file.h)) {
            CloseHandle(file.h);
            file.h = INVALID_HANDLE_VALUE;
            DeleteFileW(temp.c_str());
            throw std::runtime_error("could not write the service settings");
        }
    }

    const std::wstring target = folder + L"\\" + kFileName;
    if (!MoveFileExW(temp.c_str(), target.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temp.c_str());
        throw std::runtime_error("could not save the service settings");
    }
}

} // namespace

ArchSystemWindows::ArchSystemWindows()
{
    // do nothing
}

ArchSystemWindows::~ArchSystemWindows()
{
    // do nothing
}

std::string
ArchSystemWindows::setting(const std::string& valueName) const
{
    std::lock_guard<std::mutex> lock(s_mutex);
    auto values = read_values(folder_path());
    auto it = values.find(valueName);
    return it == values.end() ? std::string() : it->second;
}

void
ArchSystemWindows::setting(const std::string& valueName, const std::string& valueString) const
{
    if (valueName.empty() || valueName.find_first_of("=\r\n") != std::string::npos ||
        valueString.find_first_of("\r\n") != std::string::npos) {
        throw std::runtime_error("invalid service setting: " + valueName);
    }

    std::lock_guard<std::mutex> lock(s_mutex);
    const std::wstring folder = folder_path();
    if (folder.empty())
        throw std::runtime_error("could not find the ProgramData folder");

    prepare_folder(folder);
    auto values = read_values(folder);
    values[valueName] = valueString;
    write_values(folder, values);
}

} // namespace qvkvm
