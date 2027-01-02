#include "aconfig.h"
#include "ajsontools.h"
#include "ageometryhub.h"
#include "amaterialhub.h"
#include "aphotonsimhub.h"
#include "ainterfacerulehub.h"
#include "asensorhub.h"
#include "aparticlesimhub.h"
#include "aerrorhub.h"
#include "a3global.h"
#include "aphotonfunctionalhub.h"
#include "aparticleanalyzerhub.h"

#ifdef USE_MERCURY
#include "alightresponsehub.h"
#endif

#include <QDebug>
#include <QFile>

AConfig & AConfig::getInstance()
{
    static AConfig instance;
    return instance;
}

const AConfig &AConfig::getConstInstance()
{
    return AConfig::getInstance();
}

AConfig::AConfig()
{
    for (int i=0; i<25; i++)
        lines += QString("%0-abcdef\n").arg(i);
}

void AConfig::updateJSONfromConfig(bool includeGuiSettings)
{
    // if gui is present, save gui settings
    if (includeGuiSettings) emit requestSaveGuiSettings();

    writeToJson(JSON, false);
}

QString AConfig::updateConfigFromJSON(bool updateGui)
{
    return readFromJson(JSON, updateGui);
}

#include "ageoconsts.h"
void AConfig::overrideGeoConstsInJson()
{
    QJsonObject js;
    jstools::parseJson(JSON, "Geometry", js);

    QJsonArray arrGC;
    AGeoConsts::getConstInstance().writeToJsonArr(arrGC);
    js["GeoConsts"] = arrGC;

    JSON["Geometry"] = js;
}

QString AConfig::load(const QString & fileName, bool bUpdateGui)
{
    AErrorHub::clear(); // also covers failure before tryReadFromJson()
    QJsonObject json;
    bool ok = jstools::loadJsonFromFile(json, fileName);
    if (!ok) return "Cannot open config file: " + fileName;

    const QString err = readFromJson(json, bUpdateGui);
    if (!err.isEmpty()) return err;

    clearUndo();
    createUndo();
    if (!bUpdateGui && !ScriptStart.isEmpty()) ScriptLoadedFile = true;
    return "";
}

QString AConfig::save(const QString & fileName)
{
    clearTemporaryInputOutputDirs();
    updateJSONfromConfig();
    replaceEmptyInputOutputDirsWithTemporary();

    bool ok = jstools::saveJsonToFile(JSON, fileName);
    if (ok) return "";
    else    return "Cannot open file to save config:\n" + fileName;
}

void AConfig::writeToJson(QJsonObject & json, bool addRuntimeExport) const
{
    json["ConfigName"]        = ConfigName;
    json["ConfigDescription"] = ConfigDescription;

    AMaterialHub::getInstance().writeToJson(json);
    AGeometryHub::getInstance().writeToJson(json);
    AInterfaceRuleHub::getInstance().writeToJson(json);
    ASensorHub::getConstInstance().writeToJson(json);
    APhotonFunctionalHub::getConstInstance().writeToJson(json);

    AParticleSimHub::getConstInstance().writeToJson(json, addRuntimeExport);
    APhotonSimHub::getConstInstance().writeToJson(json, addRuntimeExport);

#ifdef USE_MERCURY
    ALightResponseHub::getInstance().writeToJson(json);
#endif
}

void AConfig::onScriptStart()
{
    updateJSONfromConfig();
    ScriptStart = JSON;
    ScriptRestorePending = false;
    ScriptLoadedFile = false;
}

AConfig::ERecovery AConfig::onScriptFinished(QString & report, bool & createBaseline)
{
    createBaseline = false;
    ERecovery result = ERecovery::NotNeeded;
    if (ScriptRestorePending)
    {
        ScriptRestorePending = false;
        result = restoreConfiguration(ScriptStart, report);
        if (result == ERecovery::Restored && ScriptLoadedFile)
        {
            // load() already cleared history. Do not retain the interim detector.
            clearUndo();
            report += "\nAn earlier file load cleared geometry undo history.";
        }
        createBaseline = (result == ERecovery::Reset || (result == ERecovery::Restored && ScriptLoadedFile));
        report += "\nScript output files and simulation results are not rolled back.";
    }
    ScriptStart = QJsonObject();
    return result;
}

