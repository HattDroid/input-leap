/*
* Quantum vKVM -- mouse and keyboard sharing utility
* Copyright (C) 2018 Debauchee Open Source Group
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

#include "../DataDirectories.h"
#include "encoding_utilities.h"

#include <Shlobj.h>

#include <system_error>

namespace qvkvm {

static fs::path known_folder_path(const KNOWNFOLDERID& id)
{
    fs::path path;
    WCHAR* buffer = nullptr;
    HRESULT result = SHGetKnownFolderPath(id, 0, nullptr, &buffer);
    if (result == S_OK) {
        path = fs::path(std::wstring(buffer));
    }
    // freed whether it succeeded or not
    CoTaskMemFree(buffer);
    return path;
}

const fs::path& DataDirectories::portable_dir()
{
    static const fs::path dir = [] {
        // the folder of the running program, whatever its name's length
        std::wstring name(MAX_PATH, L'\0');
        for (;;) {
            DWORD size = GetModuleFileNameW(nullptr, name.data(),
                                            static_cast<DWORD>(name.size()));
            if (size == 0) {
                return fs::path();
            }
            if (size < name.size()) {
                name.resize(size);
                break;
            }
            name.resize(name.size() * 2);
        }
        fs::path folder = fs::path(name).parent_path();
        std::error_code ec;
        if (fs::is_regular_file(folder / "portable", ec)) {
            return folder;
        }
        return fs::path();
    }();
    return dir;
}

bool DataDirectories::portable()
{
    return !portable_dir().empty();
}

const fs::path& DataDirectories::profile()
{
    if (_profile.empty()) {
        if (portable()) {
            _profile = portable_dir();
        } else {
            auto basedir = known_folder_path(FOLDERID_LocalAppData);
            _profile = basedir / "QuantumvKVM";
        }
    }
    return _profile;
}
std::vector<fs::path> DataDirectories::old_profile_dirs(OldApp app)
{
    auto dir = known_folder_path(FOLDERID_LocalAppData) /
               (app == OldApp::InputLeap ? "InputLeap" : "Barrier");
    std::error_code ec;
    if (fs::is_directory(dir, ec)) {
        return {dir};
    }
    return {};
}

const fs::path& DataDirectories::profile(const fs::path& path)
{
    _profile = path;
    return _profile;
}

const fs::path& DataDirectories::global()
{
    if (_global.empty()) {
        if (portable()) {
            _global = portable_dir();
        } else {
            _global = known_folder_path(FOLDERID_ProgramData) / "QuantumvKVM";
        }
    }
    return _global;
}
const fs::path& DataDirectories::global(const fs::path& path)
{
    _global = path;
    return _global;
}

const fs::path& DataDirectories::systemconfig()
{
    // systemconfig() is a special case in that it will track the current value
    // of global() unless and until it is explicitly set otherwise
    // previously it would default to the windows folder which was horrible!
    if (_systemconfig.empty())
        return global();
    return _systemconfig;
}

const fs::path& DataDirectories::systemconfig(const fs::path& path)
{
    _systemconfig = path;
    return _systemconfig;
}

} // namespace qvkvm
