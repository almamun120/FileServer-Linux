#include <QApplication>
#include <QDir>
#include <QLockFile>
#include <QMessageBox>
#include <QStandardPaths>

#include "MainWindow.h"
#include "core/platform.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName("FileServer");
    QCoreApplication::setApplicationName("FileServer");
    QCoreApplication::setApplicationVersion(QStringLiteral(APP_VERSION));
    QGuiApplication::setDesktopFileName(QStringLiteral("file-server"));  // matches file-server.desktop (icon on Wayland)
    app.setQuitOnLastWindowClosed(false);  // the tray keeps the server alive

    fsrv::platformInit();

    // One instance per user: the lock lives in the user's runtime dir (/run/user/<uid>), or /tmp as a fallback.
    QString lockDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (lockDir.isEmpty() || !QDir(lockDir).exists()) lockDir = QDir::tempPath();
    QLockFile lock(QDir(lockDir).filePath(QStringLiteral("file-server-%1.lock").arg(qEnvironmentVariable("USER", QStringLiteral("user")))));
    if (!lock.tryLock(100)) {
        QMessageBox::information(nullptr, QObject::tr("File Server"), QObject::tr("File Server is already running (check the system tray)."));
        return 0;
    }

    const bool minimized = app.arguments().contains("--minimized");
    MainWindow w(minimized);
    return app.exec();
}