QString AConfig::readFromJson(const QJsonObject & json, bool updateGui)
{
    if (!updateGui && !ScriptStart.isEmpty())
    {
        // The script interface aborts on error. Restore only after the worker stops.
        const QString err = applyConfiguration(json);
        if (!err.isEmpty()) ScriptRestorePending = true;
        return err;
    }

    // The candidate can be JSON itself. Save the live configuration separately.
    const QJsonObject candidate = json;
    if (updateGui) emit requestSaveGuiSettings();
    QJsonObject previous = JSON;
    writeToJson(previous, false);

    const QString err = applyConfiguration(candidate);
    if (!err.isEmpty())
    {
        QString report;
        const ERecovery result = restoreConfiguration(previous, report);
        if (updateGui && result != ERecovery::Failed)
        {
            emit configLoaded();
            if (result == ERecovery::Reset) createUndo();
        }
        return err + "\n" + report;
    }

    if (updateGui)
    {
        // Take a copy before GUI refreshes can start another diagnostic operation.
        const QString warnings = AErrorHub::getQWarning();
        emit configLoaded();
        if (!warnings.isEmpty()) emit configLoadWarnings(warnings);
    }
    return "";
}

QString AConfig::applyConfiguration(const QJsonObject & json)
{
    const QString err = tryReadFromJson(json);
    if (!err.isEmpty()) return err;

    JSON = json;
    replaceEmptyInputOutputDirsWithTemporary();
    return "";
}

AConfig::ERecovery AConfig::restoreConfiguration(const QJsonObject & previous, QString & report)
{
    // One attempt only. Never retry through readFromJson().
    const QString err = applyConfiguration(previous);
    if (err.isEmpty())
    {
        report = ScriptStart.isEmpty() ? "Restored the previous configuration."
                                       : "Restored the configuration from before the script started.";
        const QString warnings = AErrorHub::getQWarning();
        if (!warnings.isEmpty()) report += "\nRestoration warnings:\n" + warnings;
        return ERecovery::Restored;
    }

    // New keeps unrelated GUI preferences. Do not take them from the rejected JSON.
    JSON = previous;
    report = "Could not restore the previous configuration:\n" + err;
    const QString resetError = resetConfigToEmptyState();
    if (!resetError.isEmpty())
    {
        report += "\nNew configuration also failed:\n" + resetError;
        return ERecovery::Failed;
    }

    report += "\nStarted a new empty configuration. Undo history cleared.";
    return ERecovery::Reset;
}

QString AConfig::resetConfigToEmptyState()
{
    AErrorHub::clear();
    QJsonObject gui = JSON.value("gui").toObject();
    clearUndo();
    JSON = QJsonObject();
    ConfigName.clear();
    ConfigDescription.clear();

    AMaterialHub::getInstance().clear();
    ASensorHub::getInstance().clear();
    AInterfaceRuleHub::getInstance().clearRules();
    AParticleSimHub::getInstance().clear();
    APhotonSimHub::getInstance().clear();
    AParticleAnalyzerHub::getInstance().clear();
    APhotonFunctionalHub::getInstance().clearAllRecords();
    AGeoConsts::getInstance().clearConstants();
    AGeometryHub::getInstance().resetWorld();
    AGeometryHub::getInstance().populateGeoManager();
    if (AErrorHub::isError()) return AErrorHub::getQError();

    replaceEmptyInputOutputDirsWithTemporary();
    updateJSONfromConfig(false);

    // Keep unrelated window preferences. The normal GUI refresh applies these defaults.
    QJsonObject seed;
        seed["Random"] = true;
        seed["FixedSeed"] = 1000;

    QJsonObject particle = gui.value("ParticleSimWindow").toObject();
        particle["Seed"] = seed;
    gui["ParticleSimWindow"] = particle;

    QJsonObject photon = gui.value("PhotonSimWindow").toObject();
        photon["Seed"] = seed;
        photon["FloodTester"] = QJsonObject();
    gui["PhotonSimWindow"] = photon;

    JSON["gui"] = gui;
    return "";
}

