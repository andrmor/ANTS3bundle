#include "aphotonsimulator.h"
#include "alogger.h"
#include "amaterialhub.h"
#include "ainterfacerulehub.h"
#include "ageometryhub.h"
#include "asensorhub.h"
#include "aphotonsimhub.h"
#include "astatisticshub.h"
#include "amonitorhub.h"
#include "anoderecord.h"
#include "alightsensorevent.h"
#include "aphotontracer.h"
#include "arandomhub.h"
#include "ajsontools.h"
#include "adepositionfilehandler.h"
#include "aphotonbombfilehandler.h"
#include "aphotonfilehandler.h"
#include "aerrorhub.h"
#include "as1generator.h"
#include "as2generator.h"
#include "ageometryhub.h"
#include "aphotongenerator.h"
#include "aphotonfunctionalhub.h"

#include <QFile>
#include <QTextStream>
#include <QJsonObject>
#include <QJsonDocument>
#include <QCoreApplication>
#include <QDebug>

#include <iostream>
#include <cmath>
#include <algorithm>

#include "TGeoManager.h"
#include "TGeoNavigator.h"
#include "TRandom.h"

APhotonSimulator::APhotonSimulator(const QString & dir, const QString & fileName, int id) :
    WorkingDir(dir), ConfigFN(fileName), ID(id),
    SimSet(APhotonSimHub::getInstance().Settings),
    RandomHub(ARandomHub::getInstance())
{
    ALogger::getInstance().open(QString("PhotonSimLog-%0.log").arg(ID));
    LOG << "Working Dir: " << WorkingDir << "\n";
    LOG << "Config file: " << ConfigFN   << "\n";

    Event = new ALightSensorEvent();
    Tracer = new APhotonTracer(*Event, StreamTracks, StreamSensorLog, StreamPhotonLog, StreamMonitorLog);
}

APhotonSimulator::~APhotonSimulator()
{
    delete S2Gen;
    delete S1Gen;
    delete PhotonGenerator;

    delete PhotFileHandler;
    delete DepoHandler;

    if (FileSensorSignals) FileSensorSignals->close();
    delete StreamSensorHits;
    delete FileSensorSignals;

    if (FileSensorLog) FileSensorLog->close();
    delete StreamSensorLog;
    delete FileSensorLog;

    if (FilePhotonLog) FilePhotonLog->close();
    delete StreamPhotonLog;
    delete FilePhotonLog;

    if (FilePhotonBombs) FilePhotonBombs->close();
    delete StreamPhotonBombs;
    delete FilePhotonBombs;

    if (FileTracks) FileTracks->close();
    delete StreamTracks;
    delete FileTracks;

    if (FileMonitorLog) FileMonitorLog->close();
    delete StreamMonitorLog;
    delete FileMonitorLog;
}

void APhotonSimulator::start()
{
    loadConfig(); // terminates with report if error if found
    setupCommonProperties(); // terminates with report if error if found
    const QString openError = openOutput();
    if (!openError.isEmpty()) terminate(openError);

    switch (SimSet.SimType)
    {
    case EPhotSimType::PhotonBombs :
        setupPhotonBombs();
        simulatePhotonBombs();
        if (!fSuccess) terminate(AErrorHub::isError() ? AErrorHub::getQError() : QString("Photon bomb simulation failed"));
        break;
    case EPhotSimType::FromEnergyDepo :
        setupFromDepo();
        simulateFromDepo();
        break;
    case EPhotSimType::IndividualPhotons :
        if (SimSet.OptSet.TracingMode == APhotOptSettings::LRF) terminate("Cannot trace individual photons in the LRF simulation mode");
        setupIndividualPhotons();
        simulateIndividualPhotons();
        break;
    default:;
    }

    const QString outputError = finalizeOutput();
    if (!outputError.isEmpty()) terminate(outputError);

    if (SimSet.RunSet.SaveStatistics)
    {
        QJsonObject json;
        AStatisticsHub::getInstance().SimStat.writeToJson(json);
        const QString fileName = WorkingDir + '/' + SimSet.RunSet.FileNameStatistics;
        if (!jstools::saveJsonToFile(json, fileName)) terminate("Cannot save photon statistics: " + fileName);
    }

    if (SimSet.RunSet.SaveMonitors)
    {
        QJsonObject json;
        AMonitorHub::getInstance().writeDataToJson(AMonitorHub::Photon, json);
        const QString fileName = WorkingDir + '/' + SimSet.RunSet.FileNameMonitors;
        if (!jstools::saveJsonToFile(json, fileName)) terminate("Cannot save photon monitor data: " + fileName);
    }

    generateReceipt();

    QCoreApplication::exit();
}

