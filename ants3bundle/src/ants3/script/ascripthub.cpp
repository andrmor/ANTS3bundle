#include "ascripthub.h"
#include "ajscriptmanager.h"
#include "adispatcherinterface.h"

#ifdef ANTS3_PYTHON
    #include "apythonscriptmanager.h"
    #include "aminipython_si.h"
#endif

#ifdef WEBSOCKETS
    #include "awebsocket_si.h"
    #include "awebserver_si.h"
#endif

// SI
#include "ademo_si.h"
#include "acore_si.h"
#include "amath_si.h"
#include "agraph_si.h"
#include "ahist_si.h"
#include "afarm_si.h"
#include "aconfig_si.h"
#include "aconfig.h"
#include "aphotonsim_si.h"
#include "atrackrec_si.h"
#include "apartanalysis_si.h"
#include "aminijs_si.h"
#include "atree_si.h"
#include "ageo_si.h"
#include "asensor_si.h"
#include "aparticlesim_si.h"
#include "arootstyle_si.h"
#include "apet_si.h"

#ifdef USE_MERCURY
#include "amercury_si.h"
#include "alightresponse_si.h"
#endif

#include <QMutexLocker>
#include <QDebug>

#include "TGeoManager.h"
#include "TVirtualGeoTrack.h"
#include "TGeoTrack.h"

AScriptHub & AScriptHub::getInstance()
{
    static AScriptHub instance;
    return instance;
}

#include <QTimer>
/*
void AScriptHub::abort(const QString & message, EScriptLanguage lang)
{
    AScriptHub & hub = getInstance();
#ifdef ANTS3_PYTHON
    if (lang == EScriptLanguage::Python)     hub.PythonM->abort();
#endif
    if (lang == EScriptLanguage::JavaScript) hub.JavaScriptM->abort();

    ADispatcherInterface::getInstance().abortTask();

    QString str = "<span style='color:red;'>Aborted: " + message.toHtmlEscaped() + "</span>";
#ifdef ANTS3_PYTHON
    if (lang == EScriptLanguage::Python)     QTimer::singleShot(2, [str](){ emit AScriptHub::getInstance().outputHtml_P(str); } );
#endif
    if (lang == EScriptLanguage::JavaScript) QTimer::singleShot(2, [str](){ emit AScriptHub::getInstance().outputHtml_JS(str); } );
}
*/
#include <QCoreApplication>
#ifdef GUI
#include <QApplication>
#endif
void AScriptHub::abort(const QString & message, EScriptLanguage lang)
{
    AScriptHub & hub = getInstance();

#ifdef ANTS3_PYTHON
    if (lang == EScriptLanguage::Python)     hub.PythonM->abort();
#endif
    if (lang == EScriptLanguage::JavaScript) hub.JavaScriptM->abort();

    ADispatcherInterface::getInstance().abortTask();

    const bool guiMode = (qobject_cast<QApplication*>(QCoreApplication::instance()) != nullptr);

    const QString plainText = "Aborted: " + message;
    const QString htmlText = "<span style='color:red;'>" + plainText.toHtmlEscaped() + "</span>";
    // Queue the original error before the worker reports completion and recovery starts.
    if (AConfig::getConstInstance().isScriptRestorePending())
    {
        if (guiMode) hub.outputHtml(htmlText, lang);
        else         hub.outputText(plainText, lang);
        return;
    }

    QTimer::singleShot(2, [plainText, htmlText, guiMode, lang]()
                       {
                           AScriptHub & hub = AScriptHub::getInstance();
                           if (guiMode) hub.outputHtml(htmlText, lang);
                           else         hub.outputText(plainText, lang);
                       });
}

bool AScriptHub::isAborted(EScriptLanguage lang)
{
    AScriptHub & hub = getInstance();

#ifdef ANTS3_PYTHON
    if (lang == EScriptLanguage::Python)     return hub.PythonM->isAborted();
#endif
    if (lang == EScriptLanguage::JavaScript) return hub.JavaScriptM->isAborted();

    return false;
}

#include "ageowin_si.h"
void AScriptHub::addCommonInterface(AScriptInterface * interface, QString name)
{
    JavaScriptM->registerInterface(interface, name);

    AGeoWin_SI * geoWin = dynamic_cast<AGeoWin_SI*>(interface);
    if (geoWin) geoWinInterfaces.push_back(geoWin);

#ifdef ANTS3_PYTHON
    AScriptInterface * twin = interface->cloneBase();
    PythonM->registerInterface(twin, name);

    if (geoWin) geoWinInterfaces.push_back(dynamic_cast<AGeoWin_SI*>(twin));
#endif
}