void AConfig::replaceEmptyInputOutputDirsWithTemporary()
{
    QString & photonSimOutputDir = APhotonSimHub::getInstance().Settings.RunSet.OutputDirectory;
    if (photonSimOutputDir.isEmpty()) photonSimOutputDir = A3Global::getConstInstance().TmpOutputDir;

    std::string & particleSimOutputDir = AParticleSimHub::getInstance().Settings.RunSet.OutputDirectory;
    if (particleSimOutputDir.empty()) particleSimOutputDir = A3Global::getConstInstance().TmpOutputDir.toLatin1().data();

    QString & depoFileName = APhotonSimHub::getInstance().Settings.DepoSet.FileName;
    if (depoFileName.isEmpty()) depoFileName = A3Global::getConstInstance().TmpOutputDir + "/Deposition.dat";
}

void AConfig::clearTemporaryInputOutputDirs()
{
    QString & photonSimOutputDir = APhotonSimHub::getInstance().Settings.RunSet.OutputDirectory;
    if (photonSimOutputDir == A3Global::getConstInstance().TmpOutputDir) photonSimOutputDir.clear();

    std::string & particleSimOutputDir = AParticleSimHub::getInstance().Settings.RunSet.OutputDirectory;
    if (particleSimOutputDir == std::string(A3Global::getConstInstance().TmpOutputDir.toLatin1().data())) particleSimOutputDir.clear();

    QString & depoFileName = APhotonSimHub::getInstance().Settings.DepoSet.FileName;
    if (depoFileName == A3Global::getConstInstance().TmpOutputDir + "/Deposition.dat") depoFileName.clear();
}

QString AConfig::tryReadFromJson(const QJsonObject & json)
{
    AErrorHub::clear();

    // to eliminate cross-talk in GeoConst-related sim properties, clear sim hubs first
    APhotonFunctionalHub::getInstance().clearAllRecords();
    APhotonSimHub::getInstance().clear();
    AParticleSimHub::getInstance().clear();

    bool ok = jstools::parseJson(json, "ConfigName",        ConfigName);
    if (!ok) return "Not a configuration file!";
    ok      = jstools::parseJson(json, "ConfigDescription", ConfigDescription);
    if (!ok) return "Not a configuration file!";

    QString Error;

    Error = AMaterialHub::getInstance().readFromJson(json);
    if (!Error.isEmpty()) return Error;
    if (AErrorHub::isError()) return AErrorHub::getQError();

    Error = ASensorHub::getInstance().readFromJson(json); // Sensors should be read before geometry
    if (!Error.isEmpty()) return Error;
    if (AErrorHub::isError()) return AErrorHub::getQError();

    Error = AGeometryHub::getInstance().readFromJson(json);
    if (!Error.isEmpty()) return Error;
    if (AErrorHub::isError()) return AErrorHub::getQError();

    Error = ASensorHub::getConstInstance().checkModelReferences();
    if (!Error.isEmpty()) return Error;

    Error = AInterfaceRuleHub::getInstance().readFromJson(json);
    if (!Error.isEmpty()) return Error;
    if (AErrorHub::isError()) return AErrorHub::getQError();

    Error = APhotonSimHub::getInstance().readFromJson(json);
    if (!Error.isEmpty()) return Error;
    APhotonSimHub::getInstance().updateGeoConstRelatedSimProperties();
    if (AErrorHub::isError()) return AErrorHub::getQError();

    AParticleSimHub::getInstance().readFromJson(json);
    AParticleSimHub::getInstance().updateGeoConstRelatedSimProperties();
    if (AErrorHub::isError()) return AErrorHub::getQError();

    Error = APhotonFunctionalHub::getInstance().readFromJson(json);
    if (!Error.isEmpty()) return Error;

    AParticleAnalyzerHub::getInstance().clear(); // only need to clear loaded data, the config is in the geometry tree

#ifdef USE_MERCURY
    {
        Error = ALightResponseHub::getInstance().readFromJson(json);
        if (!Error.isEmpty()) return Error;
    }
#endif

    if (AErrorHub::isError()) return AErrorHub::getQError();

    return ASensorHub::getConstInstance().validateConfiguration();
}

 // ---- undo related ----

