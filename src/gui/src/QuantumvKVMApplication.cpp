/*
 * Quantum vKVM -- mouse and keyboard sharing utility
 * Copyright (C) 2012-2016 Symless Ltd.
 * Copyright (C) 2008 Volker Lanz (vl@fidra.de)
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

#include "QuantumvKVMApplication.h"
#include "MainWindow.h"

#include <QtCore>
#include <QtGui>
#include <QSessionManager>

QuantumvKVMApplication* QuantumvKVMApplication::s_Instance = nullptr;

QuantumvKVMApplication::QuantumvKVMApplication(int& argc, char** argv) :
    QApplication(argc, argv)
{
    s_Instance = this;
#ifndef QT_NO_SESSIONMANAGER
    // commitData() was a virtual of Qt 4 that Qt 5 and 6 never call: the
    // settings weren't saved when the session ended with the GUI open
    connect(this, &QGuiApplication::commitDataRequest, this,
            [this](QSessionManager& manager) { commitData(manager); });
#endif
}

QuantumvKVMApplication::~QuantumvKVMApplication() = default;

void QuantumvKVMApplication::commitData(QSessionManager&)
{
    const auto all_topLevelWidgets = topLevelWidgets();
    for (QWidget* widget : all_topLevelWidgets) {
        MainWindow* mainWindow = qobject_cast<MainWindow*>(widget);
        if (mainWindow)
            mainWindow->saveSettings();
    }
}

QuantumvKVMApplication* QuantumvKVMApplication::getInstance()
{
    return s_Instance;
}

void QuantumvKVMApplication::switchTranslator(QString lang)
{
    if (translator_) {
        removeTranslator(translator_.get());
        translator_.reset();
    }

    // load by name, which decompresses: QResource::data() gives the stored
    // bytes, compressed whenever rcc chose to compress the file, and those
    // failed to load, leaving the GUI untranslated
    translator_ = std::make_unique<QTranslator>();
    std::ignore = translator_->load(":/res/lang/gui_" + lang + ".qm");
    installTranslator(translator_.get());
}