void AScriptHub::updateGeoWin(AGeometryWindow * GeoWin)
{
    for (AGeoWin_SI * inter : geoWinInterfaces) inter->updateGeoWin(GeoWin);
}

#include "agui_si.h"
#include "aguifromscrwin.h"
void AScriptHub::addGuiScriptUnit(AGuiFromScrWin * win)
{
    JavaScriptM->registerInterface(new AGui_JS_SI(win), "gui");
#ifdef ANTS3_PYTHON
    PythonM->registerInterface(new AGui_Py_SI(win), "gui");
#endif
}

void AScriptHub::finalizeInit()
{
#ifdef ANTS3_PYTHON
    PythonM->finalizeInit();
#endif
}

void AScriptHub::outputText(const QString & text, EScriptLanguage lang)
{
    if (lang == EScriptLanguage::JavaScript) emit outputText_JS(text);
    else                                     emit outputText_P(text);
}

void AScriptHub::outputHtml(const QString &text, EScriptLanguage lang)
{
    if (lang == EScriptLanguage::JavaScript) emit outputHtml_JS(text);
    else                                     emit outputHtml_P(text);
}

void AScriptHub::outputFromBuffer(const std::vector<std::pair<bool, QString>> & buffer, EScriptLanguage lang)
{
    if (lang == EScriptLanguage::JavaScript) emit outputFromBuffer_JS(buffer);
    else                                     emit outputFromBuffer_P(buffer);
}

void AScriptHub::clearOutput(EScriptLanguage lang)
{
    if (lang == EScriptLanguage::JavaScript) emit clearOutput_JS();
    else                                     emit clearOutput_P();
}

#include <QCoreApplication>
void AScriptHub::processEvents(EScriptLanguage lang)
{
    qApp->processEvents();
#ifdef ANTS3_PYTHON
    if (lang == EScriptLanguage::Python)
        PythonM->checkSignals();
#endif
}

void AScriptHub::reportProgress(int percents, EScriptLanguage lang)
{
    if (lang == EScriptLanguage::JavaScript) emit reportProgress_JS(percents);
    else                                     emit reportProgress_P(percents);
    processEvents(lang);
}

void AScriptHub::prepareToWait()
{
    WaitingForTaskCompleted = true;
}

#include <QThread>
void AScriptHub::waitForGuiCallFinished(EScriptLanguage lang)
{
    while (WaitingForTaskCompleted && !isAborted(lang))
    {
        processEvents(lang);
        QThread::usleep(100);
    }
}

QString AScriptHub::getPythonVersion()
{
#ifdef ANTS3_PYTHON
    return getPythonManager().getVersion();
#else
    return "Not available";
#endif
}

#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QThread>
#include "afiletools.h"
QString AScriptHub::evaluateScriptAndWaitToFinish(const QString & fileName, EScriptLanguage lang)
{
    if (!QFile(fileName).exists()) return "Script file not found: " + fileName;

    QString script;
    bool ok = ftools::loadTextFromFile(script, fileName);
    if (!ok) return "Failed to read script from file " + fileName;

    QString path = QFileInfo(fileName).absolutePath();
    QDir::setCurrent(path);

    if (lang == EScriptLanguage::JavaScript)
    {
        const QString err = JavaScriptM->evaluate(script);
        if (!err.isEmpty()) return err;

        while (!JavaScriptM->isEvalFinished())
        {
            QThread::msleep(100);
            QCoreApplication::processEvents();
        }
        if (JavaScriptM->isError()) return JavaScriptM->getErrorDescription() + " in line " + QString::number(JavaScriptM->getErrorLineNumber());
        return "";
    }

#ifdef ANTS3_PYTHON
    const QString err = PythonM->evaluate(script);
    if (!err.isEmpty()) return err;

    while (!PythonM->isEvalFinished())
    {
        QThread::msleep(100);
        QCoreApplication::processEvents();
    }
    if (PythonM->isError()) return PythonM->getErrorDescription();
    return "";
#else
    return "Ants3 was compiled without Python interface";
#endif
}

void AScriptHub::aboutToQuit()
{
    if (JavaScriptM->isRunning()) JavaScriptM->abort();
    emit JavaScriptM->doExit();

#ifdef ANTS3_PYTHON
    if (PythonM->isRunning()) PythonM->abort();
    emit PythonM->doExit();
#endif
}

void AScriptHub::markJsonModified()
{
    if (ConfigSyncState == EConfigSyncState::HubsModified)
    {
        qCritical("Cannot mark JSON modified: pending hub changes");
        return;
    }

    ConfigSyncState = EConfigSyncState::JsonModified;
}

void AScriptHub::markHubsModified()
{
    if (ConfigSyncState == EConfigSyncState::JsonModified)
    {
        qCritical("Cannot mark hubs modified: pending JSON changes");
        return;
    }

    ConfigSyncState = EConfigSyncState::HubsModified;
}

