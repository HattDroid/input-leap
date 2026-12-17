/*
 * Quantum vKVM -- mouse and keyboard sharing utility
 * Copyright (C) 2013-2016 Symless Ltd.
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

#include "qvkvm/DragInformation.h"
#include "base/Log.h"
#include "io/filesystem.h"

#include <fstream>
#include <sstream>
#include <stdexcept>

namespace qvkvm {

DragInformation::DragInformation() :
    m_filename(),
    m_filesize(0)
{
}

void DragInformation::parseDragInfo(DragFileList& dragFileList, std::uint32_t fileNum,
                                    std::string data)
{
    size_t startPos = 0;
    size_t findResult1 = 0;
    size_t findResult2 = 0;
    dragFileList.clear();
    std::string slash("\\");
    if (data.find("/", startPos) != std::string::npos) {
        slash = "/";
    }

    std::uint32_t index = 0;
    while (index < fileNum) {
        findResult1 = data.find(',', startPos);
        findResult2 = data.find_last_of(slash, findResult1);

        if (findResult1 == startPos) {
            //TODO: file number does not match, something goes wrong
            break;
        }

        if (findResult1 == std::string::npos) {
            break;
        }

        // set filename.  (an entry without one used to make the size below
        // go to a missing entry, which threw.)
        if (findResult2 == std::string::npos || findResult2 < startPos) {
            findResult2 = startPos - 1;
        }
        if (findResult1 - findResult2 <= 1) {
            break;
        }
        auto filename = data.substr(findResult2 + 1, findResult1 - findResult2 - 1);
        DragInformation di;
        di.setFilename(filename);
        dragFileList.push_back(di);
        startPos = findResult1 + 1;

        //set filesize
        findResult2 = data.find(',', startPos);
        if (findResult2 != std::string::npos && findResult2 - findResult1 > 1) {
            auto filesize = data.substr(findResult1 + 1, findResult2 - findResult1 - 1);
            size_t size = stringToNum(filesize);
            dragFileList.back().setFilesize(size);
        }
        // continue after the size: this went on from the size itself, so
        // every file after the first was read wrong
        if (findResult2 == std::string::npos) {
            break;
        }
        startPos = findResult2 + 1;

        ++index;
    }

    LOG_DEBUG("drag info received, total drag file number: %zi",
        dragFileList.size());

    for (size_t i = 0; i < dragFileList.size(); ++i) {
        LOG_DEBUG("dragging file %zi name: %s",
            i + 1,
            dragFileList.at(i).getFilename().c_str());
    }
}

std::string DragInformation::getDragFileExtension(std::string filename)
{
    size_t findResult = std::string::npos;
    findResult = filename.find_last_of(".", filename.size());
    if (findResult != std::string::npos) {
        return filename.substr(findResult + 1, filename.size() - findResult - 1);
    }
    else {
        return "";
    }
}

int
DragInformation::setupDragInfo(DragFileList& fileList, std::string& output)
{
    // a file that can't be read (gone, or not allowed) is left out: the
    // exception ended the server, from the thread this runs in
    int count = 0;
    for (auto& file : fileList) {
        std::string filesize;
        try {
            filesize = getFileSize(file.getFilename());
        }
        catch (const std::runtime_error&) {
            LOG_WARN("cannot read the dragged file \"%s\"", file.getFilename().c_str());
            continue;
        }
        output.append(file.getFilename());
        output.append(",");
        output.append(filesize);
        output.append(",");
        ++count;
    }
    return count;
}

bool DragInformation::isFileValid(std::string filename)
{
    bool result = false;
    // names are UTF-8 (opening them as narrow strings used the ANSI code
    // page on Windows)
    std::fstream file;
    open_utf8_path(file, fs::u8path(filename), std::ios::in | std::ios::binary);

    if (file.is_open()) {
        result = true;
    }

    return result;
}

size_t DragInformation::stringToNum(std::string& str)
{
    std::istringstream iss(str.c_str());
    size_t size = 0;   // (stays 0 if it isn't a number: was uninitialized)
    iss >> size;
    return size;
}

std::string DragInformation::getFileSize(std::string& filename)
{
    // names are UTF-8 (opening them as narrow strings used the ANSI code
    // page on Windows)
    std::fstream file;
    open_utf8_path(file, fs::u8path(filename), std::ios::in | std::ios::binary);

    if (!file.is_open()) {
      throw std::runtime_error("failed to get file size");
    }

    // check file size
    file.seekg(0, std::ios::end);
    const std::streamoff size = file.tellg();
    if (size < 0) {
        throw std::runtime_error("failed to get file size");
    }
    return std::to_string(size);
}

} // namespace qvkvm
