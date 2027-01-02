#include "aphotonsimmanager.h"
#include "aphotonsimhub.h"
#include "aphotonsimsettings.h"
#include "arandomhub.h"
#include "aconfig.h"
#include "a3global.h"
#include "adispatcherinterface.h"
#include "a3workdistrconfig.h"
#include "astatisticshub.h"
#include "afarmnoderecord.h"
#include "ajsontools.h"
#include "adepositionfilehandler.h"
#include "aphotonbombfilehandler.h"
#include "aphotonfilehandler.h"
#include "aerrorhub.h"
#include "asensorhub.h"
#include "agridhub.h"
#include "ainterfacerulehub.h"
#include "anoderecord.h"
#include "adeporecord.h"
#include "aphoton.h"
#include "amonitorhub.h"
#include "aopticalworkerjsonvalidation.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <cmath>
#include <memory>

APhotonSimManager & APhotonSimManager::getInstance()
{
    static APhotonSimManager instance;
    return instance;
}

const APhotonSimManager & APhotonSimManager::getConstInstance()
{
    return getInstance();
}

void APhotonSimManager::setSeed(double seed)
{
    SimSet.RunSet.Seed = seed;
}

APhotonSimManager::APhotonSimManager() :
    SimSet(APhotonSimHub::getInstance().Settings) {}

bool APhotonSimManager::simulate(int numLocalProc)
{
    qDebug() << "Photon sim triggered";
    AErrorHub::clear();

    // Mode switches and GeoConst edits can make the cached numeric values stale.
    SimSet.BombSet.updateGeoConstRelatedSimProperties(SimSet.SimType == EPhotSimType::PhotonBombs);
    if (AErrorHub::isError()) return false;

    const APhotonsPerBombSettings & multiplicity = SimSet.BombSet.PhotonsPerBomb;
    if (SimSet.SimType == EPhotSimType::PhotonBombs && multiplicity.Mode == APhotonsPerBombSettings::Custom)
    {
        QString error;
        if (!APhotonsPerBombSettings::validateCustomDist(multiplicity.CustomDist, error))
        {
            AErrorHub::addQError(error);
            return false;
        }
    }

    QString sensorError = ASensorHub::getConstInstance().checkModelReferences();
    if (sensorError.isEmpty()) sensorError = ASensorHub::getConstInstance().checkCustomAssignmentSize();
    if (!sensorError.isEmpty())
    {
        AErrorHub::addQError(sensorError);
        return false;
    }

    const QString gridError = AGridHub::getConstInstance().checkReadyForRun();
    if (!gridError.isEmpty())
    {
        AErrorHub::addQError(gridError);
        return false;
    }

    const QString ruleNameError = AInterfaceRuleHub::getConstInstance().checkVolumeRuleNames();
    if (!ruleNameError.isEmpty())
    {
        AErrorHub::addQError(ruleNameError);
        return false;
    }

    bool ok = checkDirectories();
    if (!ok) return false;

    ok = updateRuntimeForFunctionalModels();
    if (!ok) return false;

    if (!removeOutputFiles()) return false; // exchange files are deleted in adispatcherinterface
    int numEvents = 0;
    switch (SimSet.SimType)
    {
    case EPhotSimType::PhotonBombs :
        switch (SimSet.BombSet.GenerationMode)
        {
        case EBombGen::Single :
            numEvents = 1;
            break;
        case EBombGen::Grid :
            numEvents = SimSet.BombSet.GridSettings.getNumEvents();
            break;
        case EBombGen::Flood :
            {
                AFloodSettings tmp = SimSet.BombSet.FloodSettings; // copy: the hub keeps no runtime state
                const QString err = tmp.updateRuntimeProperties();
                if (!err.isEmpty())
                {
                    AErrorHub::addQError("Flood: " + err);
                    return false;
                }
                numEvents = SimSet.BombSet.FloodSettings.Number;
            }
            break;
        case EBombGen::File :
            {
                if (!SimSet.BombSet.BombFileSettings.isValidated())
                {
                    APhotonBombFileHandler bh(SimSet.BombSet.BombFileSettings);
                    bool ok = bh.checkFile();
                    if (!ok) return false;
                }
                numEvents = SimSet.BombSet.BombFileSettings.NumEvents;
                // !!!*** add possibility to limit to a given number of events!
            }
            break;
        default:
            AErrorHub::addError("This bomb generation mode is not implemented yet!");
            return false;
        }
        break;
    case EPhotSimType::FromEnergyDepo :
        {
            if (!SimSet.DepoSet.isValidated())
            {
                ADepositionFileHandler fh(SimSet.DepoSet);
                bool ok = fh.checkFile();
                if (!ok || AErrorHub::isError()) return false;
            }
            numEvents = SimSet.DepoSet.NumEvents;
            // !!!*** add possibility to limit to a given number of events!
            //qDebug() << "---From depo, num events:" << numEvents << AErrorHub::isError();
        }
        break;
    case EPhotSimType::IndividualPhotons :
        {
            if (!SimSet.PhotFileSet.isValidated())
            {
                APhotonFileHandler fh(SimSet.PhotFileSet);
                bool ok = fh.checkFile();
                if (!ok) return false;
            }
            numEvents = SimSet.PhotFileSet.NumEvents;
            // !!!*** add possibility to limit to a given number of events!
        }
        break;
    default:
        AErrorHub::addError("This simulation mode is not implemented yet!");
        return false;
    }

    if (numEvents == 0)
    {
        AErrorHub::addError("Nothing to simulate (no events)");
        return false;
    }

    // configure number of local/remote processes to run
    std::vector<AFarmNodeRecord> RunPlan;
    ADispatcherInterface & Dispatcher = ADispatcherInterface::getInstance();
    QString err = Dispatcher.fillRunPlan(RunPlan, numEvents, numLocalProc);
    if (!err.isEmpty()) return false;

    A3WorkDistrConfig Request;
    Request.NumEvents = numEvents;
    ok = configureSimulation(RunPlan, Request);
    if (!ok) return false;

    qDebug() << "Running simulation...";
    QJsonObject Reply = Dispatcher.performTask(Request);

    /*
    qDebug() << "\n\n---------------------";
    qDebug() << Reply;
    qDebug() << "---------------------\n\n";
    */

    processReply(Reply);

    qDebug() << "Photon simulation finished";

    if (SimSet.RunSet.SaveConfig)
    {
        const QString fileName = SimSet.RunSet.OutputDirectory + "/" + SimSet.RunSet.FileNameConfig;
        if (!jstools::saveJsonToFile(AConfig::getConstInstance().JSON, fileName))
            AErrorHub::addQError("Cannot save optical simulation configuration: " + fileName);
    }

    if (AErrorHub::isError() || !mergeOutput())
    {
        discardFailedOutput();
        return false;
    }
    return true;
}

