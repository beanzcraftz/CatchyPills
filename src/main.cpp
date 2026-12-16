#include "app/Application.hpp"

#include <QApplication>
#include <QLocalSocket>

int main(int argc, char *argv[])
{
    // QApplication (QtWidgets) is required for native QSystemTrayIcon / KStatusNotifierItem.
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    app.setApplicationName(QStringLiteral("catchypills"));
    app.setApplicationDisplayName(QStringLiteral("CatchyPills"));
    app.setOrganizationName(QStringLiteral("BeanzCraftz"));
    app.setOrganizationDomain(QStringLiteral("beanzcraftz.io"));
    // Must match the installed .desktop filename for KWin ScreenShot2 authorization.
    app.setDesktopFileName(QStringLiteral("io.beanzcraftz.CatchyPills"));

    // Enforce single running instance: if already running, ask it to show and exit.
    const QString user = qEnvironmentVariable("USER", QStringLiteral("default"));
    const QString ipcServerName = QStringLiteral("catchypills-ipc-%1").arg(user);
    {
        QLocalSocket probe;
        probe.connectToServer(ipcServerName);
        if (probe.waitForConnected(250)) {
            probe.write("SHOW\n");
            probe.waitForBytesWritten(250);
            probe.disconnectFromServer();
            return 0;
        }
    }

    catchypills::app::Application controller;
    if (!controller.initialize(ipcServerName)) {
        return -1;
    }

    return app.exec();
}
