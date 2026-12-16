/*
 * Quantum vKVM -- mouse and keyboard sharing utility
 * Copyright (C) 2014-2016 Symless Ltd.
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

#include "qvkvm/DropHelper.h"

#include "base/Log.h"
#include "io/filesystem.h"

#include <cctype>
#include <cstring>
#include <fstream>
#include <string>

namespace qvkvm {

// a file name from the other computer: no control characters (line breaks
// would add lines of their own to the log), and on Windows none of the
// characters and device names it reserves (a ':' writes an alternate data
// stream, "CON" or "NUL" are devices)
static bool is_valid_drop_name(const std::string& name)
{
    if (name.empty() || name == "." || name == "..") {
        return false;
    }
    for (unsigned char c : name) {
        if (c < 0x20 || c == 0x7f) {
            return false;
        }
#ifdef SYSAPI_WIN32
        if (std::strchr("<>:\"|?*", c) != nullptr) {
            return false;
        }
#endif
    }
#ifdef SYSAPI_WIN32
    if (name.back() == '.' || name.back() == ' ') {
        return false;
    }
    std::string base = name.substr(0, name.find('.'));
    while (!base.empty() && base.back() == ' ') {
        base.pop_back();
    }
    for (auto& c : base) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    static const char* const reserved[] = { "CON", "PRN", "AUX", "NUL" };
    for (const char* r : reserved) {
        if (base == r) {
            return false;
        }
    }
    if (base.size() == 4 && (base.compare(0, 3, "COM") == 0 || base.compare(0, 3, "LPT") == 0) &&
        base[3] >= '0' && base[3] <= '9') {
        return false;
    }
#endif
    return true;
}

void
DropHelper::writeToDir(const std::string& destination, DragFileList& fileList, std::string& data)
{
    LOG_DEBUG("dropping file, files=%zi target=%s", fileList.size(), destination.c_str());

    if (!destination.empty() && fileList.size() > 0) {
        // the name comes from the other computer: keep only the name
        // itself.  a name with directories (e.g. "..\\..\\x", where the
        // sender's path used "/") was written outside the drop directory.
        std::string name = fileList.at(0).getFilename();
        auto slash = name.find_last_of("/\\");
        if (slash != std::string::npos) {
            name.erase(0, slash + 1);
        }
        if (!is_valid_drop_name(name)) {
            LOG_ERR("drop file failed: invalid file name");
            fileList.clear();
            return;
        }

        // never replace a file already there: the other computer may send a
        // file at any time, and could otherwise overwrite anything in the
        // drop directory (the desktop by default), a shortcut for example.
        // "name (2).ext" and so on instead.
        const fs::path dir = fs::u8path(destination);
        fs::path target = dir / fs::u8path(name);
        std::error_code ec;
        if (fs::exists(target, ec) || ec) {
            const fs::path stem = fs::u8path(name).stem();
            const fs::path ext = fs::u8path(name).extension();
            bool found = false;
            for (int i = 2; i < 1000 && !found; ++i) {
                fs::path candidate = dir / stem;
                candidate += fs::u8path(" (" + std::to_string(i) + ")");
                candidate += ext;
                if (!fs::exists(candidate, ec) && !ec) {
                    target = candidate;
                    found = true;
                }
            }
            if (!found) {
                LOG_ERR("drop file failed: no free name for %s", name.c_str());
                fileList.clear();
                return;
            }
        }
        const std::string dropTarget = target.u8string();

        std::fstream file;
        open_utf8_path(file, target, std::ios::out | std::ios::binary);
        if (!file.is_open()) {
            LOG_ERR("drop file failed: can not open %s", dropTarget.c_str());
            fileList.clear();
            return;
        }

        file.write(data.c_str(), data.size());
        file.close();

        LOG_INFO("dropped file \"%s\"", dropTarget.c_str());

        fileList.clear();
    }
    else {
        LOG_ERR("drop file failed: drop target is empty");
    }
}

} // namespace qvkvm