void APhotonSimManager::abort()
{
    ADispatcherInterface & Dispatcher = ADispatcherInterface::getInstance();
    Dispatcher.abortTask();
}

bool APhotonSimManager::isAborted() const
{
    ADispatcherInterface & Dispatcher = ADispatcherInterface::getInstance();
    return Dispatcher.isAborted();
}

bool APhotonSimManager::checkDirectories()
{
    if (SimSet.RunSet.OutputDirectory.isEmpty())       AErrorHub::addError("Output directory is not set!");
    if (!QDir(SimSet.RunSet.OutputDirectory).exists()) AErrorHub::addError("Output directory does not exist!");

    A3Global::getInstance().checkExchangeDir();

    return !AErrorHub::isError();
}

#include "aphotonfunctionalhub.h"
bool APhotonSimManager::updateRuntimeForFunctionalModels()
{
    APhotonFunctionalHub & PhTunHub = APhotonFunctionalHub::getInstance();
    return PhTunHub.updateRuntimeProperties();
}

void APhotonSimManager::processReply(const QJsonObject & json)
{
    QString LastError;

    for (size_t iFile = 0; iFile < ReceiptFiles.size(); iFile++)
    {
        const QString & fn = ReceiptFiles[iFile];
        //qDebug() << fn;
        if (!QFile::exists(fn))
        {
            AErrorHub::addQError(QString("Receipt file was not found for worker index %0").arg(iFile)); // make more human-readble for large numbers
        }
        else
        {
            QJsonObject ReceiptJson;
            bool ok = jstools::loadJsonFromFile(ReceiptJson, fn);
            if (!ok)
            {
                AErrorHub::addQError(QString("Cannot load json from receipt file for worker index %0").arg(iFile));
                continue;
            }

            QString Error;
            bool bSuccess = false;
            ok = jstools::parseJson(ReceiptJson, "Success", bSuccess);
            if (!ok || !bSuccess)
            {
                jstools::parseJson(ReceiptJson, "Error", Error);
                if (Error.isEmpty()) AErrorHub::addQError("Unknown error!");
                else
                {
                    if (Error != LastError)
                    {
                        AErrorHub::addQError(Error);
                        LastError = Error;
                    }
                }
                continue;
            }
        }
    }

/*
    qDebug() << "Reply message:" << json;
    QString Err;
    jstools::parseJson(json, "Error", Err);
    if (!Err.isEmpty())
    {
        AErrorHub::addQError(Err);
        return;
    }

    bool bSuccess = false;
    jstools::parseJson(json, "Success", bSuccess);
    if (bSuccess) return; // success

    AErrorHub::addError("Bad reply of the dispatcher: Fail status but no error text");
*/
}

