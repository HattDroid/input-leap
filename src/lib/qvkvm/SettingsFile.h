/*
 * Quantum vKVM -- mouse and keyboard sharing utility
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

#include <map>
#include <string>

namespace qvkvm {

//! The GUI's settings, QuantumvKVM.conf, as read by the server and client
/*!
The file is written by Qt (QSettings, INI format). Keys of the [General]
section are stored as they are ("port"), keys of other sections as
"section/key" ("internalConfig/enableDragAndDrop"). Values are text, in UTF-8.
*/
class SettingsFile {
public:
    //! the file name, in the profile folder
    static const char* const kFileName;
    //! the server layout written by the GUI, in the profile folder
    static const char* const kServerLayoutName;

    //! reads the file; false if it can't be opened
    bool load(const fs::path& path);
    //! parses the text of a file
    void parse(const std::string& text);

    bool has(const std::string& key) const;
    std::string get(const std::string& key, const std::string& fallback = "") const;
    bool get_bool(const std::string& key, bool fallback) const;
    int get_int(const std::string& key, int fallback) const;

    //! turns a value as written in the file into its text
    static std::string unescape_value(const std::string& raw);
    //! turns a key or section name as written in the file into its text
    static std::string unescape_key(const std::string& raw);

private:
    std::map<std::string, std::string> values_;
};

} // namespace qvkvm
