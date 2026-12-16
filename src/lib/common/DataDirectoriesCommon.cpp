/*  Quantum vKVM -- mouse and keyboard sharing utility
    Copyright (C) InputLeap contributors

    This package is free software; you can redistribute it and/or
    modify it under the terms of the GNU General Public License
    found in the file LICENSE that should have accompanied this file.

    This package is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include "DataDirectories.h"

#include <system_error>

namespace qvkvm {

fs::path DataDirectories::old_profile(OldApp app)
{
    std::error_code ec;
    for (const auto& dir : old_profile_dirs(app)) {
        if (fs::is_directory(dir / "SSL", ec)) {
            return dir;
        }
    }
    return {};
}

bool DataDirectories::remove_old_profiles(OldApp app)
{
    bool ok = true;
    for (const auto& dir : old_profile_dirs(app)) {
        // only a full path to the old program's own folder: a relative one
        // would be taken from wherever the program was started
        if (!dir.is_absolute() || !dir.has_parent_path() || dir.parent_path() == dir.root_path()) {
            ok = false;
            continue;
        }
        std::error_code ec;
        fs::remove_all(dir, ec);
        if (ec) {
            ok = false;
        }
    }
    return ok;
}

bool DataDirectories::import_old_ssl(OldApp app)
{
    auto old_dir = old_profile(app);
    if (old_dir.empty()) {
        return false;
    }

    // best effort with error codes: a failed import must not stop the program
    std::error_code ec;
    auto ssl_dir = profile() / "SSL";
    fs::create_directories(ssl_dir, ec);
    fs::copy(old_dir / "SSL", ssl_dir,
             fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
    if (ec) {
        return false;
    }

    // the old fingerprint files match the old certificate, so it replaces ours
    auto old_cert = ssl_dir / (app == OldApp::InputLeap ? "InputLeap.pem" : "Barrier.pem");
    if (fs::is_regular_file(old_cert, ec)) {
        fs::rename(old_cert, ssl_certificate_path(), ec);
        if (ec) {
            return false;
        }
    }
    return true;
}

} // namespace qvkvm