static bool removePhotonOutputFiles(const APhotSimRunSettings & settings, bool scoringOnly = false)
{
    const QString & OutputDir = settings.OutputDirectory;

    std::vector<QString> fileNames;
    fileNames.push_back(OutputDir + '/' + settings.FileNameSensorSignals);
    fileNames.push_back(OutputDir + '/' + settings.FileNameSensorLog);
    fileNames.push_back(OutputDir + '/' + settings.FileNameTracks);
    fileNames.push_back(OutputDir + '/' + settings.PhotonLogSet.FileName);
    fileNames.push_back(OutputDir + '/' + settings.FileNamePhotonBombs);
    fileNames.push_back(OutputDir + '/' + settings.FileNameStatistics);
    fileNames.push_back(OutputDir + '/' + settings.FileNameMonitors);
    fileNames.push_back(OutputDir + '/' + settings.FileNameMonitorLog);
    if (!scoringOnly)
    {
        fileNames.push_back(OutputDir + '/' + settings.FileNameReceipt);
        fileNames.push_back(OutputDir + '/' + settings.FileNameConfig);
    }

    bool ok = true;
    for (const QString & fn : fileNames)
    {
        const QFileInfo info(fn);
        if (!info.exists() && !info.isSymLink()) continue;
        QFile file(fn);
        if (!file.remove())
        {
            AErrorHub::addQError("Cannot remove optical output file " + fn + ": " + file.errorString());
            ok = false;
        }
    }
    return ok;
}

bool APhotonSimManager::removeOutputFiles()
{
    qDebug() << "Removing (if exist) output files with conflicting names";
    APhotSimRunSettings defaultSettings;
    defaultSettings.OutputDirectory = SimSet.RunSet.OutputDirectory;

    if (!removePhotonOutputFiles(SimSet.RunSet)) return false;
    return removePhotonOutputFiles(defaultSettings); // also remove default names after customization
}

void APhotonSimManager::discardFailedOutput()
{
    AStatisticsHub::getInstance().SimStat.clear();
    AMonitorHub::getInstance().clearData(AMonitorHub::Photon);
    // Preserve the saved configuration and exchange-directory files for diagnosis.
    removePhotonOutputFiles(SimSet.RunSet, true); // reports any cleanup failures
}

