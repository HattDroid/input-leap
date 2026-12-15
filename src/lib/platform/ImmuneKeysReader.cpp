/*
* InputLeap -- mouse and keyboard sharing utility
* Copyright (C) 2018 Deuauche Open Source Group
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

#include "ImmuneKeysReader.h"
#include "io/filesystem.h"

#include <fstream>
#include <string>

namespace inputleap {

const char CommentChar = '#';

static void add_key(const std::string& line, std::vector<DWORD> &keys)
{
    // skip blanks, including the CR of a file with Windows line ends: a
    // blank line of such a file used to be a bad line, which dropped the
    // rest of the list.  ignore blank lines and comment lines.
    auto first = line.find_first_not_of(" \t\r");
    if (first != std::string::npos && line[first] != CommentChar)
        keys.emplace_back(std::stoul(line.substr(first), nullptr, 0));
}

/*static*/ bool ImmuneKeysReader::get_list(const char * const path, std::vector<DWORD> &keys, std::string &badline)
{
    // default values for return params
    keys.clear();
    badline.clear();
    // the path is UTF-8
    std::ifstream stream;
    open_utf8_path(stream, fs::u8path(path), std::ios::in);
    if (stream.is_open()) {
        // (a fixed size line buffer silently stopped at a longer line)
        std::string line;
        while (std::getline(stream, line)) {
            try {
                add_key(line, keys);
            } catch (...) {
                badline = line;
                return false;
            }
        }
    }
    return true;
}

} // namespace inputleap
