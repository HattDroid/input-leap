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

#pragma once

#include "common/DataDirectories.h"

#include <QList>
#include <QString>

class QSettings;
class QWidget;

// Importing the settings, certificate and trusted fingerprints of an
// InputLeap or Barrier install. The import replaces the current ones, so it
// only runs at startup, before anything has read or written the settings.

struct OldConfigSource {
    qvkvm::DataDirectories::OldApp app;
    QString name;
};

struct OldConfigChoice {
    QString name;               // empty if the user declined
    bool delete_old = false;    // delete the old files after importing them
};

// settings keys holding an import to run at the next start
inline constexpr char kPendingImportKey[] = "pendingImportFrom";
inline constexpr char kPendingImportDeleteKey[] = "pendingImportDelete";

// InputLeap and Barrier installs found on this computer
QList<OldConfigSource> find_old_configs();

// lets the user pick one of sources and whether to delete it afterwards; a
// deletion is only returned after the user confirmed a warning listing what
// will be deleted
OldConfigChoice ask_old_config_source(QWidget* parent, const QList<OldConfigSource>& sources,
                                      const QString& text);

// replaces settings, certificate and trusted fingerprints with those of the
// named install, deletes the old ones if asked and everything was imported,
// and tells the user what was done
void import_old_config(const QString& name, bool delete_old, QSettings& settings);