bool APhotonSimManager::mergeOutput()
{
    qDebug() << "Merging output files...";

    const QString & OutputDir = SimSet.RunSet.OutputDirectory;
    const auto mergeText = [&OutputDir](bool enabled, const AFileMerger & merger, const QString & fileName)
    {
        if (enabled) merger.mergeToFile(OutputDir + '/' + fileName);
        return !AErrorHub::isError();
    };
    if (!mergeText(SimSet.RunSet.SaveSensorSignals, SignalFileMerger, SimSet.RunSet.FileNameSensorSignals) ||
        !mergeText(SimSet.RunSet.SaveSensorLog, SensorLogFileMerger, SimSet.RunSet.FileNameSensorLog) ||
        !mergeText(SimSet.RunSet.PhotonLogSet.Enabled, PhotonLogFileMerger, SimSet.RunSet.PhotonLogSet.FileName) ||
        !mergeText(SimSet.RunSet.SaveTracks, TrackFileMerger, SimSet.RunSet.FileNameTracks) ||
        !mergeText(SimSet.RunSet.SavePhotonBombs, BombFileMerger, SimSet.RunSet.FileNamePhotonBombs) ||
        !mergeText(SimSet.RunSet.SaveMonitorLog, MonitorLogFileMerger, SimSet.RunSet.FileNameMonitorLog)) return false;

    APhotonStatistics & Stat = AStatisticsHub::getInstance().SimStat;
    Stat.clear();
    if (SimSet.RunSet.SaveStatistics)
    {
        if (StatisticsFiles.empty())
        {
            AErrorHub::addQError("No worker photon statistics files to merge");
            return false;
        }
        for (const QString & FN : StatisticsFiles)
        {
            QJsonObject json;
            APhotonStatistics thisStat;
            QString err = OpticalWorkerJson::loadObject(FN, json);
            if (err.isEmpty()) err = thisStat.readFromJson(json, true, &Stat);
            if (!err.isEmpty())
            {
                AErrorHub::addQError("Cannot merge photon statistics file " + FN + ": " + err);
                return false;
            }
            Stat.append(thisStat);
        }
        QJsonObject json;
        Stat.writeToJson(json);
        const QString fileName = OutputDir + '/' + SimSet.RunSet.FileNameStatistics;
        if (!jstools::saveJsonToFile(json, fileName))
        {
            AErrorHub::addQError("Cannot save merged photon statistics: " + fileName);
            return false;
        }
    }

    AMonitorHub & MonitorHub = AMonitorHub::getInstance();
    MonitorHub.clearData(AMonitorHub::Photon);
    if (SimSet.RunSet.SaveMonitors)
    {
        const QString err = MonitorHub.mergePhotonMonitorFiles(MonitorFiles, OutputDir + '/' + SimSet.RunSet.FileNameMonitors);
        if (!err.isEmpty())
        {
            AErrorHub::addQError(err);
            return false;
        }
    }

    qDebug() << "Done!";
    return !AErrorHub::isError();
}

void  APhotonSimManager::clearFileMergers()
{
    SignalFileMerger.clear();
    SensorLogFileMerger.clear();
    PhotonLogFileMerger.clear();
    TrackFileMerger.clear();
    BombFileMerger.clear();
    MonitorLogFileMerger.clear();
    StatisticsFiles.clear();
    MonitorFiles.clear();
    ReceiptFiles.clear();
}

std::vector<int> computeNumberSplit(int numberToSplit, size_t nodes)
{
    std::vector<int> res(nodes, 0);

    int perOne = std::ceil(1.0 * numberToSplit / nodes);
    if (perOne < 1) perOne = 1;
    if (perOne > numberToSplit) perOne = numberToSplit;

    int added = 0;
    for (size_t i = 0; i < nodes; i++)
    {
        res[i] = perOne;
        added += perOne;
        if (added >= numberToSplit) break;
    }

    return res;
}

