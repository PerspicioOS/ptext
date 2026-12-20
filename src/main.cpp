// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include <QCommandLineParser>
#include <QDateTime>
#include <QTimer>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTextStream>
#include <QUrl>

#include <QSocketNotifier>

#include <csignal>
#include <sys/socket.h>
#include <unistd.h>

#include "app/application.h"
#include "app/document.h"
#include "app/documentmanager.h"
#include "app/recoverymanager.h"
#include "app/settings.h"
#include "app/singleinstance.h"
#include "ui/iconprovider.h"

namespace {

// SIGTERM (desligar o computador, encerrar a sessão) e SIGHUP: o tratador só escreve num
// soquete; o resto acontece no laço de eventos, onde é seguro (cópia de recuperação e saída).
int g_signalFd[2] = {-1, -1};
void onTerminationSignal(int)
{
    const char c = 1;
    [[maybe_unused]] const ssize_t n = ::write(g_signalFd[0], &c, 1);
}

struct LaunchOptions {
    QStringList files;          // caminhos absolutos
    QString encoding;
    bool newInstance = false;
    bool wait = false;
};

// Argumentos são só dados: viram caminhos absolutos (relativos à pasta atual). Nada passa por
// um shell; nomes com espaços, aspas, "$(…)" ou acentos chegam exatamente como digitados.
QString resolvePath(const QString &arg)
{
    QString path = arg;
    if (path.startsWith(QLatin1String("file:")))
        path = QUrl(arg).toLocalFile();
    if (path == QLatin1String("~"))
        path = QDir::homePath();
    else if (path.startsWith(QLatin1String("~/")))
        path = QDir::homePath() + path.mid(1);
    return QDir::cleanPath(QFileInfo(QDir::current(), path).absoluteFilePath());
}

}   // namespace