void APhotonSimulator::setupCommonProperties()
{
    gRandom->SetSeed(SimSet.RunSet.Seed);  // !!!*** can be removed after random samplers use the same generator (see CustomHist->GetRandom())
    RandomHub.setSeed(SimSet.RunSet.Seed);

    AMaterialHub::getInstance().updateRuntimeProperties();

    AInterfaceRuleHub::getInstance().updateRuntimeProperties(); // seems does not need error check

    QString err = ASensorHub::getInstance().updateRuntimeProperties();
    if (!err.isEmpty()) terminate(err);

    AStatisticsHub::getInstance().SimStat.init();

    Event->init();
    Tracer->configureTracer();  // Should be called after ASensorHub.updateRuntimeProperties()

    PhotonGenerator = new APhotonGenerator();
    PhotonGenerator->init();

    // checks
    if (SimSet.OptSet.TracingMode == APhotOptSettings::LRF) checkReadyForLrfMode();
}

QString APhotonSimulator::openOutput()
{
    if (SimSet.RunSet.SaveSensorSignals)
    {
        FileSensorSignals = new QFile(WorkingDir + '/' + SimSet.RunSet.FileNameSensorSignals, this);
        if (!FileSensorSignals->open(QIODevice::WriteOnly | QFile::Text)) return "Cannot open file to save sensor signals: " + SimSet.RunSet.FileNameSensorSignals;
        StreamSensorHits = new QTextStream(FileSensorSignals);
    }

    if (SimSet.RunSet.SaveSensorLog)
    {
        FileSensorLog = new QFile(WorkingDir + '/' + SimSet.RunSet.FileNameSensorLog, this);
        if (!FileSensorLog->open(QIODevice::WriteOnly | QFile::Text)) return "Cannot open file to save sensor log: " + SimSet.RunSet.FileNameSensorLog;
        StreamSensorLog = new QTextStream(FileSensorLog);
    }

    if (SimSet.RunSet.PhotonLogSet.Enabled)
    {
        FilePhotonLog = new QFile(WorkingDir + '/' + SimSet.RunSet.PhotonLogSet.FileName, this);
        if (!FilePhotonLog->open(QIODevice::WriteOnly | QFile::Text)) return "Cannot open file to save photon log: " + SimSet.RunSet.PhotonLogSet.FileName;
        StreamPhotonLog = new QTextStream(FilePhotonLog);
    }

    if (SimSet.RunSet.SavePhotonBombs)
    {
        FilePhotonBombs = new QFile(WorkingDir + '/' + SimSet.RunSet.FileNamePhotonBombs, this);
        if (!FilePhotonBombs->open(QIODevice::WriteOnly | QFile::Text)) return "Cannot open file to save photon bombs' data: " + SimSet.RunSet.FileNamePhotonBombs;
        StreamPhotonBombs = new QTextStream(FilePhotonBombs);
    }

    if (SimSet.RunSet.SaveTracks)
    {
        FileTracks = new QFile(WorkingDir + '/' + SimSet.RunSet.FileNameTracks, this);
        if (!FileTracks->open(QIODevice::WriteOnly | QFile::Text)) return "Cannot open file to save photon tracks: " + SimSet.RunSet.FileNameTracks;
        StreamTracks = new QTextStream(FileTracks);
    }

    if (SimSet.RunSet.SaveMonitorLog)
    {
        FileMonitorLog = new QFile(WorkingDir + '/' + SimSet.RunSet.FileNameMonitorLog, this);
        if (!FileMonitorLog->open(QIODevice::WriteOnly | QFile::Text)) return "Cannot open file to save monitor log: " + SimSet.RunSet.FileNameMonitorLog;
        StreamMonitorLog = new QTextStream(FileMonitorLog);
    }

    return "";
}

QString APhotonSimulator::finalizeOutput()
{
    struct Output { QFile * file; QTextStream * stream; };
    const Output outputs[] = {
        {FileSensorSignals, StreamSensorHits}, {FileSensorLog, StreamSensorLog},
        {FilePhotonLog, StreamPhotonLog}, {FilePhotonBombs, StreamPhotonBombs},
        {FileTracks, StreamTracks}, {FileMonitorLog, StreamMonitorLog}
    };
    for (const Output & output : outputs)
    {
        if (!output.file) continue;
        output.stream->flush();
        const bool flushed = output.file->flush();
        if (output.stream->status() != QTextStream::Ok || !flushed || output.file->error() != QFileDevice::NoError)
            return "Cannot finalize optical output: " + output.file->fileName() + ": " + output.file->errorString();
        output.file->close();
    }
    return {};
}

void APhotonSimulator::saveEventMarker()
{
    if (SimSet.RunSet.SavePhotonBombs)
    {
        *StreamPhotonBombs << '#' << CurrentEvent << '\n';
    }

    if (SimSet.RunSet.SaveTracks)
    {
        *StreamTracks << '#' << CurrentEvent << '\n';
    }

    if (SimSet.RunSet.SaveSensorSignals)
    {
        *StreamSensorHits << '#' << CurrentEvent << '\n';
    }

    if (SimSet.RunSet.SaveSensorLog)
    {
        *StreamSensorLog << '#' << CurrentEvent << '\n';
    }

    if (SimSet.RunSet.SaveMonitorLog)
    {
        *StreamMonitorLog << '#' << CurrentEvent << '\n';
    }
}

