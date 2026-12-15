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
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QStringList>

#include <memory>

using qvkvm::DataDirectories;

const char kPendingImportKey[] = "pendingImportFrom";
const char kPendingImportDeleteKey[] = "pendingImportDelete";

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
                              "undone. Nothing is deleted if the import fails.")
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
