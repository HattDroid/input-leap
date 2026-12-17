/*
 * Quantum vKVM -- mouse and keyboard sharing utility
 * Copyright (C) 2015-2016 Symless Ltd.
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

#include "SslCertificate.h"
#include "common/DataDirectories.h"
#include "base/finally.h"
#include "io/filesystem.h"
#include "net/FingerprintDatabase.h"
#include "net/SecureUtils.h"

#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509.h>

SslCertificate::SslCertificate(QObject *parent) :
    QObject(parent)
{
    if (qvkvm::DataDirectories::profile().empty()) {
        Q_EMIT error(tr("Failed to get profile directory."));
    }
}

void SslCertificate::generateCertificate()
{
    auto cert_path = qvkvm::DataDirectories::ssl_certificate_path();

    if (!qvkvm::fs::exists(cert_path) || !is_certificate_valid(cert_path)) {
        try {
            auto cert_dir = cert_path.parent_path();
            if (!qvkvm::fs::exists(cert_dir)) {
                qvkvm::fs::create_directories(cert_dir);
            }

            qvkvm::generate_pem_self_signed_cert(cert_path.u8string());
        }  catch (const std::exception& e) {
            Q_EMIT error(QString("SSL tool failed: %1").arg(e.what()));
            return;
        }

        Q_EMIT info(tr("SSL certificate generated."));
    }

#if !defined(Q_OS_WIN)
    // the file holds the private key: one made by an older version, or
    // imported from InputLeap or Barrier, may be readable by every local user
    {
        std::error_code ec;
        qvkvm::fs::permissions(cert_path,
                               qvkvm::fs::perms::owner_read | qvkvm::fs::perms::owner_write,
                               qvkvm::fs::perm_options::replace, ec);
    }
#endif

    generate_fingerprint(cert_path);

    Q_EMIT generateFinished();
}

void SslCertificate::generate_fingerprint(const qvkvm::fs::path& cert_path)
{
    try {
        auto local_path = qvkvm::DataDirectories::local_ssl_fingerprints_path();
        auto local_dir = local_path.parent_path();
        if (!qvkvm::fs::exists(local_dir)) {
            qvkvm::fs::create_directories(local_dir);
        }

        qvkvm::FingerprintDatabase db;
        db.add_trusted(qvkvm::get_pem_file_cert_fingerprint(cert_path.u8string(),
                                                              qvkvm::FingerprintType::SHA1));
        db.add_trusted(qvkvm::get_pem_file_cert_fingerprint(cert_path.u8string(),
                                                              qvkvm::FingerprintType::SHA256));
        db.write(local_path);

        Q_EMIT info(tr("SSL fingerprint generated."));
    } catch (const std::exception& e) {
        Q_EMIT error(tr("Failed to find SSL fingerprint.") + " " + e.what());
    }
}

bool SslCertificate::is_certificate_valid(const qvkvm::fs::path& path)
{
    OpenSSL_add_all_algorithms();
    ERR_load_crypto_strings();

    auto fp = qvkvm::fopen_utf8_path(path, "r");
    if (!fp) {
        Q_EMIT info(tr("Could not read from default certificate file."));
        return false;
    }
    auto file_close = qvkvm::finally([fp]() { std::fclose(fp); });

    auto* cert = PEM_read_X509(fp, nullptr, nullptr, nullptr);
    if (!cert) {
        Q_EMIT info(tr("Error loading default certificate file to memory."));
        return false;
    }
    auto cert_free = qvkvm::finally([cert]() { X509_free(cert); });

    auto* pubkey = X509_get_pubkey(cert);
    if (!pubkey) {
        Q_EMIT info(tr("Default certificate key file does not contain valid public key"));
        return false;
    }
    auto pubkey_free = qvkvm::finally([pubkey]() { EVP_PKEY_free(pubkey); });

    auto type = EVP_PKEY_type(EVP_PKEY_id(pubkey));
    if (type != EVP_PKEY_RSA && type != EVP_PKEY_DSA) {
        Q_EMIT info(tr("Public key in default certificate key file is not RSA or DSA"));
        return false;
    }

    auto bits = EVP_PKEY_bits(pubkey);
    if (bits < 2048) {
        // We could have small keys in old Quantum vKVM installations
        Q_EMIT info(tr("Public key in default certificate key file is too small."));
        return false;
    }

    return true;
}
