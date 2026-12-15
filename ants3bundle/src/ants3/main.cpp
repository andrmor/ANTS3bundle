#include "adispatcherinterface.h"
#include "a3global.h"
#include "aconfig.h"
#include "ageometryhub.h"
#include "amaterialhub.h"
#include "ascripthub.h"
#include "ajscriptmanager.h"
#include "ascriptinterface.h"
#include "ascriptobjstore.h"
#include "amainwindow.h"
#include "afiletools.h"
#include "ascripthub.h"
#include "ajscriptmanager.h"
#include "awebsocketserver.h"
#include <csignal>
#ifdef ANTS3_PYTHON
#include "apythonscriptmanager.h"
#endif

#include <QApplication>
#include <QDebug>
#include <QLocale>
#include <QTimer>
#include <QObject>
#include <QCommandLineParser>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QThread>
#include <QHostAddress>
#include <QTimer>
#include <QShortcut>
#include <QKeySequence>
#include <QTextStream>

#include <memory>
#include <signal.h>
#include <cstdio>

#include "TApplication.h"
#include "TH1.h"
#include "TEnv.h"
#include "TROOT.h"

Q_DECLARE_METATYPE(TObject*)

void signal_handler(int)
{
    QCoreApplication::exit();
}

int main(int argc, char *argv[])
{
    qDebug() << "Starting ANTS3";
    qDebug() << "Init ROOT application (it can take a while)";
    // need to start Root application before QtApplication
    int rootargc = 1;
    char* rootargv[] = {(char*)"dummy"};
    TApplication RootApp("MyROOT", &rootargc, rootargv);
    TH1::AddDirectory(false);  //a histograms objects will not be automatically created in root directory (TDirectory); special case is in TreeView

    // fix for black screen when geometry is rebuilt from script:
    // gPad is null in the script thread, so ROOT uses the setting below; system.rootrc sets it to "web", which cannot draw on TCanvas
    gEnv->SetValue("GeomPainter.Name", "root");
    // Makes the GUI thread the "main" one for ROOT (otherwise it can be the script worker)
    // Do not keep this line without the one above: gPad is then always null in the script thread
    ROOT::EnableThreadSafety();
        // current root code on the moment of writing:
        // -->if (gPad) kind = gPad->IsWeb() ? "web" : "root";       // match the current canvas
        // -->else      kind = gEnv->GetValue("GeomPainter.Name", ""); // no canvas: use the setting

    qDebug() << "Init Qt application";
    std::unique_ptr<QCoreApplication> app;
    bool guiMode = ( argc == 1 || (argc == 2 && QString(argv[1]).startsWith("-qml")) ); // -qml is obsolete with new Qt versions?
    if (guiMode)
    {
        QApplication * qa = new QApplication(argc, argv);
        app.reset(qa);
    }
    else app.reset(new QCoreApplication(argc, argv));

    QCommandLineParser parser;
    parser.setApplicationDescription("\nANTS3\nTo run in the GUI mode, do not add any arguments");
    parser.addHelpOption();
    parser.addPositionalArgument("scriptFile", "File with the script to run");
    parser.addPositionalArgument("ip",         "Web socket server IP");
    parser.addPositionalArgument("port",       "Web socket server port");

    QCommandLineOption serverOption({"s", "server"}, "Run ANTS3 in WebSocket server mode");
    parser.addOption(serverOption);

    QCommandLineOption javascriptOption(QStringList() << "j" << "javascript", "Run javascript from <scriptFile>", "scriptFile");
    parser.addOption(javascriptOption);

    QCommandLineOption pythonOption({"y", "python"}, "Run python script from <scriptFile>", "scriptFile");
    parser.addOption(pythonOption);

    QCommandLineOption ipOption(QStringList() << "i" << "ip",       "Set serverj  IP.",               "ip");
    parser.addOption(ipOption);

    QCommandLineOption portOption(QStringList() << "p" << "port",   "Set server port.",             "port");
    parser.addOption(portOption);

    parser.process(*app);

    qRegisterMetaType<AScriptInterface*>();
    qRegisterMetaType<TObject*>();

    QLocale::setDefault(QLocale("en_US"));

    qDebug() << "Loading global settings";
    A3Global & GlobSet = A3Global::getInstance();
    GlobSet.init();

    qDebug() << "Starting dispatcher process";
    ADispatcherInterface & Dispatcher = ADispatcherInterface::getInstance();
    QObject::connect(&(*app), &QCoreApplication::aboutToQuit, &Dispatcher, &ADispatcherInterface::aboutToQuit);

    qDebug() << "Initializing hubs";
    AScriptHub::getInstance();
    AMaterialHub::getInstance().addNewMaterial("Vacuum");

    AGeometryHub::getInstance().populateGeoManager();

    AConfig::getInstance().updateJSONfromConfig(); // should be the last line in initialization !!!

    // --- init phase completed ---

    if (guiMode)
    {
        QCoreApplication::setOrganizationName("ants3");
        QCoreApplication::setApplicationName("winpos");

        AMainWindow * w = new AMainWindow();
        w->show();
        app->exec();
        delete w;

        GlobSet.saveConfig();
    }
    else
    {
        // Redirect script output to stdout in direct command-line mode.
        if (parser.isSet(javascriptOption) || parser.isSet(pythonOption))
        {
            AScriptHub & sh = AScriptHub::getInstance();

            auto writeLine = [](const QString & txt)
            {
                QTextStream out(stdout);
                out << txt << '\n';
                out.flush();
            };

            auto writeBuffer = [writeLine](const std::vector<std::pair<bool, QString>> & buffer)
            {
                for (const auto & entry : buffer)
                    writeLine(entry.second);
            };

            QObject::connect(&sh, &AScriptHub::outputText_JS, app.get(), writeLine);
            QObject::connect(&sh, &AScriptHub::outputText_P,  app.get(), writeLine);

            QObject::connect(&sh, &AScriptHub::outputHtml_JS, app.get(), writeLine);
            QObject::connect(&sh, &AScriptHub::outputHtml_P,  app.get(), writeLine);

            QObject::connect(&sh, &AScriptHub::outputFromBuffer_JS, app.get(), writeBuffer);
            QObject::connect(&sh, &AScriptHub::outputFromBuffer_P,  app.get(), writeBuffer);
        }

        AScriptHub::getInstance().finalizeInit();

        if ( parser.isSet(javascriptOption) )
        {
            QString fileName = parser.value(javascriptOption);
            QString err = AScriptHub::getInstance().evaluateScriptAndWaitToFinish(fileName, EScriptLanguage::JavaScript);
            /*
            if (!err.isEmpty())
            {
                qDebug() << "";
                qDebug() << "Script reports an error:";
                qDebug() << err;
                qDebug() << "";
            }
            else qDebug() << QString("Finished at %1").arg(QTime::currentTime().toString());
            */
            if (AScriptHub::getInstance().isAborted(EScriptLanguage::JavaScript))
            {
                // Abort reason has already been reported by AScriptHub::abort().
            }
            else if (!err.isEmpty())
            {
                qDebug() << "";
                qDebug() << "Script reports an error:";
                qDebug() << err;
                qDebug() << "";
            }
            else
                qDebug() << QString("Finished at %1").arg(QTime::currentTime().toString());
        }
        else if ( parser.isSet(pythonOption) )
        {
            QString fileName = parser.value(pythonOption);
            QString err = AScriptHub::getInstance().evaluateScriptAndWaitToFinish(fileName, EScriptLanguage::Python);
            /*
            if (!err.isEmpty())
            {
                qDebug() << "";
                qDebug() << "Script reports an error:";
                qDebug() << err;
                qDebug() << "";
            }
            else qDebug() << QString("Finished at %1").arg(QTime::currentTime().toString());
            */
            if (AScriptHub::getInstance().isAborted(EScriptLanguage::Python))
            {
                // Abort reason has already been reported by AScriptHub::abort().
            }
            else if (!err.isEmpty())
            {
                qDebug() << "";
                qDebug() << "Script reports an error:";
                qDebug() << err;
                qDebug() << "";
            }
            else
                qDebug() << QString("Finished at %1").arg(QTime::currentTime().toString());
        }
        else if ( parser.isSet(serverOption) )
        {
            QHostAddress ip = QHostAddress::Null;
            if (parser.isSet(ipOption))
            {
                QString ips = parser.value(ipOption);
                ip = QHostAddress(ips);
            }
            if (ip.isNull())
            {
                qCritical("IP is not provided, exiting!");
                exit(103);
            }
            quint16 Port = parser.value(portOption).toUShort();
            qDebug() << "Starting server. IP =" << ip.toString() << "port =" << Port;
            AWebSocketServer & WebServer = AWebSocketServer::getInstance();
            WebServer.stopListen();
            WebServer.startListen(QHostAddress(ip.toString()), Port);
            qDebug() << "To connect, use "<< WebServer.getUrl();
            std::signal(SIGINT, signal_handler); // to catch Ctrl-C
            app->exec();
            qDebug() << QString("Finished at %1").arg(QTime::currentTime().toString());
        }
        else
        {
            qDebug() << "Unknown ANTS3 mode! Try ants3 -h";
            // need to start app to properly finish destruction of worker threads
            QTimer::singleShot(50, [](){QCoreApplication::exit();});
            app->exec();
        }
    }

    //qDebug() << "About to quit...";
    AScriptObjStore::getInstance().Trees.clear(); // crash if clear is in the destr
    AGeometryHub::getInstance().aboutToQuit();
    AScriptHub::getInstance().aboutToQuit();
    app->processEvents();
    QThread::usleep(100);

    return 0;
}