void APhotonSimulator::saveSensorHits()
{
    Event->addDarkCounts();
    if (!Event->applyPromptCrosstalk())
        terminate(QString("Event %1: %2").arg(CurrentEvent).arg(AErrorHub::getQError()));
    if (!Event->convertHitsToSignals())
        terminate(QString("Sensor signal formation in event %1: %2").arg(CurrentEvent).arg(AErrorHub::getQError()));

    for (float sig : Event->PMhits) *StreamSensorHits << sig << ' ';
    *StreamSensorHits << '\n';
}

void APhotonSimulator::savePhotonBomb(ANodeRecord & node)
{
    node.writeAscii(*StreamPhotonBombs);
}

void APhotonSimulator::reportProgress()
{
    std::cout << "$$>" << EventsDone << "<$$\n";
    std::cout.flush();
}

#include "TH1D.h"
void APhotonSimulator::setupPhotonBombs()
{
    Photon.SecondaryScint = false;

    CurrentEvent = SimSet.RunSet.EventFrom;

    const APhGenOverrideSettings & PhGenOverSet = SimSet.PhGenOverrideSet;
    const APhotonBombAdvancedSettings & SkipSet = SimSet.BombSet.AdvancedSettings;

    // Direction inits
    Photon.v[0] = PhGenOverSet.DirDX;
    Photon.v[1] = PhGenOverSet.DirDY;
    Photon.v[2] = PhGenOverSet.DirDZ;
    Photon.ensureUnitaryLength();    // if fixed direction, it will be this always. otherwise override later
    //ColDirUnitary = TVector3(Photon.v);
    //CosConeAngle = cos(PhGenOverSet.ConeAngle * TMath::Pi() / 180.0);

    // Wavelength
    Photon.waveIndex = -1;
    if (PhGenOverSet.bFixWave)
        Photon.waveIndex = SimSet.WaveSet.toIndex(PhGenOverSet.FixedWavelength);

    // Limiters
    if (SimSet.BombSet.GenerationMode == EBombGen::Single)
    {
        SimSet.BombSet.AdvancedSettings.bOnlyMaterial = false;
        SimSet.BombSet.AdvancedSettings.bOnlyVolume   = false;
    }
    else
    {
        if (SkipSet.bOnlyVolume)   LimitToVolume   = TString(SkipSet.Volume.toLatin1().data());
        if (SkipSet.bOnlyMaterial) LimitToMaterial = AMaterialHub::getConstInstance().findMaterial(SkipSet.Material);
    }

    // Flood: validate settings and build the position samplers (RandomHub is already seeded, geometry and geo constants are loaded)
    if (SimSet.BombSet.GenerationMode == EBombGen::Flood)
    {
        QString warnings;
        const QString err = SimSet.BombSet.FloodSettings.updateRuntimeProperties(&warnings);
        if (!warnings.isEmpty())
        {
            LOG << "Flood: " << warnings << '\n';
            LOG.flush();
        }
        if (!err.isEmpty()) terminate("Flood: " + err);
    }

    // custom distribution of photons per bomb
    if (SimSet.BombSet.PhotonsPerBomb.Mode == APhotonsPerBombSettings::Custom)
    {
        delete CustomHist; CustomHist = nullptr;

        const std::vector<std::pair<int,double>> & dist = SimSet.BombSet.PhotonsPerBomb.CustomDist;
        const size_t size = dist.size();
        if (size == 0) terminate("Custom distribution of photons per bomb is empty!");
        // !!!*** do other checks (positive, increasing order)

        createCustomDist(dist);
        CustomHist->GetIntegral();
    }
}

double interpolateHere(double a, double b, double fraction)
{
    //out("    interpolation->", a, b, fraction);
    if (fraction == 0.0) return a;
    if (fraction == 1.0) return b;
    return a + fraction * (b - a);
}

void APhotonSimulator::createCustomDist(const std::vector<std::pair<int, double>> & dist)
{
    int From = dist.front().first;
    int To   = dist.back().first;
    size_t num = To - From + 1;
    CustomHist = new TH1D("", "NumPhotDist", num, From, To+1);

    int numPhot = From;
    size_t positionInDist = 0;
    while (numPhot <= To)
    {
        while (dist[positionInDist].first < numPhot) positionInDist++; // can be just ++ as dist contains unique non-decreasing ints?

        double val;
        if (dist[positionInDist].first == numPhot) val = dist[positionInDist].second; // exact match
        else
        {
            // need to interpolate

            //const double interpolationFactor = (r - data[indexOriginal].first) / ( data[indexOriginal+1].first - data[indexOriginal].first );
            const double interpolationFactor = (numPhot - dist[positionInDist-1].first) / (dist[positionInDist].first - dist[positionInDist-1].first);
            //const double interpolatedValue   = interpolateHere(data[indexOriginal].second, data[indexOriginal+1].second, interpolationFactor);
            val = interpolateHere(dist[positionInDist-1].second, dist[positionInDist].second, interpolationFactor);
        }
        CustomHist->Fill(numPhot, val);
        numPhot++;
    }
}