void AConfig::createUndo()
{
    if (A3Global::getConstInstance().UndoMaxDepth == 0)
    {
        qDebug() << "-> Undo/redo system is disabled, nothing to do";
        return;
    }

    updateJSONfromConfig();

    if (UndoCurrentPosition > 0)
    {
        // deleting not relevant stored configurations
        UndoConfigs.erase(UndoConfigs.begin(), UndoConfigs.begin()+UndoCurrentPosition);
    }

    UndoConfigs.insert(UndoConfigs.begin(), JSON);
    qDebug() << "> Undo created, UndoConfig length:" << UndoConfigs.size();
    if (UndoConfigs.size() > A3Global::getConstInstance().UndoMaxDepth)
    {
        qDebug() << "> UndoConfigs max reached, resizing to UndoMaxDepth of " << A3Global::getConstInstance().UndoMaxDepth;
        UndoConfigs.resize(A3Global::getConstInstance().UndoMaxDepth);
    }

    UndoCurrentPosition = 0;
}

bool AConfig::isUndoAvailable() const
{
    if (UndoCurrentPosition < 0) return false;
    return (UndoCurrentPosition < UndoConfigs.size() - 1);
}

bool AConfig::isRedoAvailable() const
{
    if (UndoCurrentPosition < 0) return false;
    return (UndoCurrentPosition > 0);
}

void AConfig::clearUndo()
{
    UndoCurrentPosition = -1;
    UndoConfigs.clear();
}

QString AConfig::doUndo()
{
    if (UndoCurrentPosition < 0) return "No undo configurations are available";
    if (UndoCurrentPosition >= UndoConfigs.size()-1) return "Cannot undo: already at the last remembered config";

    qDebug() << "-->Doing undo...";
    UndoCurrentPosition++;
    qDebug() << "> New Undo current position:" << UndoCurrentPosition;
    readFromJson(UndoConfigs[UndoCurrentPosition], true);
    qDebug() << "> JSON loaded";
    return "";
}

QString AConfig::doRedo()
{
    if (UndoCurrentPosition < 0) return "No undo/redo configurations are available";
    if (UndoCurrentPosition == 0) return "Cannot redo: Already at the last available configuration";

    qDebug() << "-->Doing undo...";
    UndoCurrentPosition--;
    qDebug() << "> New Undo current position:" << UndoCurrentPosition;
    readFromJson(UndoConfigs[UndoCurrentPosition], true);
    qDebug() << "> JSON loaded";
    return "";
}

void AConfig::updateUndoMaxDepth(int newDepth)
{
    if (newDepth == A3Global::getConstInstance().UndoMaxDepth) return;

    if (newDepth == 0)
    {
        UndoConfigs.clear();
        UndoCurrentPosition = -1;
    }
    else if (newDepth > A3Global::getConstInstance().UndoMaxDepth)
    {
        // nothing special to do
    }
    else // newDepth < UndoMaxDepth,  but not zero
    {
        if (UndoConfigs.size() > newDepth) UndoConfigs.resize(newDepth);
        if (UndoCurrentPosition > newDepth-1) UndoCurrentPosition = newDepth-1;
    }
    A3Global::getInstance().UndoMaxDepth = newDepth;
}

// ----