bool APhotonSimManager::configureSimulation(const std::vector<AFarmNodeRecord> & RunPlan, A3WorkDistrConfig & Request)
{
    qDebug() << "Configuring simulation...";
    Request.Command = "lsim"; // name of the corresponding executable
    const QString & ExchangeDir = A3Global::getInstance().ExchangeDir;
    Request.ExchangeDir = ExchangeDir;

    clearFileMergers();

    std::unique_ptr<AFileHandlerBase> InFileHandler;
    AFileHandlerBase * ptr = makeInputFileHandler();
    if (ptr)
    {
        InFileHandler = std::unique_ptr<AFileHandlerBase>(ptr);
        if (!InFileHandler->init(0)) return false;
    }

    ARandomHub & RandomHub = ARandomHub::getInstance();
    RandomHub.setSeed(SimSet.RunSet.Seed);

    int iEvent = 0;
    int iProcess = 0;

    size_t numProcesses = 0;
    for (const AFarmNodeRecord & r : RunPlan) numProcesses += r.Split.size();
    std::vector<int> tracksToAdd = computeNumberSplit(SimSet.RunSet.MaxTracks, numProcesses);
    std::vector<int> logsToAdd   = computeNumberSplit(SimSet.RunSet.PhotonLogSet.MaxNumber, numProcesses);

    for (const AFarmNodeRecord & r : RunPlan)   // per node server
    {
        A3WorkNodeConfig nc;
        nc.Address = r.Address;
        nc.Port    = r.Port;

        for (int num : r.Split)            // per process at the node server
        {
            if (num == 0) break;

            A3NodeWorkerConfig Worker;
            APhotonSimSettings WorkSet = SimSet;
            WorkSet.RunSet.Seed      = INT_MAX * RandomHub.uniform();
            WorkSet.RunSet.EventFrom = iEvent;
            WorkSet.RunSet.EventTo   = iEvent + num;
            iEvent += num;

            switch (SimSet.SimType)
            {
            case EPhotSimType::PhotonBombs :
                switch (SimSet.BombSet.GenerationMode)
                {
                case EBombGen::Single :
                    // TODO: for single bomb, try to split between processes by photons to! But needs custom merger!
                    break;
                case EBombGen::Grid :
                    break;
                case EBombGen::Flood :
                    break;
                case EBombGen::File :
                    WorkSet.BombSet.BombFileSettings.NumEvents = num;
                    WorkSet.BombSet.BombFileSettings.FileName = QString("inBombs-%0").arg(iProcess);
                    QString localFileName = ExchangeDir + '/' + WorkSet.BombSet.BombFileSettings.FileName;
                    ANodeRecord buffer;
                    bool ok = InFileHandler->copyToFileBuffered(WorkSet.RunSet.EventFrom, WorkSet.RunSet.EventTo, localFileName, buffer);
                    if (!ok) return false;
                    WorkSet.BombSet.BombFileSettings.LastModified = QFileInfo(localFileName).lastModified();
                    Worker.InputFiles.push_back(localFileName);
                    break;
                }
                break;
            case EPhotSimType::FromEnergyDepo :
                {
                    WorkSet.DepoSet.NumEvents = num;
                    WorkSet.DepoSet.FileName = QString("inDepo-%0").arg(iProcess);
                    QString localFileName = ExchangeDir + '/' + WorkSet.DepoSet.FileName;
                    ADepoRecord buffer;
                    bool ok = InFileHandler->copyToFileBuffered(WorkSet.RunSet.EventFrom, WorkSet.RunSet.EventTo, localFileName, buffer);
                    if (!ok || AErrorHub::isError()) return false;
                    WorkSet.DepoSet.LastModified = QFileInfo(localFileName).lastModified();
                    Worker.InputFiles.push_back(localFileName);
                }
                break;
            case EPhotSimType::IndividualPhotons :
                {
                    WorkSet.PhotFileSet.NumEvents = num;
                    WorkSet.PhotFileSet.FileName = QString("inPhotons-%0").arg(iProcess);
                    QString localFileName = ExchangeDir + '/' + WorkSet.PhotFileSet.FileName;
                    APhoton buffer;
                    bool ok = InFileHandler->copyToFileBuffered(WorkSet.RunSet.EventFrom, WorkSet.RunSet.EventTo, localFileName, buffer);
                    if (!ok) return false;
                    WorkSet.PhotFileSet.LastModified = QFileInfo(localFileName).lastModified();
                    Worker.InputFiles.push_back(localFileName);
                }
                break;
            }

            // max tracks and logs per node
            WorkSet.RunSet.MaxTracks = tracksToAdd[iProcess];
            WorkSet.RunSet.PhotonLogSet.MaxNumber = logsToAdd[iProcess];

            configureOutputFiles(Worker, WorkSet, iProcess);
            makeWorkerConfigFile(Worker, WorkSet, iProcess);
            nc.Workers.push_back(Worker);
            iProcess++;
        }
        Request.Nodes.push_back(nc);
    }

    return !AErrorHub::isError();
}

AFileHandlerBase * APhotonSimManager::makeInputFileHandler()
{
    if (SimSet.SimType == EPhotSimType::PhotonBombs && SimSet.BombSet.GenerationMode == EBombGen::File)
        return new APhotonBombFileHandler(SimSet.BombSet.BombFileSettings);

    if (SimSet.SimType == EPhotSimType::FromEnergyDepo)
        return new ADepositionFileHandler(SimSet.DepoSet);

    if (SimSet.SimType == EPhotSimType::IndividualPhotons)
        return new APhotonFileHandler(SimSet.PhotFileSet);

    return nullptr;
}