void APhotonSimulator::simulatePhotonBombs()
{
    switch (SimSet.BombSet.GenerationMode)
    {
    case EBombGen::Single :
        fSuccess = simulateSingle();
        break;
    case EBombGen::Grid :
        fSuccess = simulateGrid();
        break;
    case EBombGen::Flood :
        fSuccess = simulateFlood();
        break;
    case EBombGen::File :
        fSuccess = simulateBombsFromFile();
        break;
    default:
        fSuccess = false;
        break;
    }
}

#include "aphotongenerator.h"
void APhotonSimulator::setupFromDepo()
{
    SimSet.DepoSet.FileName = WorkingDir + '/' + SimSet.DepoSet.FileName;
    DepoHandler = new ADepositionFileHandler(SimSet.DepoSet);
    bool ok = DepoHandler->init(SimSet.RunSet.EventFrom);
    if (!ok) terminate(AErrorHub::getQError());

    S1Gen = new AS1Generator(*PhotonGenerator, *Tracer, *Event);
    S2Gen = new AS2Generator(*PhotonGenerator, *Tracer, *Event);
}

#include "adeporecord.h"
void APhotonSimulator::simulateFromDepo()
{
    for (CurrentEvent = SimSet.RunSet.EventFrom; CurrentEvent < SimSet.RunSet.EventTo; CurrentEvent++)
    {
        doBeforeEvent();

        //if (SimSet.PrimaryScint)   S1Gen->clearRemainer();
        //if (SimSet.SecondaryScint) S1Gen->clearRemainers();

        ADepoRecord depoRec;
        while (DepoHandler->readNextRecordSameEvent(depoRec))
        {
            if (depoRec.MatIndex < 0 || depoRec.MatIndex >= AMaterialHub::getConstInstance().countMaterials())
                terminate(QString("Invalid deposition material index %1 in event %2").arg(depoRec.MatIndex).arg(CurrentEvent));
            if (SimSet.PrimaryScint && !S1Gen->generate(depoRec))
                terminate(QString("Primary scintillation in event %1, material %2: %3")
                          .arg(CurrentEvent).arg(depoRec.MatIndex).arg(AErrorHub::getQError()));
            if (SimSet.SecondaryScint && !S2Gen->generate(depoRec))
                terminate(QString("Secondary scintillation in event %1, material %2: %3")
                          .arg(CurrentEvent).arg(depoRec.MatIndex).arg(AErrorHub::getQError()));
        }
        if (!DepoHandler->finishEvent(CurrentEvent + 1 < SimSet.RunSet.EventTo))
            terminate(AErrorHub::getQError());

        doAfterEvent();
    }

    fSuccess = true;
}

// ---

void APhotonSimulator::setupIndividualPhotons()
{
    SimSet.PhotFileSet.FileName = WorkingDir + '/' + SimSet.PhotFileSet.FileName;
    PhotFileHandler = new APhotonFileHandler(SimSet.PhotFileSet);
    bool ok = PhotFileHandler->init(SimSet.RunSet.EventFrom);
    if (!ok) terminate(AErrorHub::getQError());
}

void APhotonSimulator::simulateIndividualPhotons()
{
    const bool waveResolved = SimSet.WaveSet.Enabled;
    const int numWaveNodes = waveResolved ? SimSet.WaveSet.countNodes() : 0;

    for (CurrentEvent = SimSet.RunSet.EventFrom; CurrentEvent < SimSet.RunSet.EventTo; CurrentEvent++)
    {
        doBeforeEvent();

        APhoton phot;
        while (PhotFileHandler->readNextRecordSameEvent(phot))
        {
            double maxComponent = 0;
            for (int i = 0; i < 3; ++i)
            {
                if (!std::isfinite(phot.r[i]))
                    terminate(QString("Non-finite photon position in event %1").arg(CurrentEvent));
                if (!std::isfinite(phot.v[i]))
                    terminate(QString("Non-finite photon direction in event %1").arg(CurrentEvent));
                maxComponent = std::max(maxComponent, std::abs(phot.v[i]));
            }
            if (!std::isfinite(phot.time))
                terminate(QString("Non-finite photon time in event %1").arg(CurrentEvent));
            if (maxComponent == 0)
                terminate(QString("Zero photon direction in event %1").arg(CurrentEvent));

            // Scale before normalization to avoid overflow or underflow of the squared norm.
            for (double & component : phot.v) component /= maxComponent;
            phot.ensureUnitaryLength();

            if (waveResolved)
            {
                if (phot.waveIndex < -1 || phot.waveIndex >= numWaveNodes)
                    terminate(QString("Invalid photon wavelength index %1 in event %2").arg(phot.waveIndex).arg(CurrentEvent));
            }
            else phot.waveIndex = -1;

            Tracer->tracePhoton(phot);
        }
        if (!PhotFileHandler->finishEvent(CurrentEvent + 1 < SimSet.RunSet.EventTo))
            terminate(AErrorHub::getQError());

        doAfterEvent();
    }

    fSuccess = true;
}

