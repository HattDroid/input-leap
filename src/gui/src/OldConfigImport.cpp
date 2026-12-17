/*
 * Quantum vKVM -- mouse and keyboard sharing utility
 * Copyright (C) 2026 Quantum vKVM contributors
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

#include "OldConfigImport.h"

#include <QCheckBox>
#include <QDateTime>
#include <QDirIterator>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QStringList>

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

using qvkvm::DataDirectories;

namespace {

QString tr(const char* text)
{
    return QCoreApplication::translate("OldConfigImport", text);
}

QList<OldConfigSource> all_sources()
{
    return {
        {DataDirectories::OldApp::InputLeap, QStringLiteral("InputLeap")},
        {DataDirectories::OldApp::Barrier, QStringLiteral("Barrier")},
    };
}

// the GUI settings each program kept (QSettings organization, application)
std::unique_ptr<QSettings> old_settings_of(DataDirectories::OldApp app)
{
    if (app == DataDirectories::OldApp::InputLeap) {
        return std::make_unique<QSettings>(QStringLiteral("InputLeap"), QStringLiteral("InputLeap"));
    }
    return std::make_unique<QSettings>(QStringLiteral("Debauchee"), QStringLiteral("Barrier"));
}

// what deleting the old install removes, for the warning
QStringList old_locations(DataDirectories::OldApp app)
{
    QStringList locations;
    auto settings = old_settings_of(app);
    if (!settings->allKeys().isEmpty()) {
        locations << QDir::toNativeSeparators(settings->fileName());
    }
    for (const auto& dir : DataDirectories::old_profile_dirs(app)) {
        locations << QDir::toNativeSeparators(QString::fromStdString(dir.u8string()));
    }
    return locations;
}

// Minimal zip writer for the backup: deflated entries, UTF-8 names, no zip64
// (a backup is a few kilobytes). Qt has no public zip API, and qCompress
// gives a zlib stream whose deflate data is what a zip entry holds.
class ZipWriter {
public:
    void add(const QString& name, const QByteArray& data, const QDateTime& modified)
    {
        Entry entry;
        entry.name = name.toUtf8();
        entry.crc = crc32(data);
        entry.size = static_cast<std::uint32_t>(data.size());
        entry.offset = static_cast<std::uint32_t>(out_.size());
        dos_time(modified, entry.time, entry.date);

        QByteArray stored = data;
        entry.method = 0;
        if (!data.isEmpty()) {
            // qCompress: 4-byte length, 2-byte zlib header, deflate, 4-byte adler32
            const QByteArray zlib = qCompress(data, 9);
            if (zlib.size() > 10 && zlib.size() - 10 < data.size()) {
                stored = zlib.mid(6, zlib.size() - 10);
                entry.method = 8;
            }
        }
        entry.compressed_size = static_cast<std::uint32_t>(stored.size());

        put32(0x04034b50);
        put_common(entry);
        out_.append(entry.name);
        out_.append(stored);
        entries_.push_back(entry);
    }

    QByteArray finish()
    {
        const auto directory_offset = static_cast<std::uint32_t>(out_.size());
        for (const auto& entry : entries_) {
            put32(0x02014b50);
            put16(20); // made by: zip 2.0
            put_common(entry);
            put16(0); // comment length
            put16(0); // disk number
            put16(0); // internal attributes
            put32(0); // external attributes
            put32(entry.offset);
            out_.append(entry.name);
        }
        const auto directory_size = static_cast<std::uint32_t>(out_.size()) - directory_offset;
        put32(0x06054b50);
        put16(0);
        put16(0);
        put16(static_cast<std::uint16_t>(entries_.size()));
        put16(static_cast<std::uint16_t>(entries_.size()));
        put32(directory_size);
        put32(directory_offset);
        put16(0);
        return out_;
    }

private:
    struct Entry {
        QByteArray name;
        std::uint32_t crc = 0;
        std::uint32_t size = 0;
        std::uint32_t compressed_size = 0;
        std::uint32_t offset = 0;
        std::uint16_t method = 0;
        std::uint16_t time = 0;
        std::uint16_t date = 0;
    };

    // the fields shared by the local header and the central directory
    void put_common(const Entry& entry)
    {
        put16(20);      // version needed: 2.0
        put16(1 << 11); // names are UTF-8
        put16(entry.method);
        put16(entry.time);
        put16(entry.date);
        put32(entry.crc);
        put32(entry.compressed_size);
        put32(entry.size);
        put16(static_cast<std::uint16_t>(entry.name.size()));
        put16(0); // extra field length
    }

    void put16(std::uint16_t value)
    {
        out_.append(static_cast<char>(value & 0xff));
        out_.append(static_cast<char>(value >> 8));
    }

    void put32(std::uint32_t value)
    {
        put16(static_cast<std::uint16_t>(value & 0xffff));
        put16(static_cast<std::uint16_t>(value >> 16));
    }

    static void dos_time(const QDateTime& when, std::uint16_t& time, std::uint16_t& date)
    {
        const QDateTime local = when.isValid() ? when.toLocalTime() : QDateTime::currentDateTime();
        const int year = qBound(1980, local.date().year(), 2107);
        date = static_cast<std::uint16_t>(((year - 1980) << 9) | (local.date().month() << 5) |
                                          local.date().day());
        time = static_cast<std::uint16_t>((local.time().hour() << 11) |
                                          (local.time().minute() << 5) |
                                          (local.time().second() / 2));
    }

    static std::uint32_t crc32(const QByteArray& data)
    {
        static const auto table = [] {
            std::array<std::uint32_t, 256> t{};
            for (std::uint32_t i = 0; i < 256; i++) {
                std::uint32_t c = i;
                for (int k = 0; k < 8; k++) {
                    c = (c & 1) ? 0xedb88320u ^ (c >> 1) : c >> 1;
                }
                t[i] = c;
            }
            return t;
        }();
        std::uint32_t crc = 0xffffffffu;
        for (char byte : data) {
            crc = table[(crc ^ static_cast<std::uint8_t>(byte)) & 0xff] ^ (crc >> 8);
        }
        return crc ^ 0xffffffffu;
    }

    QByteArray out_;
    std::vector<Entry> entries_;
};

// What backup_old_config managed to do.
struct BackupResult {
    QString path;         // the zip, empty if no backup could be written
    QString error;        // why not, when path is empty
    QStringList skipped;  // files that could not be read and are not in the backup
};

// Packs the old settings and folders into
// <profile>/Backups/<name>-backup-<date>-<time>.zip. Log files are left out to
// keep it small. A file that can not be read (locked, no access) is left out
// and listed, rather than failing the whole backup.
BackupResult backup_old_config(const OldConfigSource& source)
{
    BackupResult result;
    ZipWriter zip;
    QStringList locations;

    const QString backup_dir =
        QString::fromStdString((DataDirectories::profile() / "Backups").u8string());
    if (!QDir().mkpath(backup_dir)) {
        result.error = tr("The folder %1 could not be created.")
                           .arg(QDir::toNativeSeparators(backup_dir));
        return result;
    }
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));

    auto old_settings = old_settings_of(source.app);
    const auto keys = old_settings->allKeys();
    if (!keys.isEmpty()) {
        // an INI copy works the same for the registry, .conf and .plist; it is
        // written next to the backup (not in the temp folder) and removed again
        const QString ini_path = backup_dir + QStringLiteral("/") + source.name +
                                 QStringLiteral("-settings-") + stamp + QStringLiteral(".ini");
        QFile::remove(ini_path);
        {
            QSettings ini(ini_path, QSettings::IniFormat);
            for (const auto& key : keys) {
                ini.setValue(key, old_settings->value(key));
            }
            ini.sync();
            if (ini.status() != QSettings::NoError) {
                QFile::remove(ini_path);
                result.error = tr("The settings could not be written to %1.")
                                   .arg(QDir::toNativeSeparators(ini_path));
                return result;
            }
        }
        QFile ini_read(ini_path);
        if (!ini_read.open(QIODevice::ReadOnly)) {
            result.error = tr("%1 could not be read back: %2")
                               .arg(QDir::toNativeSeparators(ini_path), ini_read.errorString());
            QFile::remove(ini_path);
            return result;
        }
        zip.add(QStringLiteral("settings.ini"), ini_read.readAll(), QDateTime::currentDateTime());
        ini_read.close();
        QFile::remove(ini_path);
        locations << QStringLiteral("settings.ini = ") +
                     QDir::toNativeSeparators(old_settings->fileName());
    }

    int folder_number = 0;
    for (const auto& dir_path : DataDirectories::old_profile_dirs(source.app)) {
        const QString dir = QString::fromStdString(dir_path.u8string());
        const QString prefix = QStringLiteral("folder%1/").arg(++folder_number);
        locations << prefix + QStringLiteral(" = ") + QDir::toNativeSeparators(dir);

        QDirIterator it(dir, QDir::Files | QDir::Hidden | QDir::NoSymLinks,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString file_path = it.next();
            if (file_path.endsWith(QStringLiteral(".log"), Qt::CaseInsensitive)) {
                continue;
            }
            QFile file(file_path);
            if (!file.open(QIODevice::ReadOnly)) {
                result.skipped << QDir::toNativeSeparators(file_path) + QStringLiteral(" (") +
                                  file.errorString() + QStringLiteral(")");
                continue;
            }
            zip.add(prefix + QDir(dir).relativeFilePath(file_path), file.readAll(),
                    QFileInfo(file_path).lastModified());
        }
    }
    if (!result.skipped.isEmpty()) {
        locations << QString() << QStringLiteral("Files that could not be read and are not included:")
                  << result.skipped;
    }

    zip.add(QStringLiteral("locations.txt"),
            (QStringLiteral("Backup of %1, made by Quantum vKVM before importing it.\n"
                            "Where each part of this backup came from:\n\n").arg(source.name) +
             locations.join(QStringLiteral("\n")) + QStringLiteral("\n")).toUtf8(),
            QDateTime::currentDateTime());

    const QString backup_path = backup_dir + QStringLiteral("/") + source.name +
        QStringLiteral("-backup-") + stamp + QStringLiteral(".zip");

    QSaveFile out(backup_path);
    if (!out.open(QIODevice::WriteOnly)) {
        result.error = tr("%1 could not be created: %2")
                           .arg(QDir::toNativeSeparators(backup_path), out.errorString());
        return result;
    }
    // it holds the old certificate's private key: with the default
    // permissions every local user could read it
    out.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    const QByteArray data = zip.finish();
    if (out.write(data) != data.size() || !out.commit()) {
        result.error = tr("%1 could not be written: %2")
                           .arg(QDir::toNativeSeparators(backup_path), out.errorString());
        return result;
    }
    result.path = QDir::toNativeSeparators(backup_path);
    return result;
}

bool confirm_delete(QWidget* parent, const OldConfigSource& source)
{
    QMessageBox box(parent);
    box.setWindowTitle(tr("Delete old settings"));
    box.setIcon(QMessageBox::Warning);
    box.setText(tr("After the import, these %1 files and settings are deleted permanently:")
                    .arg(source.name));
    box.setInformativeText(old_locations(source.app).join(QStringLiteral("\n")) +
                           QStringLiteral("\n\n") +
                           tr("If %1 is still installed, it starts again with no settings, "
                              "a new certificate and no trusted computers. This can not be "
                              "undone, apart from restoring the backup that is made first. "
                              "Nothing is deleted if the import fails.")
                               .arg(source.name));
    auto* delete_button = box.addButton(tr("Import and delete"), QMessageBox::DestructiveRole);
    auto* back = box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(back);
    box.setEscapeButton(back);
    box.exec();
    return box.clickedButton() == delete_button;
}

} // namespace

QList<OldConfigSource> find_old_configs()
{
    QList<OldConfigSource> found;
    for (const auto& source : all_sources()) {
        if (!old_settings_of(source.app)->allKeys().isEmpty() ||
            !DataDirectories::old_profile(source.app).empty()) {
            found.append(source);
        }
    }
    return found;
}

OldConfigChoice ask_old_config_source(QWidget* parent, const QList<OldConfigSource>& sources,
                                      const QString& text)
{
    for (;;) {
        QMessageBox box(parent);
        box.setWindowTitle(tr("Import settings"));
        box.setIcon(QMessageBox::Question);
        box.setText(text);
        auto* delete_check = new QCheckBox(tr("Delete the old files and settings after importing them"));
        box.setCheckBox(delete_check);

        QMap<QAbstractButton*, OldConfigSource> source_buttons;
        for (const auto& source : sources) {
            auto* button = box.addButton(tr("Import from %1").arg(source.name),
                                         QMessageBox::AcceptRole);
            source_buttons.insert(button, source);
        }
        auto* skip = box.addButton(tr("Don't import"), QMessageBox::RejectRole);
        box.setDefaultButton(skip);
        box.setEscapeButton(skip);
        box.exec();

        if (!source_buttons.contains(box.clickedButton())) {
            return {};
        }
        const auto source = source_buttons.value(box.clickedButton());
        if (!delete_check->isChecked()) {
            return {source.name, false};
        }
        if (confirm_delete(parent, source)) {
            return {source.name, true};
        }
        // declined the warning: choose again
    }
}

void import_old_config(const QString& name, bool delete_old, QSettings& settings)
{
    for (const auto& source : all_sources()) {
        if (source.name != name) {
            continue;
        }

        // nothing is changed unless the old install was backed up first
        const BackupResult backup = backup_old_config(source);
        if (backup.path.isEmpty()) {
            QMessageBox::warning(nullptr, tr("Import settings"),
                                 tr("The %1 files and settings could not be backed up, so "
                                    "nothing was imported or deleted.").arg(name) +
                                 QStringLiteral("\n\n") + backup.error);
            return;
        }
        const QString& backup_path = backup.path;

        auto old_settings = old_settings_of(source.app);
        const auto keys = old_settings->allKeys();
        if (!keys.isEmpty()) {
            settings.clear();
            for (const auto& key : keys) {
                settings.setValue(key, old_settings->value(key));
            }
            settings.sync();
        }
        const bool settings_ok = settings.status() == QSettings::NoError;

        const bool has_ssl = !DataDirectories::old_profile(source.app).empty();
        const bool ssl_imported = has_ssl && DataDirectories::import_old_ssl(source.app);

        QStringList lines;
        lines << tr("A backup of the %1 files and settings was saved to:\n%2\n")
                     .arg(name, backup_path);
        if (!backup.skipped.isEmpty()) {
            lines << tr("These files could not be read, so they are not in the backup:") +
                     QStringLiteral("\n") + backup.skipped.join(QStringLiteral("\n")) +
                     QStringLiteral("\n");
        }
        if (keys.isEmpty()) {
            lines << tr("No %1 settings were found.").arg(name);
        } else if (settings_ok) {
            lines << tr("Imported the %1 settings.").arg(name);
        } else {
            lines << tr("The %1 settings could not be saved.").arg(name);
        }
        if (!has_ssl) {
            lines << tr("No %1 certificate or trusted computers were found.").arg(name);
        } else if (ssl_imported) {
            lines << tr("Imported the %1 certificate and trusted computers.").arg(name);
        } else {
            lines << tr("The %1 certificate and trusted computers could not be copied.").arg(name);
        }

        if (delete_old) {
            if (!settings_ok || (has_ssl && !ssl_imported)) {
                lines << tr("Nothing was deleted because the import was not complete.");
            } else if (!backup.skipped.isEmpty()) {
                lines << tr("Nothing was deleted because some files are not in the backup.");
            } else {
                old_settings->clear();
                old_settings->sync();
                const QString settings_file = old_settings->fileName();
                old_settings.reset();
                // file-based settings (Linux, macOS) leave an empty file behind
                if (QFileInfo(settings_file).isFile()) {
                    QFile::remove(settings_file);
                }
                if (DataDirectories::remove_old_profiles(source.app)) {
                    lines << tr("Deleted the old %1 files and settings.").arg(name);
                } else {
                    lines << tr("Some old %1 files could not be deleted.").arg(name);
                }
            }
        }

        QMessageBox::information(nullptr, tr("Import settings"), lines.join(QStringLiteral("\n")));
        return;
    }
}
