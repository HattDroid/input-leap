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

#include "platform/MSWindowsDropTarget.h"

#include "base/Log.h"
#include "common/common.h"
#include "common/win32/encoding_utilities.h"

#include <algorithm>
#include <string>
#include <vector>
#include <Shlobj.h>

namespace qvkvm {

void getDropData(IDataObject *pDataObject);

MSWindowsDropTarget* MSWindowsDropTarget::s_instance = nullptr;

MSWindowsDropTarget::MSWindowsDropTarget() :
    m_refCount(1),
    m_allowDrop(false)
{
    s_instance = this;
}

MSWindowsDropTarget::~MSWindowsDropTarget()
{
    if (s_instance == this) {
        s_instance = nullptr;
    }
}

MSWindowsDropTarget&
MSWindowsDropTarget::instance()
{
    assert(s_instance != nullptr);
    return *s_instance;
}

HRESULT
MSWindowsDropTarget::DragEnter(IDataObject* dataObject, DWORD keyState, POINTL point, DWORD* effect)
{
    // check if data object contain drop
    m_allowDrop = queryDataObject(dataObject);
    if (m_allowDrop) {
        getDropData(dataObject);
    }

    *effect = DROPEFFECT_NONE;

    return S_OK;
}

HRESULT
MSWindowsDropTarget::DragOver(DWORD keyState, POINTL point, DWORD* effect)
{
    *effect = DROPEFFECT_NONE;

    return S_OK;
}

HRESULT
MSWindowsDropTarget::DragLeave(void)
{
    return S_OK;
}

HRESULT
MSWindowsDropTarget::Drop(IDataObject* dataObject, DWORD keyState, POINTL point, DWORD* effect)
{
    *effect = DROPEFFECT_NONE;

    return S_OK;
}

bool
MSWindowsDropTarget::queryDataObject(IDataObject* dataObject)
{
    // check if it supports CF_HDROP using a HGLOBAL
    FORMATETC fmtetc = { CF_HDROP, 0, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };

    return dataObject->QueryGetData(&fmtetc) == S_OK ? true : false;
}

void
MSWindowsDropTarget::setDraggingFilename(char* const filename)
{
    m_dragFilename = filename;
}

std::string
MSWindowsDropTarget::getDraggingFilename()
{
    return m_dragFilename;
}

void
MSWindowsDropTarget::clearDraggingFilename()
{
    m_dragFilename.clear();
}

void
getDropData(IDataObject* dataObject)
{
    // construct a FORMATETC object
    FORMATETC fmtEtc = { CF_HDROP, 0, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
    STGMEDIUM stgMed;

    // See if the dataobject contains any DROP stored as a HGLOBAL
    if (dataObject->QueryGetData(&fmtEtc) == S_OK) {
        if (dataObject->GetData(&fmtEtc, &stgMed) == S_OK) {
            // get data here
            const DROPFILES* dropFiles = static_cast<const DROPFILES*>(GlobalLock(stgMed.hGlobal));
            // the data comes from another program: the name must start
            // after the header and end inside the block
            SIZE_T size = dropFiles != nullptr ? GlobalSize(stgMed.hGlobal) : 0;
            bool valid = dropFiles != nullptr && size >= sizeof(DROPFILES) &&
                         dropFiles->pFiles >= sizeof(DROPFILES) && dropFiles->pFiles < size;
            if (valid) {
                const BYTE* begin = reinterpret_cast<const BYTE*>(dropFiles) + dropFiles->pFiles;
                const BYTE* end = reinterpret_cast<const BYTE*>(dropFiles) + size;
                valid = false;
                if (dropFiles->fWide) {
                    for (const BYTE* p = begin; p + 1 < end; p += sizeof(wchar_t)) {
                        if (*reinterpret_cast<const wchar_t*>(p) == L'\0') {
                            valid = true;
                            break;
                        }
                    }
                }
                else {
                    valid = std::find(begin, end, 0) != end;
                }
            }

            // data object global handler contains:
            // DROPFILES, then the file names, each null terminated, from
            // the offset it gives (assumed to directly follow it before)
            // TODO: get multiple filenames
            if (valid && dropFiles->fWide) {
                const wchar_t* wcData = reinterpret_cast<const wchar_t*>(
                    reinterpret_cast<const BYTE*>(dropFiles) + dropFiles->pFiles);

                // file names travel as UTF-8 (and are opened as UTF-8,
                // see open_utf8_path()).  wcstombs() used the C locale and
                // a buffer of one byte per character: a name with
                // characters outside it came out cut short or garbled.
                std::string filename = win_wchar_to_utf8(wcData);
                MSWindowsDropTarget::instance().setDraggingFilename(&filename[0]);
            }
            else if (valid) {
                // ANSI names, in the system code page: to UTF-8 as well
                const char* name = reinterpret_cast<const char*>(dropFiles) + dropFiles->pFiles;
                int length = MultiByteToWideChar(CP_ACP, 0, name, -1, nullptr, 0);
                if (length > 0) {
                    std::vector<WCHAR> wide(length);
                    MultiByteToWideChar(CP_ACP, 0, name, -1, wide.data(), length);
                    std::string filename = win_wchar_to_utf8(wide.data());
                    MSWindowsDropTarget::instance().setDraggingFilename(&filename[0]);
                }
            }

            if (dropFiles != nullptr) {
                GlobalUnlock(stgMed.hGlobal);
            }

            // release the data using the COM API
            ReleaseStgMedium(&stgMed);
        }
    }
}

HRESULT __stdcall
MSWindowsDropTarget::QueryInterface (REFIID iid, void ** object)
{
    if (iid == IID_IDropTarget || iid == IID_IUnknown) {
        AddRef();
        *object = this;
        return S_OK;
    }
    else {
        *object = 0;
        return E_NOINTERFACE;
    }
}

ULONG __stdcall
MSWindowsDropTarget::AddRef(void)
{
    return InterlockedIncrement(&m_refCount);
}

ULONG __stdcall
MSWindowsDropTarget::Release(void)
{
    LONG count = InterlockedDecrement(&m_refCount);

    if (count == 0) {
        delete this;
        return 0;
    }
    else {
        return count;
    }
}

} // namespace qvkvm