// ---

int APhotonSimulator::getNumPhotonsThisBomb()
{
    int num = 0;

    const APhotonsPerBombSettings & PS = SimSet.BombSet.PhotonsPerBomb;
    switch (PS.Mode)
    {
    case APhotonsPerBombSettings::Constant :
        num = PS.FixedNumber;
        break;
    case APhotonsPerBombSettings::Uniform :
        num = RandomHub.uniform() * (PS.UniformMax - PS.UniformMin + 1) + PS.UniformMin;
        break;
    case APhotonsPerBombSettings::Normal :
        num = std::round( RandomHub.gauss(PS.NormalMean, PS.NormalSigma) );
        break;
    case APhotonsPerBombSettings::Custom :
        num = CustomHist->GetRandom();
        break;
    case APhotonsPerBombSettings::Poisson :
        num = RandomHub.poisson(PS.PoissonMean);
        break;
    }

    if (num < 0) num = 0;
    return num;
}

bool APhotonSimulator::simulateSingle()
{
    const double * r = SimSet.BombSet.SingleSettings.Position;
    ANodeRecord node(r[0], r[1], r[2]);
    doBeforeEvent();
    simulatePhotonBomb(node, true);
    doAfterEvent();
    return true;
}

bool APhotonSimulator::simulateGrid()
{
    const AGridSettings & ScanSet = SimSet.BombSet.GridSettings;

    double RegGridOrigin[3];
    RegGridOrigin[0] = ScanSet.X0;
    RegGridOrigin[1] = ScanSet.Y0;
    RegGridOrigin[2] = ScanSet.Z0;

    double RegGridStep[3][3]; //vector [axis] [step]
    int    RegGridNodes[3];
    bool   RegGridFlagPositive[3];

    for (int ic = 0; ic < 3; ic++)
    {
        const APhScanRecord & rec = ScanSet.ScanRecords[ic];
        if (rec.bEnabled)
        {
            RegGridStep[ic][0] = rec.DX;
            RegGridStep[ic][1] = rec.DY;
            RegGridStep[ic][2] = rec.DZ;
            RegGridNodes[ic]   = rec.Nodes;
            RegGridFlagPositive[ic] = rec.bBiDirect;
        }
        else
        {
            RegGridStep[ic][0] = 0;
            RegGridStep[ic][1] = 0;
            RegGridStep[ic][2] = 0;
            RegGridNodes[ic] = 1; //1 is disabled axis
            RegGridFlagPositive[ic] = true;
        }
    }

    ANodeRecord node(0, 0, 0);
    CurrentEvent = -1;
    EventsDone = 0;
    int iAxis[3];
    for (iAxis[0]=0; iAxis[0]<RegGridNodes[0]; iAxis[0]++)
        for (iAxis[1]=0; iAxis[1]<RegGridNodes[1]; iAxis[1]++)
            for (iAxis[2]=0; iAxis[2]<RegGridNodes[2]; iAxis[2]++)  //iAxis - counters along the axes!!!
            {
                CurrentEvent++;
                if (CurrentEvent < SimSet.RunSet.EventFrom) continue;
                if (CurrentEvent >= SimSet.RunSet.EventTo) return true;

                for (int i = 0; i < 3; i++) node.R[i] = RegGridOrigin[i];
                //shift from the origin
                for (int axis = 0; axis < 3; axis++)
                {
                    double ioffset = 0;
                    if (!RegGridFlagPositive[axis]) ioffset = -0.5*( RegGridNodes[axis] - 1 );
                    for (int i = 0; i < 3; i++) node.R[i] += (ioffset + iAxis[axis]) * RegGridStep[axis][i];
                }

                doBeforeEvent();
                simulatePhotonBomb(node, true);
                doAfterEvent();
            }

    return true;
}

bool APhotonSimulator::simulateFlood()
{
    const AFloodSettings              & FloodSet = SimSet.BombSet.FloodSettings;
    const APhotonBombAdvancedSettings & AdvSet   = SimSet.BombSet.AdvancedSettings;

    ANodeRecord node(0, 0, 0);
    for (CurrentEvent = SimSet.RunSet.EventFrom; CurrentEvent < SimSet.RunSet.EventTo; CurrentEvent++)
    {
        int Watchdog = AdvSet.MaxNodeAttempts;
        while (true)
        {
            if (!FloodSet.generatePosition(node.R))
            {
                AErrorHub::addError("Flood: failed to generate a position");
                return false;
            }

            if ( (AdvSet.bOnlyVolume   && !isInsideLimitingVolume(node.R)) ||
                 (AdvSet.bOnlyMaterial && !isInsideLimitingMaterial(node.R)) )
            {
                Watchdog--;
                if (Watchdog < 0)
                {
                    AErrorHub::addError("Failed to generate a point inside the limiting volume/material!");
                    return false;
                }
                continue;
            }

            break; // acceptable position
        }

        doBeforeEvent();
        simulatePhotonBomb(node, true);
        doAfterEvent();
    }
    return true;
}