void AScriptHub::markConfigSynchronized()
{
    ConfigSyncState = EConfigSyncState::Synchronized;
}

bool AScriptHub::abortIfJsonNotApplied(EScriptLanguage lang)
{
    if (ConfigSyncState != EConfigSyncState::JsonModified)
        return false;

    abort("Configuration JSON has been modified, but config.updateConfig() has not been called.", lang);
    return true;
}

void AScriptHub::syncJsonFromHubs()
{
    if (ConfigSyncState != EConfigSyncState::HubsModified)
        return;

    AConfig::getInstance().updateJSONfromConfig(false);

    ConfigSyncState = EConfigSyncState::Synchronized;
}

void AScriptHub::doBeforeScriptEval()
{
    ConfigSyncState = EConfigSyncState::Synchronized;
}


void AScriptHub::onGuiReportTaskCompleted()
{
    WaitingForTaskCompleted = false;
}

AScriptHub::AScriptHub()
{
    //qDebug() << ">Creating AJScriptManager and Generating/registering script units";
    JavaScriptM = new AJScriptManager();
#ifdef ANTS3_PYTHON
    PythonM = new APythonScriptManager();
#endif

    addCommonInterface(new ACore_SI(),         "core");

    JavaScriptM->registerInterface(new AMath_SI(), "math");
#ifdef ANTS3_PYTHON
    PythonM->registerInterface(new AMath_SI(),     "Math"); // otherwise conflicts with inbuild Python module "math"
#endif

    addCommonInterface(new AConfig_SI(),       "config");
    addCommonInterface(new AFarm_SI(),         "farm");
    addCommonInterface(new AGeo_SI(),          "geo");
    addCommonInterface(new ASensor_SI(),       "sens");
    addCommonInterface(new APhotonSim_SI(),    "lsim");
    addCommonInterface(new AParticleSim_SI(),  "psim");
    addCommonInterface(new ATrackRec_SI(),     "tracks");
    addCommonInterface(new APartAnalysis_SI(), "partan");
    addCommonInterface(new AGraph_SI(),        "graph");
    addCommonInterface(new AHist_SI(),         "hist");
    addCommonInterface(new ATree_SI(),         "tree");
    addCommonInterface(new ARootStyle_SI(),    "root");
    addCommonInterface(new APet_si(),          "pet");

#ifdef USE_MERCURY
    JavaScriptM->registerInterface(new ALightResponse_SI(EScriptLanguage::JavaScript), "response");
    #ifdef ANTS3_PYTHON
        PythonM->registerInterface(new ALightResponse_SI(EScriptLanguage::Python), "response");
    #endif
    addCommonInterface(new AMercury_si(), "mercury");
#endif

    addCommonInterface(new ADemo_SI(),         "demo");

#ifdef WEBSOCKETS
    addCommonInterface(new AWebSocket_SI(),    "websocket");
    addCommonInterface(new AWebServer_SI(),    "webserver");
#endif

    JavaScriptM->registerInterface(new AMiniJS_SI(), "mini");
#ifdef ANTS3_PYTHON
    PythonM->registerInterface(new AMiniPython_SI(), "mini");
#endif
}

AScriptHub::~AScriptHub()
{
    //qDebug() << "Destr for ScriptHub";
#ifdef ANTS3_PYTHON
    delete PythonM; PythonM = nullptr;
#endif
    delete JavaScriptM; JavaScriptM = nullptr;
}

void AScriptHub::setScriptBooksSnapshot(EScriptLanguage lang, const QJsonObject & json)
{
    QMutexLocker locker(&SnapshotMutex);
    if (lang == EScriptLanguage::JavaScript) { BooksSnapshot_JS = json; bBooksSnapshot_JS = true; }
    else                                     { BooksSnapshot_P  = json; bBooksSnapshot_P  = true; }
}

/*
void AScriptHub::clearScriptBooksSnapshot(EScriptLanguage lang)
{
    QMutexLocker locker(&SnapshotMutex);
    if (lang == EScriptLanguage::JavaScript) { BooksSnapshot_JS = QJsonObject(); bBooksSnapshot_JS = false; }
    else                                     { BooksSnapshot_P  = QJsonObject(); bBooksSnapshot_P  = false; }
}
*/

bool AScriptHub::getScriptBooksSnapshot(EScriptLanguage lang, QJsonObject & json) const
{
    QMutexLocker locker(&SnapshotMutex);
    if (lang == EScriptLanguage::JavaScript) { json = BooksSnapshot_JS; return bBooksSnapshot_JS; }
    else                                     { json = BooksSnapshot_P;  return bBooksSnapshot_P;  }
}
