// BArch Files: the file manager, the same on Linux and Windows (qml/files). What it does to files is in Ops (ops.h), over the
// copy engine (engine/operation.h) and the trash (trash.h).
//
//   barch-files [folder or file] [--grab file.png] [--size 1400x860] [--mouse "300,60! 200,400"] [--show grid|two|look|commands]
//   barch-files --on|--off Windows: folders and Win+E open here, or in Explorer again (folders_win.h)
//   barch-files --pick     another program's file dialog: pick.h
#include "appwindow.h"
#include "folders_win.h"
#include "pick.h"
#include "thumbs.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QUrl>

int main(int argc, char *argv[]) {
#ifdef Q_OS_WIN
    if (argc == 2 && (qstrcmp(argv[1], "--on") == 0 || qstrcmp(argv[1], "--off") == 0)) return files::foldersHere(qstrcmp(argv[1], "--on") == 0);
#endif
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName("BArch Files");
    QGuiApplication::setApplicationVersion("0.1.0");
    QGuiApplication::setDesktopFileName("barch-files");
#ifdef Q_OS_WIN
    QGuiApplication::setWindowIcon(QIcon(":/icons/barch-files.ico"));
#endif

    appwindow::prepare();
    if (appwindow::findRepo().isEmpty()) qWarning("the repo was not found above this program");

    QCommandLineParser args;
    args.addHelpOption();
    args.addVersionOption();
    args.addPositionalArgument("where", "The folder to open, or a file to show in its folder.", "[where]");
    args.addOption({"grab", "Draw the window, save it as a picture and quit.", "file"});
    args.addOption({"size", "The window's size, such as 1400x860.", "size"});
    args.addOption({"mouse", "Where the pointer is in the picture: places in turn, with ! to click, such as \"300,60! 200,400\".", "places"});
    args.addOption({"show", "What the picture shows: grid, two, look or commands.", "what"});
    args.addOption({"inside", "Go into the archive, instead of showing it in its folder."});
    args.addOption({"pick", "Be the file dialog of another program: asked on the standard input, answered on the output."});
    args.process(app);
    const bool pick = args.isSet("pick");
    if (pick) {
        QFile in;
        if (!in.open(stdin, QIODevice::ReadOnly) || !files::Pick::read(in.readAll())) return 1;
        QGuiApplication::setDesktopFileName("barch-files-picker");          // its own rules and size
    }
    QString where = args.positionalArguments().value(0);
    if (where.startsWith("file://")) where = QUrl(where).toLocalFile();
    if (!where.isEmpty()) where = QDir::cleanPath(QFileInfo(where).absoluteFilePath());          // the open window is in another folder
    if (args.isSet("inside") && !where.isEmpty()) where += '/';
    if (pick) where = files::Pick::asked()["folder"].toString();
    else if (!args.isSet("grab") && appwindow::handOver("barch-files", where)) return 0;

    files::Thumbs::clean();
    QQmlApplicationEngine engine;
    engine.addImageProvider("thumb", new files::Thumbs);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.setInitialProperties({{"where", where}, {"demo", args.value("show")}, {"keep", !args.isSet("grab") && !pick}});
    engine.loadFromModule("BArch.Files", "Main");
    auto *win = engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (!win) return 1;
    const QStringList size = args.value("size").split('x');
    if (size.size() == 2) win->resize(size[0].toInt(), size[1].toInt());
    if (!pick || args.isSet("grab")) appwindow::show(win, "barch-files", args.value("grab"), args.value("mouse"));
    return QGuiApplication::exec();
}