bool APhotonSimulator::isInsideLimitingVolume(const double * r)
{
    TGeoNode * node = AGeometryHub::getInstance().GeoManager->FindNode(r[0], r[1], r[2]);
    if (!node) return false;
    return (node->GetVolume() && node->GetVolume()->GetName() == LimitToVolume);
}

bool APhotonSimulator::isInsideLimitingMaterial(const double *r)
{
    TGeoNode * node = AGeometryHub::getInstance().GeoManager->FindNode(r[0], r[1], r[2]);
    if (!node) return false;
    return (node->GetVolume() && node->GetVolume()->GetMaterial()->GetIndex() == LimitToMaterial);
}

bool APhotonSimulator::simulateBombsFromFile()
{
    ABombFileSettings & nfs = SimSet.BombSet.BombFileSettings;
    nfs.FileName = WorkingDir + '/' + nfs.FileName;

    APhotonBombFileHandler fh(nfs);
    if (!fh.init(SimSet.RunSet.EventFrom))
        terminate(AErrorHub::getQError());

    ANodeRecord node;
    EventsDone = 0;
    for (CurrentEvent = SimSet.RunSet.EventFrom; CurrentEvent < SimSet.RunSet.EventTo; CurrentEvent++)
    {
        doBeforeEvent();
        while (fh.readNextRecordSameEvent(node))
        {
            const bool overrideNumPhot = (node.NumPhot == -1);
            simulatePhotonBomb(node, overrideNumPhot);
        }
        if (!fh.finishEvent(CurrentEvent + 1 < SimSet.RunSet.EventTo))
            terminate(AErrorHub::getQError());
        doAfterEvent();
    }

    return true;
}

/*
    eventCurrent = 0;
    double updateFactor = 100.0 / (eventEnd - eventBegin);

    const QString FileName = PhotSimSettings.CustomNodeSettings.FileName;
    QFile file(FileName);
    if (!file.open(QIODevice::ReadOnly | QFile::Text))
    {
        ErrorString = "Cannot open file " + FileName;
        return false;
    }
    QTextStream in(&file);

    OneEvent->clearHits();

    for (int iEvent = -1; iEvent < eventEnd; iEvent++)
    {
        while (!in.atEnd())
        {
            if (fStopRequested)
            {
                in.flush();
                file.close();
                return false;
            }

            QString line = in.readLine().simplified();
            if (line.startsWith('#')) break; //next event in the next line of the file

            if (iEvent < eventBegin) continue;

            QStringList sl = line.split(' ', QString::SkipEmptyParts);
            if (sl.size() < 8)
            {
                ErrorString = "Format error in the file with photon records";
                file.close();
                return false;
            }

            APhoton p;
            p.r[0]      = sl.at(0).toDouble();
            p.r[1]      = sl.at(1).toDouble();
            p.r[2]      = sl.at(2).toDouble();
            p.v[0]      = sl.at(3).toDouble();
            p.v[1]      = sl.at(4).toDouble();
            p.v[2]      = sl.at(5).toDouble();
            p.waveIndex = sl.at(6).toInt();
            p.time      = sl.at(7).toDouble();

            p.scint_type = 0;
            p.SimStat    = OneEvent->SimStat;

            if (p.waveIndex < -1 || p.waveIndex >= GenSimSettings.WaveNodes) p.waveIndex = -1;

            photonTracker->TracePhoton(&p);
        }

        if (iEvent < eventBegin) continue;

        OneEvent->HitsToSignal();
        dataHub->Events.append(OneEvent->PMsignals);
        if (GenSimSettings.fTimeResolved)
            dataHub->TimedEvents.append(OneEvent->TimedPMsignals);

        AScanRecord * sr = new AScanRecord();
        sr->Points.Reinitialize(0);
        sr->ScintType = 0;
        dataHub->Scan.append(sr);

        OneEvent->clearHits();
        progress = eventCurrent * updateFactor;
        eventCurrent++;
    }
*/

// ---

#ifdef USE_MERCURY
#include "alightresponsehub.h"
#endif