void APhotonSimManager::configureOutputFiles(A3NodeWorkerConfig & Worker, APhotonSimSettings & WorkSet, int iProcess)
{
    const QString & ExchangeDir = A3Global::getInstance().ExchangeDir;

    if (SimSet.RunSet.SaveSensorSignals)
    {
        WorkSet.RunSet.FileNameSensorSignals = QString("signals-%0").arg(iProcess);
        Worker.OutputFiles.push_back(WorkSet.RunSet.FileNameSensorSignals);
        SignalFileMerger.add(ExchangeDir + '/' + WorkSet.RunSet.FileNameSensorSignals);
    }
    if (SimSet.RunSet.SaveSensorLog)
    {
        WorkSet.RunSet.FileNameSensorLog = QString("sensorlog-%0").arg(iProcess);
        Worker.OutputFiles.push_back(WorkSet.RunSet.FileNameSensorLog);
        SensorLogFileMerger.add(ExchangeDir + '/' + WorkSet.RunSet.FileNameSensorLog);
    }
    if (SimSet.RunSet.PhotonLogSet.Enabled)
    {
        WorkSet.RunSet.PhotonLogSet.FileName = QString("photonlog-%0").arg(iProcess);
        Worker.OutputFiles.push_back(WorkSet.RunSet.PhotonLogSet.FileName);
        PhotonLogFileMerger.add(ExchangeDir + '/' + WorkSet.RunSet.PhotonLogSet.FileName);
    }
    if (SimSet.RunSet.SaveTracks)
    {
        WorkSet.RunSet.FileNameTracks       = QString("tracks-%0").arg(iProcess);
        Worker.OutputFiles.push_back(WorkSet.RunSet.FileNameTracks);
        TrackFileMerger.add(ExchangeDir + '/' + WorkSet.RunSet.FileNameTracks);
    }
    if (SimSet.RunSet.SavePhotonBombs)
    {
        WorkSet.RunSet.FileNamePhotonBombs  = QString("bombs-%0").arg(iProcess);
        Worker.OutputFiles.push_back(WorkSet.RunSet.FileNamePhotonBombs);
        BombFileMerger.add(ExchangeDir + '/' + WorkSet.RunSet.FileNamePhotonBombs);
    }
    if (SimSet.RunSet.SaveMonitorLog)
    {
        WorkSet.RunSet.FileNameMonitorLog  = QString("monitorLog-%0").arg(iProcess);
        Worker.OutputFiles.push_back(WorkSet.RunSet.FileNameMonitorLog);
        MonitorLogFileMerger.add(ExchangeDir + '/' + WorkSet.RunSet.FileNameMonitorLog);
    }
    if (SimSet.RunSet.SaveStatistics)
    {
        WorkSet.RunSet.FileNameStatistics   = QString("stats-%0").arg(iProcess);
        Worker.OutputFiles.push_back(WorkSet.RunSet.FileNameStatistics);
        StatisticsFiles.push_back(ExchangeDir + '/' + WorkSet.RunSet.FileNameStatistics);
    }
    if (SimSet.RunSet.SaveMonitors)
    {
        WorkSet.RunSet.FileNameMonitors     = QString("monitors-%0").arg(iProcess);
        Worker.OutputFiles.push_back(WorkSet.RunSet.FileNameMonitors);
        MonitorFiles.push_back(ExchangeDir + '/' + WorkSet.RunSet.FileNameMonitors);
    }

    {
        WorkSet.RunSet.FileNameReceipt = QString("receiptOpt-%0.txt").arg(iProcess);
        Worker.OutputFiles.push_back(WorkSet.RunSet.FileNameReceipt);
        ReceiptFiles.push_back(ExchangeDir + '/' + WorkSet.RunSet.FileNameReceipt);
    }
}

void APhotonSimManager::makeWorkerConfigFile(A3NodeWorkerConfig & Worker, APhotonSimSettings & WorkSet, int iProcess)
{
    const QString & ExchangeDir = A3Global::getInstance().ExchangeDir;

    QJsonObject json;
    AConfig::getInstance().writeToJson(json, true);
    WorkSet.writeToJson(json, true);
    QString ConfigFN = QString("config-%0.json").arg(iProcess);
    jstools::saveJsonToFile(json, ExchangeDir + '/' + ConfigFN);
    Worker.ConfigFile = ConfigFN;
}
