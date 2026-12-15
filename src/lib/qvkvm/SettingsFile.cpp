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

#include "qvkvm/SettingsFile.h"

#include <cstdlib>
#include <fstream>
#include <sstream>

namespace qvkvm {

const char* const SettingsFile::kFileName = "QuantumvKVM.conf";
const char* const SettingsFile::kServerLayoutName = "server.conf";

namespace {

void append_utf8(std::string& out, unsigned long cp)
{
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x110000) {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool is_space(char c)
{
    return c == ' ' || c == '\t';
}

std::string trim(const std::string& s)
{
    size_t begin = 0;
    size_t end = s.size();
    while (begin < end && (is_space(s[begin]) || s[begin] == '\r')) ++begin;
    while (end > begin && (is_space(s[end - 1]) || s[end - 1] == '\r')) --end;
    return s.substr(begin, end - begin);
}

} // namespace

std::string SettingsFile::unescape_value(const std::string& raw)
{
    // the rules of QSettings' INI writer: text with special characters is
    // put in quotes, control and (Qt 5) non-ASCII characters are written as
    // escapes, and text that starts with '@' gets another '@'
    std::string out;
    bool quoted = false;
    size_t pending_spaces = 0;
    for (size_t i = 0; i < raw.size(); ++i) {
        char c = raw[i];
        if (!quoted && is_space(c)) {
            // spaces outside quotes count only between other characters
            if (!out.empty())
                ++pending_spaces;
            continue;
        }
        out.append(pending_spaces, ' ');
        pending_spaces = 0;

        if (c == '"') {
            quoted = !quoted;
        } else if (c == '\\' && i + 1 < raw.size()) {
            char e = raw[++i];
            switch (e) {
            case 'a': out += '\a'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'v': out += '\v'; break;
            case 'x': {
                unsigned long cp = 0;
                while (i + 1 < raw.size() && hex_digit(raw[i + 1]) >= 0) {
                    cp = cp * 16 + static_cast<unsigned long>(hex_digit(raw[++i]));
                    if (cp > 0x10FFFF)
                        cp = 0xFFFD;
                }
                append_utf8(out, cp);
                break;
            }
            default:
                if (e >= '0' && e <= '7') {
                    unsigned long cp = static_cast<unsigned long>(e - '0');
                    while (i + 1 < raw.size() && raw[i + 1] >= '0' && raw[i + 1] <= '7') {
                        cp = cp * 8 + static_cast<unsigned long>(raw[++i] - '0');
                        if (cp > 0x10FFFF)
                            cp = 0xFFFD;
                    }
                    append_utf8(out, cp);
                } else {
                    // \" \' \\ \? and anything else: the character itself
                    out += e;
                }
                break;
            }
        } else {
            out += c;
        }
    }

    if (out.compare(0, 2, "@@") == 0)
        return out.substr(1);
    if (out == "@Invalid()")
        return "";
    return out;
}

std::string SettingsFile::unescape_key(const std::string& raw)
{
    // QSettings writes %XX for bytes and %UXXXX for other characters, and
    // '\' for the '/' between groups
    std::string out;
    for (size_t i = 0; i < raw.size(); ++i) {
        char c = raw[i];
        if (c == '%' && i + 5 < raw.size() && raw[i + 1] == 'U' &&
            hex_digit(raw[i + 2]) >= 0 && hex_digit(raw[i + 3]) >= 0 &&
            hex_digit(raw[i + 4]) >= 0 && hex_digit(raw[i + 5]) >= 0) {
            unsigned long cp = 0;
            for (int k = 2; k <= 5; ++k)
                cp = cp * 16 + static_cast<unsigned long>(hex_digit(raw[i + k]));
            append_utf8(out, cp);
            i += 5;
        } else if (c == '%' && i + 2 < raw.size() &&
                   hex_digit(raw[i + 1]) >= 0 && hex_digit(raw[i + 2]) >= 0) {
            out += static_cast<char>(hex_digit(raw[i + 1]) * 16 + hex_digit(raw[i + 2]));
            i += 2;
        } else if (c == '\\') {
            out += '/';
        } else {
            out += c;
        }
    }
    return out;
}

bool SettingsFile::load(const fs::path& path)
{
    std::ifstream file;
    open_utf8_path(file, path, std::ios_base::in | std::ios_base::binary);
    if (!file.is_open())
        return false;
    std::ostringstream text;
    text << file.rdbuf();
    parse(text.str());
    return true;
}

void SettingsFile::parse(const std::string& text)
{
    values_.clear();
    std::string section;
    std::istringstream lines(text);
    std::string line;
    bool first = true;
    while (std::getline(lines, line)) {
        if (first) {
            first = false;
            // a UTF-8 byte order mark
            if (line.compare(0, 3, "\xEF\xBB\xBF") == 0)
                line.erase(0, 3);
        }
        line = trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#')
            continue;

        if (line[0] == '[') {
            size_t end = line.find(']');
            std::string name = unescape_key(trim(line.substr(1, end == std::string::npos ? std::string::npos : end - 1)));
            // QSettings keeps top level keys in [General]
            section = (name == "General") ? "" : name;
            continue;
        }

        size_t eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        std::string key = unescape_key(trim(line.substr(0, eq)));
        if (key.empty())
            continue;
        if (!section.empty())
            key = section + "/" + key;
        values_[key] = unescape_value(line.substr(eq + 1));
    }
}

bool SettingsFile::has(const std::string& key) const
{
    return values_.find(key) != values_.end();
}

std::string SettingsFile::get(const std::string& key, const std::string& fallback) const
{
    auto it = values_.find(key);
    return it == values_.end() ? fallback : it->second;
}

bool SettingsFile::get_bool(const std::string& key, bool fallback) const
{
    auto it = values_.find(key);
    if (it == values_.end())
        return fallback;
    const std::string& v = it->second;
    if (v == "true" || v == "1")
        return true;
    if (v == "false" || v == "0")
        return false;
    return fallback;
}

int SettingsFile::get_int(const std::string& key, int fallback) const
{
    auto it = values_.find(key);
    if (it == values_.end() || it->second.empty())
        return fallback;
    char* end = nullptr;
    long v = std::strtol(it->second.c_str(), &end, 10);
    if (end == nullptr || *end != '\0' || v < -2147483647L || v > 2147483647L)
        return fallback;
    return static_cast<int>(v);
}

} // namespace qvkvm
