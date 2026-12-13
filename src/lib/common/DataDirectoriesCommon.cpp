/*  InputLeap -- mouse and keyboard sharing utility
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

namespace inputleap {

// copying an old profile is best effort: these used the throwing
// filesystem calls, so e.g. an unreadable old profile threw out of
// DataDirectories::profile() and stopped the program

void maybe_copy_old_profile_cert(const fs::path& old_profile_path,
                                 const fs::path& curr_profile_path)
{
    (void) old_profile_path;
    std::error_code ec;
    auto old_cert_path = curr_profile_path / "SSL" / "Barrier.pem";
    auto new_cert_path = curr_profile_path / "SSL" / "InputLeap.pem";
    if (fs::is_regular_file(old_cert_path, ec) && !fs::exists(new_cert_path, ec)) {
        fs::rename(old_cert_path, new_cert_path, ec);
    }
}

void maybe_copy_old_profile_ssl(const fs::path& old_profile_path,
                                const fs::path& curr_profile_path)
{
    std::error_code ec;
    if (fs::exists(curr_profile_path / "SSL", ec) || ec) {
        return;
    }
    if (!fs::is_directory(old_profile_path / "SSL", ec)) {
        return;
    }
    fs::copy(old_profile_path / "SSL", curr_profile_path / "SSL", fs::copy_options::recursive, ec);
    maybe_copy_old_profile_cert(old_profile_path, curr_profile_path);
}

void DataDirectories::maybe_copy_old_profile(const fs::path& old_profile_path,
                                             const fs::path& curr_profile_path)
{
    std::error_code ec;
    if (fs::exists(curr_profile_path, ec)) {
        maybe_copy_old_profile_ssl(old_profile_path, curr_profile_path);
        return;
    }
    if (ec) {
        return;
    }

    if (!fs::is_directory(old_profile_path, ec)) {
        return;
    }
    fs::copy(old_profile_path, curr_profile_path, fs::copy_options::recursive, ec);
    maybe_copy_old_profile_cert(old_profile_path, curr_profile_path);
}

} // namespace inputleap
