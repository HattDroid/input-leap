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

#define TRAY_RETRY_COUNT 5
#define TRAY_RETRY_WAIT 2000

#include "QuantumvKVMApplication.h"
#include "MainWindow.h"
#include "AppConfig.h"
#include "SetupWizard.h"
#include "OldConfigImport.h"
#include "common/DataDirectories.h"

#include <QtCore>
#include <QtGui>
#include <QSettings>
#include <QMessageBox>
#include <QProcess>

#if defined(Q_OS_MAC)
#include <Carbon/Carbon.h>
#endif

#ifdef Q_OS_DARWIN
#include <cstdlib>
#endif

class QThreadImpl : public QThread
{
public:
	static void msleep(unsigned long msecs)
	{
		QThread::msleep(msecs);
	}
};

int waitForTray();

#if defined(Q_OS_MAC)
bool checkMacAssistiveDevices();
#endif

int main(int argc, char* argv[])
{
#if defined(Q_OS_DARWIN) && QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    /* Workaround for QTBUG-40332 - "High ping when QNetworkAccessManager is
       instantiated"; Qt 6 has no bearer polling */
    ::setenv ("QT_BEARER_POLL_TIMEOUT", "-1", 1);
#endif
    QCoreApplication::setOrganizationName("QuantumvKVM");
	QCoreApplication::setOrganizationDomain("github.com");
    QCoreApplication::setApplicationName("QuantumvKVM");

    QuantumvKVMApplication app(argc, argv);

#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    app.setDesktopFileName(QStringLiteral("io.github.hattdroid.qvkvm"));
#endif

#if (defined(WINAPI_XWINDOWS) || \
    (defined(HAVE_LIBPORTAL_INPUTCAPTURE) || \
    defined(HAVE_LIBPORTAL_SESSION_CONNECT_TO_EIS)))
    // (the platform is only known once the application object exists: read
    // before it, the name was empty and the notice never showed)
    const auto platformType = QGuiApplication::platformName();

    if (platformType == "xcb") {
        // We're running on X11, all good.
        // Continue running.
    } else if (platformType.startsWith(QLatin1String("wayland"))) {
        QMessageBox::information(nullptr, "Quantum vKVM",
                                 "You are using Wayland. Quantum vKVM supports Wayland via `libei` "
                                 "but not all desktop environment/window managers support our "
                                 "implementation at this time. Therefore, your mileage may vary.");
    }
#endif

#if defined(Q_OS_MAC)
	if (app.applicationDirPath().startsWith("/Volumes/")) {
        // macOS preferences track applications allowed assistive access by path
        // Unfortunately, there's no user-friendly way to allow assistive access
        // to applications that are not in default paths (/Applications),
        // especially if an identically named application already exists in
        // /Applications). Thus we require Quantum vKVM to reside in the /Applications
        // folder
        QMessageBox::information(nullptr, "Quantum vKVM",
                                 "Please drag Quantum vKVM to the Applications folder, "
                                 "and open it from there.");
		return 1;
	}

	if (!checkMacAssistiveDevices())
	{
		return 1;
	}
#endif

	int trayAvailable = waitForTray();

	QApplication::setQuitOnLastWindowClosed(false);

    int result = 0;
    bool restart = false;
    {
    // one settings file in the profile folder, next to the certificate and
    // fingerprints, on every platform (not the Windows registry)
    const QString profile_dir =
        QString::fromStdString(qvkvm::DataDirectories::profile().u8string());
    QDir().mkpath(profile_dir);
	QSettings settings(profile_dir + QStringLiteral("/QuantumvKVM.conf"), QSettings::IniFormat);
    // importing replaces the settings, so it runs before anything reads them
    const QString pending_import = settings.value(kPendingImportKey).toString();
    if (!pending_import.isEmpty()) {
        const bool delete_old = settings.value(kPendingImportDeleteKey, false).toBool();
        settings.remove(kPendingImportKey);
        settings.remove(kPendingImportDeleteKey);
        import_old_config(pending_import, delete_old, settings);
    } else if (settings.allKeys().empty()) {
        // first start: offer the settings of an InputLeap or Barrier install
        const auto sources = find_old_configs();
        if (!sources.isEmpty()) {
            const auto choice = ask_old_config_source(nullptr, sources,
                QCoreApplication::translate("OldConfigImport",
                    "Settings from an earlier program were found. Import its settings, "
                    "certificate and trusted computers?"));
            if (!choice.name.isEmpty()) {
                import_old_config(choice.name, choice.delete_old, settings);
            }
        }
    }

	AppConfig appConfig (&settings);

	if (appConfig.getAutoHide() && !trayAvailable)
	{
		// force auto hide to false - otherwise there is no way to get the GUI back
		fprintf(stdout, "System tray not available, force disabling auto hide!\n");
		appConfig.setAutoHide(false);
	}

	app.switchTranslator(appConfig.language());

	MainWindow mainWindow(settings, appConfig);
	SetupWizard setupWizard(mainWindow, true);

	if (appConfig.wizardShouldRun())
	{
		setupWizard.show();
	}
	else
	{
		mainWindow.open();
	}
    QObject::connect(&mainWindow, &MainWindow::requestLanguageChange, &app, &QuantumvKVMApplication::switchTranslator);
	result = app.exec();
    restart = mainWindow.restart_requested();
    }

    // started only now, after the settings were saved for the last time, so
    // the new instance runs the pending import on what this one left behind
    if (restart) {
        QProcess::startDetached(QCoreApplication::applicationFilePath(), QStringList());
    }
    return result;
}

int waitForTray()
{
	// on linux, the system tray may not be available immediately after logging in,
	// so keep retrying but give up after a short time.
	int trayAttempts = 0;
	while (true)
	{
		if (QSystemTrayIcon::isSystemTrayAvailable())
		{
			break;
		}

		if (++trayAttempts > TRAY_RETRY_COUNT)
		{
			fprintf(stdout, "System tray is unavailable.\n");
			return false;
		}

		QThreadImpl::msleep(TRAY_RETRY_WAIT);
	}
	return true;
}

#if defined(Q_OS_MAC)
bool checkMacAssistiveDevices()
{
#if __MAC_OS_X_VERSION_MIN_REQUIRED >= 1090 // mavericks

	// new in mavericks, applications are trusted individually
	// with use of the accessibility api. this call will show a
	// prompt which can show the security/privacy/accessibility
    // tab, with a list of allowed applications. Quantum vKVM should
	// show up there automatically, but will be unchecked.

	if (AXIsProcessTrusted()) {
		return true;
	}

	const void* keys[] = { kAXTrustedCheckOptionPrompt };
	const void* trueValue[] = { kCFBooleanTrue };
	CFDictionaryRef options = CFDictionaryCreate(nullptr, keys, trueValue, 1, nullptr, nullptr);

	bool result = AXIsProcessTrustedWithOptions(options);
	CFRelease(options);
	return result;

#else

	// now deprecated in mavericks.
	bool result = AXAPIEnabled();
	if (!result) {
		QMessageBox::information(
            nullptr, "Quantum vKVM",
			"Please enable access to assistive devices "
			"System Preferences -> Security & Privacy -> "
            "Privacy -> Accessibility, then re-open Quantum vKVM.");
	}
	return result;

#endif
}
#endif
