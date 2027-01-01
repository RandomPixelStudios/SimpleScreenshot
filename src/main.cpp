#include "app.h"
#include "settings.h"
#include "util.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QFileInfo>
#include <QLibraryInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QTimer>
#include <QTranslator>
#include <csignal>
#include <unistd.h>

int main(int argc, char **argv) {
    QApplication qt(argc, argv);
    QApplication::setApplicationName("simplescreenshot");
    QApplication::setApplicationDisplayName("SimpleScreenshot");
    QApplication::setApplicationVersion(SS_VERSION);
    QGuiApplication::setDesktopFileName(kAppId);
    QApplication::setQuitOnLastWindowClosed(false);

    QTranslator qtTexts; // standard buttons and file dialogs
    if (qtTexts.load(QLocale::system(), "qtbase", "_", QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        QApplication::installTranslator(&qtTexts);

    QCommandLineParser cli;
    cli.setApplicationDescription(L("Bildschirm aufnehmen, kommentieren und filmen", "Capture, annotate and record the screen"));
    cli.addHelpOption();
    cli.addVersionOption();
    const QCommandLineOption background("background", L("Ohne Fenster starten", "Start without a window"));
    cli.addOption(background);
    cli.addPositionalArgument("command", App::commands().join(" | "), "[command]");
    cli.addPositionalArgument("file", L("Bild für „edit“", "Image for “edit”"), "[file]");
    cli.process(qt);
    const QStringList args = cli.positionalArguments();
    const QString command = args.value(0, cli.isSet(background) ? QString() : QString("show"));
    if ((!command.isEmpty() && !App::commands().contains(command)) || (command == "edit" && args.size() < 2)) {
        fputs(qPrintable(cli.helpText()), stderr);
        return 2;
    }
    const QString file = args.size() > 1 ? QFileInfo(args[1]).absoluteFilePath() : QString();

    // A running instance takes over the command, which makes desktop shortcuts fast.
    const QString name = QString("simplescreenshot-%1").arg(getuid());
    {
        QLocalSocket s;
        s.connectToServer(name);
        if (s.waitForConnected(300)) {
            s.write((command + '\n' + file + '\n').toUtf8());
            s.waitForBytesWritten(1000);
            s.disconnectFromServer();
            return 0;
        }
    }
    if (command == "quit") return 0;
    QLocalServer::removeServer(name);
    QLocalServer server;
    server.setSocketOptions(QLocalServer::UserAccessOption);
    if (!server.listen(name)) qWarning("IPC: %s", qPrintable(server.errorString()));

    applyTheme(Settings::load().theme);
    QApplication::setWindowIcon(appIcon());
    App app;
    QObject::connect(&server, &QLocalServer::newConnection, &app, [&] {
        while (auto *s = server.nextPendingConnection()) {
            QObject::connect(s, &QLocalSocket::disconnected, &app, [&app, s] {
                const QStringList l = QString::fromUtf8(s->readAll()).split('\n');
                s->deleteLater();
                if (App::commands().contains(l.value(0))) app.command(l[0], l.value(1));
            });
        }
    });
    // Terminate cleanly on logout so that a running recording is finalised.
    static volatile std::sig_atomic_t quit = 0;
    for (int sig : {SIGINT, SIGTERM}) std::signal(sig, [](int) { quit = 1; });
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &qt, [] { if (quit) QApplication::quit(); });
    poll.start(500);

    if (!command.isEmpty()) QTimer::singleShot(0, &app, [&] { app.command(command, file); });
    return qt.exec();
}
