/*
 * Quantum vKVM -- mouse and keyboard sharing utility
 * Copyright (C) 2012-2016 Symless Ltd.
 * Copyright (C) 2012 Nick Bolton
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

// uncomment to debug this end of IPC chatter
//#define QVKVM_IPC_VERBOSE

#include "IpcReader.h"
#include <QTcpSocket>
#include "Ipc.h"
#include <QMutex>
#include <QByteArray>
#include <cstdint>
#include <cstring>

#ifdef QVKVM_IPC_VERBOSE
#include <iostream>
#define IPC_LOG(x) (x)
#else // not defined QVKVM_IPC_VERBOSE
#define IPC_LOG(x)
#endif

IpcReader::IpcReader(QTcpSocket* socket) :
m_Socket(socket)
{
}

IpcReader::~IpcReader()
{
}

void IpcReader::start()
{
    connect(m_Socket, &QTcpSocket::readyRead, this, &IpcReader::read);
}

void IpcReader::stop()
{
    disconnect(m_Socket, &QTcpSocket::readyRead, this, &IpcReader::read);
}

void IpcReader::read()
{
    // messages may arrive in pieces.  this used to wait for the rest of a
    // message, on the GUI thread and with no time limit, and spun forever
    // if the service went away in the middle of one.  keep what came and
    // handle the messages once they are complete instead.
    QMutexLocker locker(&m_Mutex);
    IPC_LOG(std::cout << "ready read" << std::endl);
    m_Buffer.append(m_Socket->readAll());

    // a log line message: code, 4 byte length, text
    const int kHeaderSize = 8;
    while (m_Buffer.size() >= kHeaderSize) {
        if (memcmp(m_Buffer.constData(), kIpcMsgLogLine, 4) != 0) {
            IPC_LOG(std::cerr << "aborting, message invalid" << std::endl);
            m_Buffer.clear();
            return;
        }
        // (log lines are short: a bigger length was buffered for, up to 2 GB)
        const int kMaxLength = 1024 * 1024;
        int len = bytesToInt(m_Buffer.constData() + 4, 4);
        if (len < 0 || len > kMaxLength) {
            IPC_LOG(std::cerr << "aborting, length invalid" << std::endl);
            m_Buffer.clear();
            return;
        }
        if (m_Buffer.size() - kHeaderSize < len) {
            // wait for the rest
            break;
        }
        QString line = QString::fromUtf8(m_Buffer.constData() + kHeaderSize, len);
        m_Buffer.remove(0, kHeaderSize + len);

        Q_EMIT readLogLine(line);
    }

    IPC_LOG(std::cout << "read done" << std::endl);
}

void IpcReader::reset()
{
    QMutexLocker locker(&m_Mutex);
    m_Buffer.clear();
}

int IpcReader::bytesToInt(const char *buffer, int size)
{
    if (size == 1) {
        return static_cast<unsigned char>(buffer[0]);
    }
    else if (size == 2) {
        return
            ((static_cast<unsigned char>(buffer[0])) << 8) +
              static_cast<unsigned char>(buffer[1]);
    }
    else if (size == 4) {
        // unsigned: shifting into the sign bit of an int is undefined
        const std::uint32_t value =
            (static_cast<std::uint32_t>(static_cast<unsigned char>(buffer[0])) << 24) |
            (static_cast<std::uint32_t>(static_cast<unsigned char>(buffer[1])) << 16) |
            (static_cast<std::uint32_t>(static_cast<unsigned char>(buffer[2])) << 8) |
             static_cast<std::uint32_t>(static_cast<unsigned char>(buffer[3]));
        return value > 0x7fffffffu ? -1 : static_cast<int>(value);
    }
    else {
        return 0;
    }
}