void APhotonSimulator::loadConfig()
{
    AErrorHub::clear();

    QJsonObject json;
    jstools::loadJsonFromFile(json, WorkingDir + "/" + ConfigFN);

    // this block was the last!
    QString Error = APhotonSimHub::getInstance().readFromJson(json);
    if (!Error.isEmpty()) terminate(Error);
    LOG << "Loaded sim  settings. Simulation type: " << (int)SimSet.SimType << "\n";
    LOG.flush();

    Error = AMaterialHub::getInstance().readFromJson(json);
    if (!Error.isEmpty()) terminate(Error);
    LOG << "Loaded materials: " << AMaterialHub::getInstance().countMaterials() << '\n';
    LOG.flush();

    Error = AInterfaceRuleHub::getInstance().readFromJson(json);
    if (!Error.isEmpty()) terminate(Error);
    Error = AInterfaceRuleHub::getInstance().checkAll();
    if (!Error.isEmpty()) terminate(Error);
    LOG << "Loaded optical rules" << '\n';
    LOG.flush();

    // Load sensor models and custom assignments before geometry registers physical sensors.
    Error = ASensorHub::getInstance().readFromJson(json);
    if (!Error.isEmpty()) terminate(Error);
    LOG << "Loaded sensor hub. Defined models: " << ASensorHub::getInstance().countModels() << '\n';
    LOG.flush();

    Error = AGeometryHub::getInstance().readFromJson(json);
    if (!Error.isEmpty()) terminate(Error);
    if (AErrorHub::isError()) terminate(AErrorHub::getQError()); // !!!*** apply to all methods here
    Error = ASensorHub::getConstInstance().checkModelReferences();
    if (!Error.isEmpty()) terminate(Error);
    Error = ASensorHub::getConstInstance().checkCustomAssignmentSize();
    if (!Error.isEmpty()) terminate(Error);
    Error = AInterfaceRuleHub::getConstInstance().checkVolumeRuleNames();
    if (!Error.isEmpty()) terminate(Error);
    LOG << "Geometry loaded\n";
    LOG << "World: " << AGeometryHub::getInstance().World << "\n";
    LOG << "GeoManager: " << AGeometryHub::getInstance().GeoManager << "\n";
    LOG << "Registered physical sensors: " << ASensorHub::getInstance().countSensors() << '\n';
    LOG.flush();

    Error = APhotonFunctionalHub::getInstance().readFromJson(json);
    if (!Error.isEmpty()) terminate(Error);
    LOG << "Loaded photon tunnel hub.";// Defined models: " << ASensorHub::getInstance().countModels() << " Defined sensors:" << ASensorHub::getInstance().countSensors() << '\n';
    bool ok = APhotonFunctionalHub::getInstance().updateRuntimeProperties();
    if (!ok) terminate(AErrorHub::getQError());
    LOG.flush();

#ifdef USE_MERCURY
    Error = ALightResponseHub::getInstance().readFromJson(json);
    if (!Error.isEmpty()) terminate(Error);
    LOG << "Loaded response hub.";
    LOG.flush();
#endif

    // check model, check sensor count in the model, check LRF_photonsPerNode != 0   !!!***
}

void APhotonSimulator::doBeforeEvent()
{
    Event->clearHits();
    saveEventMarker();
}

void APhotonSimulator::doAfterEvent()
{
    if (SimSet.RunSet.SaveSensorSignals) saveSensorHits();
    EventsDone++;
    reportProgress();
}

void APhotonSimulator::simulatePhotonBomb(ANodeRecord & node, bool overrideNumPhotons)
{
    const APhotonBombAdvancedSettings & AdvSet = SimSet.BombSet.AdvancedSettings;
    if ( (AdvSet.bOnlyVolume   && !isInsideLimitingVolume(node.R)) ||
         (AdvSet.bOnlyMaterial && !isInsideLimitingMaterial(node.R)) )
    {
        node.NumPhot = 0; // outside of the limiting volume/material
    }
    else
    {
        if (overrideNumPhotons) node.NumPhot = getNumPhotonsThisBomb();
    }

    if (SimSet.PrimaryScint)   generateAndTracePhotons_primary(node);
    if (SimSet.SecondaryScint) generateAndTracePhotons_secondary(node);

    if (SimSet.RunSet.SavePhotonBombs) savePhotonBomb(node);
}

void APhotonSimulator::generateAndTracePhotons_primary(const ANodeRecord & node)
{
    if (SimSet.OptSet.TracingMode == APhotOptSettings::LRF)
    {
        Event->generateHitsForLrfMode(node.NumPhot, node.R);
        return;
    }

    const APhGenOverrideSettings & PhGenOverSet = SimSet.PhGenOverrideSet;

    for (int i = 0; i < 3; i++) Photon.r[i] = node.R[i];

    // Material at the emission position
    int MatIndex = 0;
    TGeoNavigator * navigator = AGeometryHub::getInstance().GeoManager->GetCurrentNavigator();
    TGeoNode * GeoNode = navigator->FindNode(Photon.r[0], Photon.r[1], Photon.r[2]);
    if (GeoNode) MatIndex = GeoNode->GetVolume()->GetMaterial()->GetIndex();
    else
    {
        MatIndex = AGeometryHub::getInstance().Top->GetMaterial()->GetIndex(); //get material of the world
        qWarning() << "Node not found when generating photons, using material of the world";
    }

    for (int i = 0; i < node.NumPhot; i++)
    {
        PhotonGenerator->generateDirection(Photon);
        PhotonGenerator->generateWave(Photon, MatIndex);

        Photon.time = node.Time;
        PhotonGenerator->generateTime(Photon, MatIndex);

        Tracer->tracePhoton(Photon);
    }
}