int main(int argc, char *argv[])
{
    // 1) Linha de comando, sem interface: "textus --help" e "textus --version" funcionam sem tela
    LaunchOptions launch;
    {
        QCoreApplication core(argc, argv);
        core.setApplicationName(QStringLiteral("Textus"));
        core.setApplicationVersion(QStringLiteral(TEXTUS_VERSION));

        QCommandLineParser parser;
        parser.setApplicationDescription(QStringLiteral(
            "Textus - editor de texto do Perspicio OS\n\n"
            "Exemplos:\n"
            "  textus\n"
            "  textus documento.txt\n"
            "  textus arquivo1.txt arquivo2.json\n"
            "  textus --encoding windows-1252 antigo.txt\n"
            "  EDITOR=\"textus --wait\" git commit"));
        const QCommandLineOption helpOption = parser.addHelpOption();
        const QCommandLineOption versionOption = parser.addVersionOption();
        const QCommandLineOption encodingOption({QStringLiteral("e"), QStringLiteral("encoding")},
            QStringLiteral("Abre os arquivos com esta codificação (ex.: UTF-8, ISO-8859-1, windows-1252)."),
            QStringLiteral("codificação"));
        const QCommandLineOption newInstanceOption({QStringLiteral("n"), QStringLiteral("new-instance")},
            QStringLiteral("Abre uma janela separada, mesmo com o Textus já aberto."));
        const QCommandLineOption waitOption({QStringLiteral("w"), QStringLiteral("wait")},
            QStringLiteral("Só termina quando os arquivos forem fechados (para git, crontab -e, sudoedit…)."));
        const QCommandLineOption rootOption(QStringLiteral("allow-root"),
            QStringLiteral("Permite abrir o Textus como administrador (root). Não recomendado."));
        parser.addOption(encodingOption);
        parser.addOption(newInstanceOption);
        parser.addOption(waitOption);
        parser.addOption(rootOption);
        parser.addPositionalArgument(QStringLiteral("arquivos"), QStringLiteral("Arquivos para abrir."),
                                     QStringLiteral("[arquivos…]"));

        if (!parser.parse(core.arguments())) {
            QTextStream(stderr) << parser.errorText() << "\n" << "Use textus --help para ver as opções.\n";
            return 2;
        }
        if (parser.isSet(helpOption))
            parser.showHelp(0);
        if (parser.isSet(versionOption))
            parser.showVersion();

        if (::geteuid() == 0 && !parser.isSet(rootOption)) {
            QTextStream(stderr) << "O Textus não deve ser aberto como administrador (root).\n"
                                   "Para editar um arquivo do sistema com segurança, use:\n"
                                   "    SUDO_EDITOR=\"textus --wait\" sudoedit /caminho/do/arquivo\n";
            return 1;
        }
        const QStringList pos = parser.positionalArguments();
        for (const QString &a : pos) {
            const QString p = resolvePath(a);
            if (QFileInfo(p).isDir()) {
                QTextStream(stderr) << "textus: «" << a << "» é uma pasta, não um arquivo.\n";
                continue;
            }
            launch.files << p;
        }
        launch.encoding = parser.value(encodingOption);
        launch.newInstance = parser.isSet(newInstanceOption);
        launch.wait = parser.isSet(waitOption);

        // Já existe um Textus aberto? Entrega os arquivos para ele.
        if (!launch.newInstance && launch.encoding.isEmpty()
            && SingleInstance::sendToRunning(launch.files, launch.wait))
            return 0;
    }

    // 2) Interface
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Textus"));
    app.setOrganizationName(QStringLiteral("Perspicio"));
    app.setApplicationDisplayName(QStringLiteral("Textus"));
    app.setApplicationVersion(QStringLiteral(TEXTUS_VERSION));
    QGuiApplication::setDesktopFileName(QStringLiteral("textus"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("textus"), QIcon(QStringLiteral(":/textus/icons/textus.svg"))));

    // Estilo "Basic": o mais leve, e deixa o visual todo por conta do Perspicio UI
    QQuickStyle::setStyle(QStringLiteral("Basic"));
    if (QIcon::themeName().isEmpty())
        QIcon::setThemeName(QStringLiteral("breeze"));
    QIcon::setFallbackThemeName(QStringLiteral("hicolor"));

    Settings settings;
    TextusApp textusApp(nullptr);
    DocumentManager documents(nullptr);
    RecoveryManager recovery(nullptr);

    SingleInstance instance;
    if (!launch.newInstance)
        instance.listen();
    QObject::connect(&instance, &SingleInstance::filesRequested, &app,
                     [&](const QStringList &files, bool wait, QLocalSocket *socket) {
        QList<Document *> opened;
        for (const QString &f : files)
            if (Document *d = documents.openFile(f))
                opened << d;
        textusApp.raiseMainWindow();
        if (wait && socket) {
            QPointer<QLocalSocket> s(socket);
            documents.watchForClose(opened, [s] {
                if (s) {
                    s->write("closed\n");
                    s->flush();
                    s->disconnectFromServer();
                }
            });
        }
    });

    recovery.start();

    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, g_signalFd) == 0) {
        auto *notifier = new QSocketNotifier(g_signalFd[1], QSocketNotifier::Read, &app);
        QObject::connect(notifier, &QSocketNotifier::activated, &app, [&] {
            char c;
            [[maybe_unused]] const ssize_t n = ::read(g_signalFd[1], &c, 1);
            recovery.emergencySnapshot();
            QCoreApplication::exit(0);
        });
        struct sigaction sa = {};
        sa.sa_handler = onTerminationSignal;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = SA_RESTART;
        ::sigaction(SIGTERM, &sa, nullptr);
        ::sigaction(SIGHUP, &sa, nullptr);
    }

    // Documentos iniciais: os da linha de comando, a sessão anterior, ou um documento vazio
    for (const QString &f : std::as_const(launch.files))
        documents.openFile(f, launch.encoding);
    if (launch.files.isEmpty() && settings.restoreSession())
        documents.restoreSession();
    if (documents.count() == 0)
        documents.newDocument();

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("icon"), new IconProvider);
    textusApp.setEngine(&engine);
    engine.loadFromModule("Textus", "Main");
    if (engine.rootObjects().isEmpty())
        return 1;
    textusApp.setMainWindow(qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()));

    // Medição de desempenho (docs/DESEMPENHO.md): TEXTUS_BENCH_PROBE=frame imprime o tempo até o
    // primeiro quadro; =loaded, até o documento atual terminar de abrir e ser desenhado. Depois sai.
    const QByteArray probe = qgetenv("TEXTUS_BENCH_PROBE");
    if (!probe.isEmpty()) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        auto report = [window] {
            QObject::connect(window, &QQuickWindow::frameSwapped, window, [] {
                QTextStream(stdout) << "PROBE " << QDateTime::currentMSecsSinceEpoch() << Qt::endl;
                QTimer::singleShot(qEnvironmentVariableIntValue("TEXTUS_BENCH_LINGER"), qApp, &QCoreApplication::quit);
            }, Qt::SingleShotConnection);
            window->update();
        };
        Document *cur = documents.current();
        if (probe == "loaded" && cur && cur->state() == QLatin1String("loading"))
            QObject::connect(cur, &Document::stateChanged, window, report, Qt::SingleShotConnection);
        else
            report();
    }

    QObject::connect(&app, &QCoreApplication::aboutToQuit, [&] {
        documents.saveSession();
        recovery.shutdown();
    });
    return app.exec();
}
