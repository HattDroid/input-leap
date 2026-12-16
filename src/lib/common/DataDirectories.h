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

#pragma once

#include "io/filesystem.h"

#include <vector>

namespace qvkvm {

class DataDirectories
{
public:
    // Windows: true when a file named "portable" is next to the program.
    // everything is then kept in the program's folder (profile() and
    // global()), and nothing in the user's or the system's folders.
    // always false elsewhere.
    static bool portable();

    // the program's own folder in portable mode, empty otherwise
    static const fs::path& portable_dir();

    static const fs::path& profile();
    static const fs::path& profile(const fs::path& path);

    static const fs::path& global();
    static const fs::path& global(const fs::path& path);

    static const fs::path& systemconfig();
    static const fs::path& systemconfig(const fs::path& path);

    static fs::path ssl_fingerprints_path();
    static fs::path local_ssl_fingerprints_path();
    static fs::path trusted_servers_ssl_fingerprints_path();
    static fs::path trusted_clients_ssl_fingerprints_path();
    static fs::path ssl_certificate_path();

    // earlier programs whose settings can be imported
    enum class OldApp { InputLeap, Barrier };

    // the profile folder of an older install that holds SSL data, or an
    // empty path if there is none
    static fs::path old_profile(OldApp app);

    // every profile folder of an older install that exists
    static std::vector<fs::path> old_profile_dirs(OldApp app);

    // deletes every profile folder of an older install; false if one could
    // not be deleted
    static bool remove_old_profiles(OldApp app);

    // copies the certificate and trusted fingerprints of an older install
    // over the current ones; false if there was nothing to copy or the copy
    // failed
    static bool import_old_ssl(OldApp app);
private:
    static fs::path _profile;
    static fs::path _global;
    static fs::path _systemconfig;
};

} // namespace qvkvm