void APhotonSimulator::generateAndTracePhotons_secondary(ANodeRecord & node)
{
    TGeoManager * GeoManager = AGeometryHub::getInstance().GeoManager;
    const AMaterialHub & MatHub = AMaterialHub::getConstInstance();

    GeoManager->SetCurrentPoint(node.R);
    TGeoNode * geoNode = GeoManager->FindNode();
    if (!geoNode) return;

    double timeOffset = node.Time;

    //field is always in z direction, electrons drift up!
    GeoManager->SetCurrentDirection(0, 0, 1.0);  //up

    bool foundSecondaryScint = true;
    const char * marker = GeoManager->GetCurrentVolume()->GetTitle();
    while (marker[0] != '2')
    {
        //drifting up until entered secondary scintillator (marker[0] == '2') or the position is outside of the defined geometry
        const int thisMatIndex = GeoManager->GetCurrentVolume()->GetMaterial()->GetIndex();

        GeoManager->FindNextBoundaryAndStep();
        if (GeoManager->IsOutside())
        {
            foundSecondaryScint = false;
            break;
        }

        const double step = GeoManager->GetStep();
        const double driftSpeed = MatHub.getDriftSpeed(thisMatIndex);
        if (driftSpeed != 0)
        {
            timeOffset += step / driftSpeed;
            //const double sigmaTime  = MatHub.getDiffusionSigmaTime(thisMatIndex, step);
            //timeOffset += RandomHub.gauss(0, sigmaTime);
        }

        marker = GeoManager->GetCurrentVolume()->GetTitle();
    }
    if (!foundSecondaryScint) return; // Sec scint not found

    const int    MatIndexSecScint = GeoManager->GetCurrentVolume()->GetMaterial()->GetIndex();
    const double Zstart = GeoManager->GetCurrentPoint()[2];

    GeoManager->FindNextBoundary();
    const double Zspan = GeoManager->GetStep();

    //generate photons
    Photon.SecondaryScint = true;
    Photon.r[0] = node.R[0];
    Photon.r[1] = node.R[1];

    const double driftSpeed = MatHub.getDriftSpeed(MatIndexSecScint);

    for (int iPh = 0; iPh < node.NumPhot; iPh++)
    {
        //random z inside this secondary scintillator
        const double z = Zspan * RandomHub.uniform();
        Photon.r[2] = Zstart + z;
        Photon.time = timeOffset;
        if (driftSpeed != 0)
        {
            Photon.time += z / driftSpeed;
            //const double sigmaTime  = MatHub.getDiffusionSigmaTime(MatIndexSecScint, z);
            //Photon.time += RandomHub.gauss(0, sigmaTime);
        }

        PhotonGenerator->generateDirection(Photon);
        PhotonGenerator->generateWave(Photon, MatIndexSecScint);
        PhotonGenerator->generateTime(Photon, MatIndexSecScint);

        Tracer->tracePhoton(Photon);
    }
}

void APhotonSimulator::terminate(const QString & reason)
{
    LOG << reason;

    std::cout << "$$>" << reason.toLatin1().data() << std::endl; // will flush
    generateReceipt(reason);

    exit(1);
}

void APhotonSimulator::generateReceipt(const QString & optionalError)
{
    QJsonObject receipt;

    bool bSuccess = optionalError.isEmpty();
    receipt["Success"] = bSuccess;
    if (!bSuccess) receipt["Error"] = optionalError;

    const QString fileName = WorkingDir + "/" + SimSet.RunSet.FileNameReceipt;
    if (!jstools::saveJsonToFile(receipt, fileName))
    {
        const QString reason = "Cannot save optical worker receipt: " + fileName;
        LOG << reason;
        std::cout << "$$>" << reason.toLatin1().data() << std::endl;
        exit(1); // Do not call terminate(): it attempts to write a receipt again.
    }
}

#ifdef USE_MERCURY
#include "lrmodel.h"
#endif
void APhotonSimulator::checkReadyForLrfMode()
{
#ifdef USE_MERCURY
    ALightResponseHub & LRHub = ALightResponseHub::getInstance();
    if (!LRHub.Model) terminate("Light response model not provided");

    const ASensorHub & SensHub = ASensorHub::getConstInstance();
    if (LRHub.Model->GetSensorCount() != SensHub.countSensors()) terminate("Light response model has inconsistent number of sensors");

    if (SimSet.OptSet.LRF_photonsPerNode == 0) terminate("LRF_photonsPerNode parameter cannot be zero");
#else
    terminate("LRF-based simulation mode enabled, but Ants3 was compiled witout Mercury library");
#endif
}
