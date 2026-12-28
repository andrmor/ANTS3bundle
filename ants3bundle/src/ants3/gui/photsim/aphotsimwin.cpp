#include "aphotsimwin.h"
#include "afloodtestdialog.h"
#include "ageometryhub.h"
#include "aphotonsimhub.h"
#include "amonitorhub.h"
#include "amonitor.h"
#include "a3global.h"
#include "aphotonsimmanager.h"
#include "aphotonsimsettings.h"
#include "ui_aphotsimwin.h"
#include "aconfig.h"
#include "ajsontools.h"
#include "guitools.h"
#include "agraphbuilder.h"
#include "adispatcherinterface.h"
#include "aerrorhub.h"
#include "adepositionfilehandler.h"
#include "asensordrawwidget.h"
#include "asensorhub.h"
#include "aphotonbombfilehandler.h"
#include "anoderecord.h"
#include "aphotonhistorylog.h"
#include "aphotonloghandler.h"
#include "aphotonlogsettingsform.h"
#include "asensorsignalarray.h"
#include "aonelinetextedit.h"
#include "ageobasedelegate.h"

#ifdef USE_MERCURY
#include "alightresponsehub.h"
#include "alrfmouseexplorer.h"
#endif

#include <QDebug>
#include <QLabel>
#include <QFileDialog>
#include <QFile>
#include <QTextStream>
#include <QVBoxLayout>
#include <QTabWidget>
#include <QStackedWidget>

#include "TObject.h"
#include "TH1D.h"
#include "TH2D.h"
#include "TGraph.h"
#include "TGeoManager.h"
#include "TVirtualGeoTrack.h"
#include "TGeoTrack.h"

APhotSimWin::APhotSimWin(QWidget * parent) :
    AGuiWindow("PhotSim", parent),
    SimSet(APhotonSimHub::getInstance().Settings),
    MonitorHub(AMonitorHub::getConstInstance()),
    ui(new Ui::APhotSimWin)
{
    ui->setupUi(this);

    SignalsFileSettings = new AFileSettingsBase();
    SignalsFileHandler  = new AFileHandlerBase(*SignalsFileSettings);

    BombFileSettings = new ABombFileSettings();
    BombFileHandler  = new APhotonBombFileHandler(*BombFileSettings);

    ADispatcherInterface & Dispatcher = ADispatcherInterface::getInstance();
    connect(&Dispatcher, &ADispatcherInterface::updateProgress, this, &APhotSimWin::onProgressReceived);

    APhotonSimManager & SimMan = APhotonSimManager::getInstance(); // make a class ref here !!!***
    connect(&SimMan, &APhotonSimManager::requestUpdateResultsGUI, this, &APhotSimWin::showSimulationResults);

    QList<QPushButton*> listDummyButtons = findChildren<QPushButton*>();
    for (QPushButton * pb : qAsConst(listDummyButtons))
        if (pb->objectName().startsWith("pbd"))
            pb->setVisible(false);

    QDoubleValidator * doubVal = new QDoubleValidator(this);
    QList<QLineEdit*> listLineEdits = findChildren<QLineEdit*>();
    for (QLineEdit * le : qAsConst(listLineEdits))
        if (le->objectName().startsWith("led"))
            le->setValidator(doubVal);

    ui->cbSensorsAll->setChecked(true);
    ui->cbRandomSeed->setChecked(true);

    ui->pbUpdateSensorIndication->setVisible(false);

    YellowCircle = guitools::createColorCirclePixmap({15,15}, Qt::yellow);
    ui->labAdvancedBombOn->setPixmap(YellowCircle);
    ui->labAdvancedModeEnabled->setPixmap(YellowCircle);
    ui->labPhotonsPerBombWarning->setPixmap(YellowCircle); ui->labPhotonsPerBombWarning->setVisible(false);

    gvSensors = new ASensorDrawWidget(this);
    QVBoxLayout * lV = new QVBoxLayout(ui->frSensorDraw);
    lV->setContentsMargins(2,2,2,2);
    lV->addWidget(gvSensors);

    LogForm = new APhotonLogSettingsForm();
    ui->verticalLayout_Log->insertWidget(4, LogForm);
    connect(ui->cbLogAdditionalFilters, &QCheckBox::toggled, LogForm, &APhotonLogSettingsForm::setVisible);
    LogForm->setVisible(ui->cbLogAdditionalFilters->isChecked());
    //LogForm->setNumber(100);
    LogForm->setNumberInvisible();

    ui->frLRF->setVisible(false);
    ui->labNoMercury->setVisible(false);
    ui->frLimitBombPosition->setVisible(ui->cobNodeGenerationMode->currentIndex() != 0);
    setupFloodGui();

    on_cbSecondAxis_toggled(ui->cbSecondAxis->isChecked());
    on_cbThirdAxis_toggled(ui->cbThirdAxis->isChecked());

    updateSettingsYellowWarnings();

    updateGui();
}

APhotSimWin::~APhotSimWin()
{
    delete ui;

    // !!!*** delete dynamic members!
}

void APhotSimWin::writeToJson(QJsonObject & json) const
{
    json["AutoLoadAllResults"] = ui->cbAutoLoadResults->isChecked();
    json["FloodTester"] = FloodTester ? FloodTester->writeToJson() : FloodTesterSettings;

    // Seed
    {
        QJsonObject js;
            js["Random"] = ui->cbRandomSeed->isChecked();
            js["FixedSeed"] = ui->sbSeed->value();
        json["Seed"] = js;
    }

    // Sensor groups
    {
        QJsonObject js;
            js["AllEnabled"] = ui->cbSensorsAll->isChecked();
            js["G1Enabled"]  = ui->cbSensorsG1->isChecked();
            js["G2Enabled"]  = ui->cbSensorsG2->isChecked();
            js["G3Enabled"]  = ui->cbSensorsG3->isChecked();
            js["G1"] = ui->leSensorsG1->text();
            js["G2"] = ui->leSensorsG2->text();
            js["G3"] = ui->leSensorsG3->text();
        json["SensorGroups"] = js;
    }

    // Track properties
    {
        QJsonObject js;
        A3Global::getInstance().CurrentTrackVisAttributes.writeToJson_photons(js);
        json["PhotonTrackAttributes"] = js;
    }

    // SensorTable
    {
        QJsonObject js;
            js["ColumnNumber"] = ui->sbSensorTableColumns->value();
            js["Swap"] = ui->cbSensorTableSwap->isChecked();
            js["HideIndex"] = ui->cbSensorTableHideIndex->isChecked();
        json["SensorTable"] = js;
    }
}

void APhotSimWin::readFromJson(const QJsonObject & json)
{
    FloodTesterSettings = json.value("FloodTester").toObject();
    if (FloodTester) FloodTester->readFromJson(FloodTesterSettings);

    bool ok, flag;
    int i;
    QString str;

    ok = jstools::parseJson(json, "AutoLoadAllResults", flag);
    if (ok) ui->cbAutoLoadResults->setChecked(flag);

    // Seed
    {
        QJsonObject js;
        ok = jstools::parseJson(json, "Seed", js);
        if (ok)
        {
            jstools::parseJson(js, "Random", ok); ui->cbRandomSeed->setChecked(ok);
            jstools::parseJson(js, "FixedSeed", i); ui->sbSeed->setValue(i);
        }
    }

    // Sensor groups
    {
        QJsonObject js;
        ok = jstools::parseJson(json, "SensorGroups", js);
        if (ok)
        {
            jstools::parseJson(js, "G1Enabled",  flag); ui->cbSensorsG1->setChecked(flag);
            jstools::parseJson(js, "G2Enabled",  flag); ui->cbSensorsG2->setChecked(flag);
            jstools::parseJson(js, "G3Enabled",  flag); ui->cbSensorsG3->setChecked(flag);
            jstools::parseJson(js, "AllEnabled", flag); ui->cbSensorsAll->setChecked(flag); // should be after the other G#

            jstools::parseJson(js, "G1", str); ui->leSensorsG1->setText(str);
            jstools::parseJson(js, "G2", str); ui->leSensorsG2->setText(str);
            jstools::parseJson(js, "G3", str); ui->leSensorsG3->setText(str);
        }
    }

    // Track properties
    {
        QJsonObject js;
        bool ok = jstools::parseJson(json, "PhotonTrackAttributes", js);
        if (ok) A3Global::getInstance().CurrentTrackVisAttributes.readFromJson_photons(js);
    }

    // SensorTable
    {
        QJsonObject js;
        bool ok = jstools::parseJson(json, "SensorTable", js);
        if (ok)
        {
            int num = 1.0;
            jstools::parseJson(js, "ColumnNumber", num); ui->sbSensorTableColumns->setValue(num);
            bool bSwap = false;
            jstools::parseJson(js, "Swap", bSwap); ui->cbSensorTableSwap->setChecked(bSwap);
            bool bHide = false;
            jstools::parseJson(js, "HideIndex", bHide); ui->cbSensorTableHideIndex->setChecked(bHide);
        }
    }
}

void APhotSimWin::onNewConfigStartedInGui()
{
    FloodTesterSettings = QJsonObject();
    if (FloodTester) FloodTester->readFromJson(FloodTesterSettings);
    ui->cbRandomSeed->setChecked(true);
    ui->sbSeed->setValue(1000);
}

void APhotSimWin::updateGui()
{
    int index;
    switch (SimSet.SimType)
    {
    default:
        qWarning() << "Invalid sim type option!";
    case EPhotSimType::PhotonBombs       : index = 0; break;
    case EPhotSimType::FromEnergyDepo    : index = 1; break;
    case EPhotSimType::IndividualPhotons : index = 2; break;
    }
    ui->cobSimType->setCurrentIndex(index);

    updatePhotBombGui();
    updateDepoGui();
    updateBombFileGui();
    updatePhotonFileGui();

    updateMonitorGui();

    updateGeneralSettingsGui();

    for (AOneLineTextEdit * le : {ui->ledSingleX, ui->ledSingleY, ui->ledSingleZ,
                                  ui->ledFloodCenterX, ui->ledFloodCenterY, ui->ledFloodCenterZ,
                                  ui->ledFloodSizeX, ui->ledFloodSizeY, ui->ledFloodSizeZ,
                                  ui->ledFloodOuterDiameter, ui->ledFloodInnerDiameter, ui->ledFloodLength,
                                  ui->ledFloodOuterDiameterS, ui->ledFloodInnerDiameterS,
                                  ui->ledOriginX, ui->ledOriginY, ui->ledOriginZ,
                                  ui->led0X, ui->led0Y, ui->led0Z,
                                  ui->led1X, ui->led1Y, ui->led1Z,
                                  ui->led2X, ui->led2Y, ui->led2Z})
        AGeoBaseDelegate::configureHighligherAndCompleter(le);
    for (const AFloodProfileUi & r : FloodProfileUis)
        for (AOneLineTextEdit * le : {r.ledLambda, r.ledMean, r.ledSigma})
            if (le) AGeoBaseDelegate::configureHighligherAndCompleter(le);
}

void APhotSimWin::updatePhotBombGui()
{
    const APhotonsPerBombSettings & PS = SimSet.BombSet.PhotonsPerBomb;
    {
        int index;
        switch (PS.Mode)
        {
        default:
        case APhotonsPerBombSettings::Constant : index = 0; break;
        case APhotonsPerBombSettings::Poisson  : index = 1; break;
        case APhotonsPerBombSettings::Uniform  : index = 2; break;
        case APhotonsPerBombSettings::Normal   : index = 3; break;
        case APhotonsPerBombSettings::Custom   : index = 4; break;
        }
        ui->cobNumPhotonsMode->setCurrentIndex(index);

        ui->sbNumPhotons->setValue(PS.FixedNumber);
        ui->ledPoissonMean->setText( QString::number(PS.PoissonMean) );
        ui->sbNumMin->setValue(PS.UniformMin);
        ui->sbNumMax->setValue(PS.UniformMax);
        ui->ledGaussMean->setText( QString::number(PS.NormalMean) );
        ui->ledGaussSigma->setText( QString::number(PS.NormalSigma) );

        bool haveDist = !PS.CustomDist.empty();
        ui->pbNumDistShow->setEnabled(haveDist);
        ui->pbNumDistDelete->setEnabled(haveDist);
    }

    {
        int index;
        switch (SimSet.BombSet.GenerationMode)
        {
        default:
        case EBombGen::Single : index = 0; break;
        case EBombGen::Grid   : index = 1; break;
        case EBombGen::Flood  : index = 2; break;
        case EBombGen::File   : index = 3; break;
        }
        ui->cobNodeGenerationMode->setCurrentIndex(index);
    }

    //Single
    const ASingleSettings & sset = SimSet.BombSet.SingleSettings;
        //ui->ledSingleX->setText(QString::number(sset.Position[0]));
    ui->ledSingleX->setText(sset.PositionStr[0].isEmpty() ? QString::number(sset.Position[0]) : sset.PositionStr[0]);
        //ui->ledSingleY->setText(QString::number(sset.Position[1]));
    ui->ledSingleY->setText(sset.PositionStr[1].isEmpty() ? QString::number(sset.Position[1]) : sset.PositionStr[1]);
        //ui->ledSingleZ->setText(QString::number(sset.Position[2]));
    ui->ledSingleZ->setText(sset.PositionStr[2].isEmpty() ? QString::number(sset.Position[2]) : sset.PositionStr[2]);

    //Grid
    const AGridSettings & g = SimSet.BombSet.GridSettings;
        //ui->ledOriginX->setText(QString::number(g.X0));
    ui->ledOriginX->setText(g.X0Str.isEmpty() ? QString::number(g.X0) : g.X0Str);
        //ui->ledOriginY->setText(QString::number(g.Y0));
    ui->ledOriginY->setText(g.Y0Str.isEmpty() ? QString::number(g.Y0) : g.Y0Str);
        //ui->ledOriginZ->setText(QString::number(g.Z0));
    ui->ledOriginZ->setText(g.Z0Str.isEmpty() ? QString::number(g.Z0) : g.Z0Str);
    ui->cbSecondAxis->setChecked(g.ScanRecords[1].bEnabled);
    ui->cbThirdAxis-> setChecked(g.ScanRecords[2].bEnabled);
    for (size_t i = 0; i < 3; i++)
    {
        AOneLineTextEdit *leDX, *leDY, *leDZ;
        QSpinBox  *sbNodes;
        QComboBox *cobBiDir;
        switch (i)
        {
        case 0: leDX = ui->led0X; leDY = ui->led0Y; leDZ = ui->led0Z; sbNodes = ui->sb0nodes; cobBiDir = ui->cob0dir; break;
        case 1: leDX = ui->led1X; leDY = ui->led1Y; leDZ = ui->led1Z; sbNodes = ui->sb1nodes; cobBiDir = ui->cob1dir; break;
        case 2: leDX = ui->led2X; leDY = ui->led2Y; leDZ = ui->led2Z; sbNodes = ui->sb2nodes; cobBiDir = ui->cob2dir; break;
        }
        const APhScanRecord & r = g.ScanRecords[i];
            //leDX->setText(QString::number(r.DX));
        leDX->setText(r.DXStr.isEmpty() ? QString::number(r.DX) : r.DXStr);
            //leDY->setText(QString::number(r.DY));
        leDY->setText(r.DYStr.isEmpty() ? QString::number(r.DY) : r.DYStr);
            //leDZ->setText(QString::number(r.DZ));
        leDZ->setText(r.DZStr.isEmpty() ? QString::number(r.DZ) : r.DZStr);
        sbNodes->setValue(r.Nodes);
        cobBiDir->setCurrentIndex(r.bBiDirect ? 1 : 0);
    }

    //Flood
    ui->sbFloodNumber->setValue(SimSet.BombSet.FloodSettings.Number);
    updateFloodGui();

    // skip node position by mat / volume
    const APhotonBombAdvancedSettings & skipNodeSettings = APhotonSimHub::getConstInstance().Settings.BombSet.AdvancedSettings;
    ui->cbSkipByVolume->setChecked(skipNodeSettings.bOnlyVolume);
    ui->leSkipOutsideVolume->setText(skipNodeSettings.Volume);
    ui->cbSkipByMaterial->setChecked(skipNodeSettings.bOnlyMaterial);
    ui->leSkipOutsideMaterial->setText(skipNodeSettings.Material);

    updateSettingsYellowWarnings();
}

void APhotSimWin::updateDepoGui()
{
    ui->leDepositionFile->setText(SimSet.DepoSet.FileName);
    ui->labDepositionFileFormat->setText(SimSet.DepoSet.getFormatName());

    QString strEvents = "--";
    if (SimSet.DepoSet.isValidated()) strEvents = QString::number(SimSet.DepoSet.NumEvents);
    ui->labDepositionEvents->setText(strEvents);
}

void APhotSimWin::updateBombFileGui()
{
    const ABombFileSettings & s = SimSet.BombSet.BombFileSettings;

    ui->leNodeFileName->setText(s.FileName);
    ui->labNodeFileFormat->setText(s.getFormatName());

    QString strEvents = "--";
    if (s.isValidated()) strEvents = QString::number(s.NumEvents);
    ui->labNodeFileEvents->setText(strEvents);
}

void APhotSimWin::updatePhotonFileGui()
{
    const APhotonFileSettings & s = SimSet.PhotFileSet;

    ui->leSinglePhotonsFile->setText(s.FileName);
    ui->labSinglePhotonsFileFormat->setText(s.getFormatName());

    QString strEvents = "--";
    if (s.isValidated()) strEvents = QString::number(s.NumEvents);
    ui->labSinglePhotonsEvents->setText(strEvents);
}

void APhotSimWin::updateGeneralSettingsGui()
{
    int index = 0;
    if      ( SimSet.PrimaryScint && !SimSet.SecondaryScint) index = 0;
    else if (!SimSet.PrimaryScint &&  SimSet.SecondaryScint) index = 1;
    else if ( SimSet.PrimaryScint &&  SimSet.SecondaryScint) index = 2;
    else
    {
        qWarning() << "Neither primary nor secondary scintillations were selected, defaulting to primary";
        index = 0;
    }
    ui->cobScintType->setCurrentIndex(index);

    ui->cbWaveResolved->setChecked(SimSet.WaveSet.Enabled);
    ui->fWaveOptions->setEnabled(SimSet.WaveSet.Enabled);
    ui->ledWaveFrom->setText(QString::number(SimSet.WaveSet.From));
    ui->ledWaveTo  ->setText(QString::number(SimSet.WaveSet.To));
    ui->ledWaveStep->setText(QString::number(SimSet.WaveSet.Step));
    ui->labWaveNodes->setText(QString::number(SimSet.WaveSet.countNodes()));

    ui->sbMaxNumbPhTransitions->setValue(SimSet.OptSet.MaxPhotonTransitions);
    index = 0;
    switch (SimSet.OptSet.TracingMode)
    {
    case APhotOptSettings::Normal :        index = 0; break;
    case APhotOptSettings::CheckQeBefore : index = 1; break;
    case APhotOptSettings::LRF :           index = 2; break;
    }
    ui->cobTracingMode->setCurrentIndex(index);

#ifdef USE_MERCURY
    ALightResponseHub & LRHub = ALightResponseHub::getInstance();

    bool modelIsReady = false;
    QString txtStatus = "Not ready";
    if (LRHub.Model)
    {
        // !!!*** check model is valid
        modelIsReady = true;
        txtStatus = "Ready";
    }
    ui->labLrModelStatus->setText(txtStatus);

    ui->pbShowLrmExplorer->setEnabled(modelIsReady);
    ui->pbShowLrfPlotter->setEnabled(modelIsReady);
    ui->sbLRM_photonsPerNode->setEnabled(modelIsReady);
    ui->ledLRF_photoElectrons->setEnabled(modelIsReady);

    ui->ledLRF_photoElectrons->setText(QString::number(SimSet.OptSet.LRF_photoElectrons));
    ui->sbLRM_photonsPerNode->setValue(SimSet.OptSet.LRF_photonsPerNode);

#endif
}

void APhotSimWin::on_pbdWave_clicked()
{
    if (ui->ledWaveStep->text().toDouble() <= 0)
    {
        updateGeneralSettingsGui();
        guitools::message("Step should be positive!", this);
        return;
    }

    if (ui->ledWaveFrom->text().toDouble() > ui->ledWaveTo  ->text().toDouble())
    {
        updateGeneralSettingsGui();
        guitools::message("'From' should not be larger than 'To'!", this);
        return;
    }

    storeGeneralSettings();
    updateGeneralSettingsGui();
}

void APhotSimWin::storeGeneralSettings()
{
    SimSet.WaveSet.Enabled = ui->cbWaveResolved->isChecked();
    SimSet.WaveSet.From    = ui->ledWaveFrom->text().toDouble();
    SimSet.WaveSet.To      = ui->ledWaveTo  ->text().toDouble();
    SimSet.WaveSet.Step    = ui->ledWaveStep->text().toDouble();
}

void APhotSimWin::disableInterface(bool flag)
{
    ui->pbConfigureOutput->setDisabled(flag);
    ui->pbSimulate->setDisabled(flag);

    ui->progbSim->setEnabled(flag);
    ui->pbAbort->setEnabled(flag);

    qApp->processEvents();
}

void APhotSimWin::onProgressReceived(double progress)
{
    if (!ui->progbSim->isEnabled()) return; // simulation is not running

    ui->progbSim->setValue(progress * 100.0);
}

void APhotSimWin::on_sbMaxNumbPhTransitions_editingFinished()
{
    SimSet.OptSet.MaxPhotonTransitions  = ui->sbMaxNumbPhTransitions->value();
}

void APhotSimWin::on_cobSimType_activated(int index)
{
    switch (index)
    {
    default:
        qWarning() << "Invalid sim type option!";
    case 0 : SimSet.SimType = EPhotSimType::PhotonBombs;       break;
    case 1 : SimSet.SimType = EPhotSimType::FromEnergyDepo;    break;
    case 2 : SimSet.SimType = EPhotSimType::IndividualPhotons; break;
    }
    if (SimSet.SimType == EPhotSimType::PhotonBombs)
    {
        AErrorHub::clear();
        SimSet.BombSet.updateGeoConstRelatedSimProperties();
        if (SimSet.BombSet.GenerationMode == EBombGen::Flood) updateFloodGui();
        if (AErrorHub::isError()) guitools::message(AErrorHub::getQError(), this);
    }
    emit photonSourcesChanged();
}

void APhotSimWin::on_cobNumPhotonsMode_activated(int index)
{
    APhotonsPerBombSettings & PS = SimSet.BombSet.PhotonsPerBomb;

    switch (index)
    {
    default:
    case 0: PS.Mode = APhotonsPerBombSettings::Constant; break;
    case 1: PS.Mode = APhotonsPerBombSettings::Poisson;  break;
    case 2: PS.Mode = APhotonsPerBombSettings::Uniform;  break;
    case 3: PS.Mode = APhotonsPerBombSettings::Normal;   break;
    case 4: PS.Mode = APhotonsPerBombSettings::Custom;   break;
    }
}

void APhotSimWin::on_cobNodeGenerationMode_activated(int index)
{
    switch (index)
    {
    default:
    case 0 : SimSet.BombSet.GenerationMode = EBombGen::Single; break;
    case 1 : SimSet.BombSet.GenerationMode = EBombGen::Grid;   break;
    case 2 : SimSet.BombSet.GenerationMode = EBombGen::Flood;  break;
    case 3 : SimSet.BombSet.GenerationMode = EBombGen::File;   break;
    }

    if (SimSet.SimType == EPhotSimType::PhotonBombs)
    {
        AErrorHub::clear();
        SimSet.BombSet.updateGeoConstRelatedSimProperties();
        if (SimSet.BombSet.GenerationMode == EBombGen::Flood) updateFloodGui();
        if (AErrorHub::isError()) guitools::message(AErrorHub::getQError(), this);
    }
    emit photonSourcesChanged();
}

void APhotSimWin::on_ledSingleX_editingFinished()
{
    double val = 0;
    QString str;
    AGeoBaseDelegate::processEditBox("single X position", ui->ledSingleX, val, str, this);
    ui->ledSingleX->updateTooltip();

    SimSet.BombSet.SingleSettings.Position[0]    = val;
    SimSet.BombSet.SingleSettings.PositionStr[0] = str;

    emit photonSourcesChanged();
}

void APhotSimWin::on_ledSingleY_editingFinished()
{
    double val = 0;
    QString str;
    AGeoBaseDelegate::processEditBox("single Y position", ui->ledSingleY, val, str, this);
    ui->ledSingleY->updateTooltip();

    SimSet.BombSet.SingleSettings.Position[1]    = val;
    SimSet.BombSet.SingleSettings.PositionStr[1] = str;

    emit photonSourcesChanged();
}

void APhotSimWin::on_ledSingleZ_editingFinished()
{
    double val = 0;
    QString str;
    AGeoBaseDelegate::processEditBox("single Z position", ui->ledSingleZ, val, str, this);
    ui->ledSingleZ->updateTooltip();

    SimSet.BombSet.SingleSettings.Position[2]    = val;
    SimSet.BombSet.SingleSettings.PositionStr[2] = str;

    emit photonSourcesChanged();
}

void APhotSimWin::on_pbSimulate_clicked()
{
    double seed = 0; // INT_MAX * ARandomHub::getInstance().uniform()
    if (!ui->cbRandomSeed->isChecked()) seed = ui->sbSeed->value();
    SimSet.RunSet.Seed = seed;

    A3Global::getInstance().saveConfig();
    AConfig::getInstance().save(A3Global::getInstance().QuicksaveDir + "/QuickSave0.json");

    ui->progbSim->setValue(0);
    disableInterface(true);
    qApp->processEvents();

    APhotonSimManager & SimMan = APhotonSimManager::getInstance();
    bool ok = SimMan.simulate();
    if (!ok)
    {
        ui->progbSim->setValue(0);

        if (!SimMan.isAborted())
        {
            guitools::message("Simulation error:\n" + AErrorHub::getQError(), this);
            if ( AErrorHub::getQError().contains("Exchange directory") ) emit requestConfigureExchangeDir();
        }
    }
    else
    {
        ui->progbSim->setValue(100);
    }

    disableInterface(false);

    TGeoManager * GeoManager = AGeometryHub::getInstance().GeoManager;
    GeoManager->ClearTracks();
    emit requestClearGeoMarkers(0);
    emit requestShowGeometry(false);

    if (ok) showSimulationResults();

    updateDepoGui(); // file was force-checked in this mode
}

void APhotSimWin::on_pbAbort_clicked()
{
    qApp->processEvents();

    APhotonSimManager & SimMan = APhotonSimManager::getInstance();
    SimMan.abort();

    disableInterface(false);

    //TGeoManager * GeoManager = AGeometryHub::getInstance().GeoManager;
    //GeoManager->ClearTracks();
    //emit requestClearGeoMarkers(0);
    //emit requestShowGeometry(false);
    //updateDepoGui(); // file was force-checked in this mode
}

void APhotSimWin::showSimulationResults()
{
    if (ui->cbAutoLoadResults->isChecked())
    {
        ui->leResultsWorkingDir->setText(SimSet.RunSet.OutputDirectory);

        on_pbLoadAllResults_clicked();

        /*
        if (SimSet.RunSet.SaveTracks)
        {
            ui->leTracksFile->setText(SimSet.RunSet.FileNameTracks);
            on_pbLoadAndShowTracks_clicked();
        }

        if (SimSet.RunSet.SaveMonitors)
        {
            ui->leMonitorsFileName->setText(SimSet.RunSet.FileNameMonitors);
            on_pbLoadMonitorsData_clicked();
        }

        if (SimSet.RunSet.SaveStatistics)
        {
            ui->leStatisticsFile->setText(SimSet.RunSet.FileNameStatistics);
            on_pbLoadAndShowStatistics_clicked();
        }

        if (SimSet.RunSet.SavePhotonBombs)
        {
            ui->leBombsFile->setText(SimSet.RunSet.FileNamePhotonBombs);
            on_pbShowBombsMultiple_clicked();
        }
        */
    }
}

void APhotSimWin::on_pbLoadAllResults_clicked()
{
    // !!!*** check logic - load only what was configured in sim!
    bFreshDataLoaded = true;
    ui->sbEvent->setValue(0);

    APhotSimRunSettings Set;

    ui->leStatisticsFile->setText(Set.FileNameStatistics);
    loadStatistics(true);

    ui->leMonitorsFileName->setText(Set.FileNameMonitors);
    loadMonitorsData(true);

    ui->leSensorSigFileName->setText(Set.FileNameSensorSignals);
    reshapeSensorSignalTable();
    showSensorSignals(true);
    gvSensors->resetViewport(); // not working if the widget was not yet drawn :(

    ui->leBombsFile->setText(Set.FileNamePhotonBombs);
    showBombsMultiple(false);

    ui->leTracksFile->setText(Set.FileNameTracks);
    loadAndShowTracks(true);

    ui->leLogFile->setText(Set.PhotonLogSet.FileName);
    delete LogHandler; LogHandler = nullptr;

    ui->pteLog->clear();
}

void APhotSimWin::reshapeSensorSignalTable()
{
    ui->twSensorTable->clear();

    const int numColumns = ui->sbSensorTableColumns->value();
    ui->twSensorTable->setColumnCount(numColumns);

    const int numSensors = ASensorHub::getConstInstance().countSensors();
    int numRows = numSensors / numColumns;
    if (numRows * numColumns < numSensors) numRows++;
    ui->twSensorTable->setRowCount(numRows);

    ui->twSensorTable->verticalHeader()->setVisible(false);
    ui->twSensorTable->horizontalHeader()->setVisible(false);
}

void APhotSimWin::on_sbSensorTableColumns_editingFinished()
{
    reshapeSensorSignalTable();
    showSensorSignals(false);
}

void APhotSimWin::on_cbSensorTableSwap_clicked()
{
    reshapeSensorSignalTable();
    showSensorSignals(false);
}

void APhotSimWin::on_cbSensorTableHideIndex_clicked()
{
    reshapeSensorSignalTable();
    showSensorSignals(false);
}

void APhotSimWin::on_pbUpdateSensorIndication_clicked()
{
    showSensorSignals(false);
}

void APhotSimWin::loadAllSensorSignals()
{
    qDebug() << "Loading sensor signals";
    SensorSignals.clear();
    SensorSignals.reserve(1000);

    QString name = ui->leSensorSigFileName->text();
    if (!name.contains('/')) name = ui->leResultsWorkingDir->text() + '/' + name;

    if (name.isEmpty())
    {
        guitools::message("File name for the sensor signal file is empty!", this);
        return;
    }

    if (SignalsFileSettings->FileName != name || !SignalsFileHandler->isInitialized())
    {
        SignalsFileSettings->clear();

        SignalsFileSettings->FileName = name;
        AErrorHub::clear();
        bool ok = SignalsFileHandler->init();
        if (!ok)
        {
            guitools::message(AErrorHub::getQError(), this);
            return;
        }
    }

    ASensorSignalArray ar;
    const int numSensors = ASensorHub::getConstInstance().countSensors();
    ar.Signals.resize(numSensors);

    AErrorHub::clear();
    int iEvent = 0;
    bool ok = SignalsFileHandler->gotoEvent(iEvent);
    if (!ok)
    {
        guitools::message(AErrorHub::getQError(), this);
        return;
    }

    ok = true;
    while (ok)
    {
        ok = SignalsFileHandler->readNextRecordSameEvent(ar);
        if (!ok)
        {
            guitools::message(AErrorHub::getQError(), this);
            return;
        }

        SensorSignals.push_back(ar.Signals);

        if (SignalsFileHandler->atEnd()) break;
        iEvent++;
        ok = SignalsFileHandler->gotoEvent(iEvent);
    }

    SignalsFileSettings->LastModified = QFileInfo(SignalsFileSettings->FileName).lastModified();
}

void APhotSimWin::on_pbSensorStatIndividual_clicked()
{
    QString name = ui->leSensorSigFileName->text();
    if (!name.contains('/')) name = ui->leResultsWorkingDir->text() + '/' + name;
    //qDebug() << SignalsFileSettings->FileName << name << SignalsFileSettings->LastModified << QFileInfo(SignalsFileSettings->FileName).lastModified();
    if (SignalsFileSettings->FileName != name || SignalsFileSettings->LastModified != QFileInfo(SignalsFileSettings->FileName).lastModified() || !SignalsFileHandler->isInitialized())
        loadAllSensorSignals();
    if (SensorSignals.empty()) return;

    int iSens = ui->sbSensorStatIndividual->value();
    if (iSens >= SensorSignals.front().size())
    {
        guitools::message("Invalid sensor index", this);
        return;
    }

    float max = 0;
    for (size_t iEvent = 0; iEvent < SensorSignals.size(); iEvent++)
        if (SensorSignals[iEvent][iSens] > max) max = SensorSignals[iEvent][iSens];

    TH1D * h = nullptr;
    if (max > 100)
        h = new TH1D("", "", 100,0,0);
    else
    {
        int imax = ceil(max) + 1;
        h = new TH1D("", "", imax,0,imax);
    }
    h->GetXaxis()->SetTitle( (QString("Signal of sensor #%0").arg(iSens)).toLatin1().data() );
    h->SetTitle( (QString("Sensor#%0").arg(iSens)).toLatin1().data() );
    for (size_t iEvent = 0; iEvent < SensorSignals.size(); iEvent++)
        h->Fill(SensorSignals[iEvent][iSens], 1);

    emit requestDraw(h, "hist", true, true);
}

void APhotSimWin::on_pbSensorStatGroup_clicked()
{
    QString name = ui->leSensorSigFileName->text();
    if (!name.contains('/')) name = ui->leResultsWorkingDir->text() + '/' + name;
    if (SignalsFileSettings->FileName != name || SignalsFileSettings->LastModified != QFileInfo(SignalsFileSettings->FileName).lastModified() || !SignalsFileHandler->isInitialized())
        loadAllSensorSignals();
    if (SensorSignals.empty()) return;

    std::vector<int> enabledSensors;
    fillListEnabledSensors(enabledSensors);

    const int numSensors = SensorSignals.front().size();

    float maxSum = 0;
    for (size_t iEvent = 0; iEvent < SensorSignals.size(); iEvent++)
    {
        double sum = 0;
        for (int iSensorIndex : enabledSensors)
            if (iSensorIndex < numSensors)
                sum += SensorSignals[iEvent][iSensorIndex];
        if (sum > maxSum) maxSum = sum;
    }

    TH1D * h = nullptr;
    if (maxSum > 100)
        h = new TH1D("", "", 100,0,0);
    else
    {
        int imax = ceil(maxSum) + 1;
        h = new TH1D("", "", imax,0,imax);
    }
    h->GetXaxis()->SetTitle("Sum signal");
    h->SetTitle("SensorSum");

    for (size_t iEvent = 0; iEvent < SensorSignals.size(); iEvent++)
    {
        double sum = 0;
        for (int iSensorIndex : enabledSensors)
            if (iSensorIndex < numSensors)
                sum += SensorSignals[iEvent][iSensorIndex];
        h->Fill(sum, 1);
    }

    emit requestDraw(h, "hist", true, true);
}

void APhotSimWin::on_sbFloodNumber_editingFinished()
{
    SimSet.BombSet.FloodSettings.Number = ui->sbFloodNumber->value();
}

void APhotSimWin::processGeoConstAwareEditFinished(AOneLineTextEdit * edit, QString & str, double & val, const QString & name, QWidget * parent)
{
    double doubleVal = 0;
    QString stringVal;
    AGeoBaseDelegate::processEditBox(name, edit, doubleVal, stringVal, parent);
    edit->updateTooltip();
    val = doubleVal;
    str = stringVal;

    emit photonSourcesChanged();
}

void APhotSimWin::updateSettingsYellowWarnings()
{
    const APhGenOverrideSettings & overrideSet = SimSet.PhGenOverrideSet;
    bool bAdvancedSettingsOn = (overrideSet.DirectionMode != APhGenOverrideSettings::Isotropic || overrideSet.bFixWave || overrideSet.bFixDecay);
    ui->labAdvancedBombOn->setVisible(bAdvancedSettingsOn);

    const APhotOptSettings & optSet = SimSet.OptSet;
    bool bAdvancedTracingOn = (optSet.TracingMode != APhotOptSettings::Normal);
    ui->labAdvancedModeEnabled->setVisible(bAdvancedTracingOn);
    const QString tracingTip = (optSet.TracingMode == APhotOptSettings::CheckQeBefore)
            ? "CheckQE: sensor signals and detected-photon distributions are preserved; "
              "transport counters, monitors, sensor entry logs, tracks and photon histories are biased. "
              "Use default tracing mode for unbiased transport scoring."
            : QString();
    ui->labAdvancedModeEnabled->setToolTip(tracingTip);
    ui->cobTracingMode->setToolTip(tracingTip);

    ui->twSignals->setTabIcon(0, (bAdvancedSettingsOn || bAdvancedTracingOn ? YellowCircle : QIcon()));
}

void APhotSimWin::on_sbNumPhotons_editingFinished()
{
    SimSet.BombSet.PhotonsPerBomb.FixedNumber = ui->sbNumPhotons->value();
}
void APhotSimWin::on_ledPoissonMean_editingFinished()
{
    SimSet.BombSet.PhotonsPerBomb.PoissonMean = ui->ledPoissonMean->text().toDouble();
}
void APhotSimWin::on_sbNumMin_editingFinished()
{
    SimSet.BombSet.PhotonsPerBomb.UniformMin = ui->sbNumMin->value();
}
void APhotSimWin::on_sbNumMax_editingFinished()
{
    SimSet.BombSet.PhotonsPerBomb.UniformMax = ui->sbNumMax->value();
}
void APhotSimWin::on_ledGaussSigma_editingFinished()
{
    SimSet.BombSet.PhotonsPerBomb.NormalSigma = ui->ledGaussSigma->text().toDouble();
}
void APhotSimWin::on_ledGaussMean_editingFinished()
{
    SimSet.BombSet.PhotonsPerBomb.NormalMean = ui->ledGaussMean->text().toDouble();
}
void APhotSimWin::on_pbNumDistShow_clicked()
{
    if (SimSet.BombSet.PhotonsPerBomb.CustomDist.empty()) return;

    TGraph * g = AGraphBuilder::graph(SimSet.BombSet.PhotonsPerBomb.CustomDist);
    AGraphBuilder::configure(g, "Number of photon per bomb",
                             "Number of photons", "",
                             2, 20, 1,
                             2, 1,  1);
    emit requestDraw(g, "APL", true, true);
}
#include "afiletools.h"
void APhotSimWin::on_pbNumDistLoad_clicked()
{
    QString fileName = guitools::dialogLoadFile(this, "Load distribution of photons per bomb", "Data files (*.dat *.txt);;All files (*.*)");
    if (fileName.isEmpty()) return;

    QString err = ftools::loadPairs(fileName, SimSet.BombSet.PhotonsPerBomb.CustomDist);
    if (!err.isEmpty())
    {
        guitools::message(err, this);
        return;
    }
    if (SimSet.BombSet.PhotonsPerBomb.CustomDist.empty())
    {
        guitools::message("There should be at least one point!", this);
        return;
    }
    // !!!*** assert positive values and increasing order
    updatePhotBombGui();
}
void APhotSimWin::on_pbNumDistDelete_clicked()
{
    SimSet.BombSet.PhotonsPerBomb.CustomDist.clear();
    updatePhotBombGui();
}

#include "aphotonsimoutputdialog.h"
void APhotSimWin::on_pbConfigureOutput_clicked()
{
    APhotonSimOutputDialog dialog(this);
    dialog.exec();
}

// ========================= RESULTS ========================

void APhotSimWin::on_pbSelectTracksFile_clicked()
{
    QString fileName = QFileDialog::getOpenFileName(this, "Select file with track data", SimSet.RunSet.OutputDirectory);
    if (!fileName.isEmpty()) ui->leTracksFile->setText(fileName);
}

void APhotSimWin::on_pbLoadAndShowTracks_clicked()
{
    loadAndShowTracks(false);
}

void APhotSimWin::loadAndShowTracks(bool suppressMessage, int selectedEvent)
{
    QString FileName = ui->leTracksFile->text();
    if (!FileName.contains('/')) FileName = ui->leResultsWorkingDir->text() + '/' + FileName;

    QFile file(FileName);
    if(!file.open(QIODevice::ReadOnly | QFile::Text))
    {
        if (!suppressMessage) guitools::message("Could not open: " + FileName, this);
        return;
    }

    TGeoManager * GeoManager = AGeometryHub::getInstance().GeoManager;
    GeoManager->ClearTracks();
    emit requestShowGeometry(); // can clear tracks now

    bool bSkipNextEvent = false;

    bool bSuppressNotHittingSensors = ui->cbSuppressTracksMissing->isChecked();
    bool bEnforceMaxNumTracks = ui->cbTracksMaxInVis->isChecked();
    int maxTracks = ui->sbmaxTracksInVis->value();
    const A3Global & GlobSet = A3Global::getConstInstance();

    int addedTracks = 0;
    QTextStream in(&file);
    while(!in.atEnd())
    {
        QString line = in.readLine();
        if (line.startsWith('#'))
        {
            if (selectedEvent == -1) continue;
            line.remove(0, 1);
            bool ok;
            int iEvent = line.toInt(&ok);
            if (!ok)
            {
                if (!suppressMessage) guitools::message("Invalid format of the file with tracks (event index corrupted):\n" + FileName, this);
                return;
            }
            if (iEvent < selectedEvent)
            {
                bSkipNextEvent = true;
                continue;
            }
            else bSkipNextEvent = false;
            if (iEvent > selectedEvent) break;
            continue;
        }

        if (bSkipNextEvent) continue;
        if (bEnforceMaxNumTracks && addedTracks > maxTracks) break;

        QJsonObject json = jstools::strToJson(line);
        QJsonArray ar;
        bool ok = jstools::parseJson(json, "P", ar);
        if (!ok)
        {
            guitools::message("Unknown file format!", this);
            return;
        }
        const bool bHit = (json.contains("h") ? true : false);
        const bool bSec = (json.contains("s") ? true : false);

        if (bSuppressNotHittingSensors && !bHit) continue;

        TGeoTrack * track = new TGeoTrack(1, 22);
        addedTracks++;
        GlobSet.CurrentTrackVisAttributes.applyToPhotonTrack(track, bSec, bHit);

        for (int iNode = 0; iNode < ar.size(); iNode++)
        {
            QJsonArray el = ar[iNode].toArray();
            if (el.size() < 3) continue;
            track->AddPoint(el[0].toDouble(), el[1].toDouble(), el[2].toDouble(), 0);
        }
        if (track->GetNpoints() > 1) GeoManager->AddTrack(track);
        else delete track;
    }

    emit requestShowTracks();
}

#include "astatisticshub.h"
void APhotSimWin::on_pbSelectStatisticsFile_clicked()
{
    QString fileName = QFileDialog::getOpenFileName(this, "Select file with photon statistics", SimSet.RunSet.OutputDirectory);
    if (!fileName.isEmpty()) ui->leStatisticsFile->setText(fileName);
}

void APhotSimWin::on_pbLoadAndShowStatistics_clicked()
{
    loadStatistics(false);
}

void APhotSimWin::loadStatistics(bool suppressMessage)
{
    QString FileName = ui->leStatisticsFile->text();
    if (!FileName.contains('/')) FileName = ui->leResultsWorkingDir->text() + '/' + FileName;

    QJsonObject json;
    bool ok = jstools::loadJsonFromFile(json, FileName);
    if (!ok)
    {
        if (!suppressMessage) guitools::message("Could not open: " + FileName, this);
        return;
    }

    APhotonStatistics & Stat = AStatisticsHub::getInstance().SimStat;
    Stat.readFromJson(json);

    const int sum = Stat.Absorbed + Stat.InterfaceRuleLoss + Stat.HitSensor + Stat.Escaped + Stat.LossOnGrid + Stat.TracingSkipped +
                    Stat.MaxTransitions + Stat.GeneratedOutside + Stat.MonitorKill + Stat.FunctionalKill;

    QString s;
    s = "Absorption (bulk): "      + QString::number(Stat.BulkAbsorption)       + "\n" +
        "Fresnel transmission: "   + QString::number(Stat.FresnelTransmitted)   + "\n" +
        "Fresnel reflection: "     + QString::number(Stat.FresnelReflected)     + "\n" +
        "InterfaceRule, loss: "    + QString::number(Stat.InterfaceRuleLoss)    + "\n" +
        "InterfaceRule, back: "    + QString::number(Stat.InterfaceRuleBack)    + "\n" +
        "InterfaceRule, forward: " + QString::number(Stat.InterfaceRuleForward) + "\n" +
        "Rayleigh: "               + QString::number(Stat.Rayleigh)             + "\n" +
        "Custom scatter: "         + QString::number(Stat.CustomScatter)        + "\n" +
        "Reemission (bulk): "      + QString::number(Stat.Reemission)           + "\n" +
        "Reemission (surface): "   + QString::number(Stat.SurfaceReemission)    + "\n";

    ui->ptePhotonProcesses->clear();
    ui->ptePhotonProcesses->appendPlainText(s);

    s = "Absorbed: "               + QString::number(Stat.Absorbed)             + "\n" +
        "Escaped world: "          + QString::number(Stat.Escaped)              + "\n" +
        "Generated outside world: "+ QString::number(Stat.GeneratedOutside)     + "\n" +
        "Hit sensor: "             + QString::number(Stat.HitSensor)            + "\n" +
        "InterfaceRule loss: "     + QString::number(Stat.InterfaceRuleLoss)    + "\n" +
        "Max transitions reached: "+ QString::number(Stat.MaxTransitions)       + "\n" +
        "Monitor kill: "           + QString::number(Stat.MonitorKill)          + "\n" +
        "Functional model kill: "  + QString::number(Stat.FunctionalKill)       + "\n" +
        "Grid navigation loss: "      + QString::number(Stat.LossOnGrid)           + "\n" +
        "Tracing skipped: "        + QString::number(Stat.TracingSkipped)       + "\n" +
        "---\n"
        "Sum of all above: "       + QString::number(sum);

    ui->pteEndOfLife->clear();
    ui->pteEndOfLife->appendPlainText(s);
}
void APhotSimWin::on_pbShowTransitionDistr_clicked()
{
    APhotonStatistics & Stat = AStatisticsHub::getInstance().SimStat;
    if (Stat.TransitionDistr)
        emit requestDraw(Stat.TransitionDistr, "hist", false, true);
}
#include "ajsontoolsroot.h"
#include "agraphbuilder.h"
void APhotSimWin::on_pbShowWaveDistr_clicked()
{
    APhotonStatistics & Stat = AStatisticsHub::getInstance().SimStat;
    const AWaveResSettings & WaveSet = APhotonSimHub::getConstInstance().Settings.WaveSet;

    if (!WaveSet.Enabled)
    {
        if (Stat.WaveDistr) emit requestDraw(Stat.WaveDistr, "hist", false, true);
        return;
    }

    if (Stat.WaveDistr)
    {
        std::vector<std::pair<double,double>> content;
        jstools::histToArray_lowerEdge(Stat.WaveDistr, content);
        WaveSet.toWavelength(content);
        TGraph * g = AGraphBuilder::graph(content);
        AGraphBuilder::configure(g, "Spectrum", "Wavelength, nm", "");
        emit requestDraw(g, "apl", true, true);
    }
}
void APhotSimWin::on_pbShowWaveDistr_customContextMenuRequested(const QPoint &)
{
    APhotonStatistics & Stat = AStatisticsHub::getInstance().SimStat;
    if (Stat.WaveDistr)
        emit requestDraw(Stat.WaveDistr, "hist", false, true);
}
void APhotSimWin::on_pbShowTimeDistr_clicked()
{
    APhotonStatistics & Stat = AStatisticsHub::getInstance().SimStat;
    if (Stat.TimeDistr)
        emit requestDraw(Stat.TimeDistr, "hist", false, true);
}
void APhotSimWin::on_pbShowAngleDistr_clicked()
{
    APhotonStatistics & Stat = AStatisticsHub::getInstance().SimStat;
    if (Stat.AngularDistr)
        emit requestDraw(Stat.AngularDistr, "hist", false, true);
}

// --- monitors ---

#include "amonitorhub.h"
#include "amonitor.h"

void APhotSimWin::on_pbChooseMonitorsFile_clicked()
{
    QString fileName = QFileDialog::getOpenFileName(this, "Select file with data recorded by monitors", SimSet.RunSet.OutputDirectory);
    if (!fileName.isEmpty()) ui->leMonitorsFileName->setText(fileName);
}

void APhotSimWin::on_pbLoadMonitorsData_clicked()
{
    loadMonitorsData(false);
}

void APhotSimWin::loadMonitorsData(bool suppressMessage)
{
    AMonitorHub & MonitorHub = AMonitorHub::getInstance();
    MonitorHub.clearData(AMonitorHub::Photon);

    QString FileName = ui->leMonitorsFileName->text();
    if (!FileName.contains('/')) FileName = ui->leResultsWorkingDir->text() + '/' + FileName;

    QJsonObject json;
    bool ok = jstools::loadJsonFromFile(json, FileName);
    if(!ok)
    {
        if (!suppressMessage) guitools::message("Could not open: " + FileName, this);
        return;
    }

    QString err = MonitorHub.appendDataFromJson(json, AMonitorHub::Photon);
    if (!err.isEmpty()) guitools::message(err, this);
    updateMonitorGui();
}

void APhotSimWin::updateMonitorGui()
{
    const int numMonitors = MonitorHub.countMonitors(AMonitorHub::Photon);
    ui->labNumMonitors->setText(QString::number(numMonitors));
    const int numWithHits = MonitorHub.countMonitorsWithHits(AMonitorHub::Photon);
    ui->labMonitorsWithHits->setText(QString::number(numWithHits));

    ui->frMonitors->setVisible(numMonitors != 0);

    if (numMonitors > 0)
    {
        const int oldNum = ui->cobMonitor->currentIndex();

        ui->cobMonitor->clear();
        for (int i = 0; i < numMonitors; i++)
            //ui->cobMonitor->addItem( QString("%1   index=%2").arg(MonitorHub.Monitors[i].Name).arg(i));
            ui->cobMonitor->addItem(MonitorHub.PhotonMonitors[i].Name);

        if (oldNum >-1 && oldNum < numMonitors)
        {
            ui->cobMonitor->setCurrentIndex(oldNum);
            ui->sbMonitorIndex->setValue(oldNum);
        }
        else
        {
            ui->cobMonitor->setCurrentIndex(0);
            ui->sbMonitorIndex->setValue(0);
        }

        const int imon = ui->cobMonitor->currentIndex();
        const AMonitor & Mon = *MonitorHub.PhotonMonitors[imon].Monitor;
        ui->leDetections->setText( QString::number(Mon.getHits()) );

        ui->pbMonitorShowXY->setEnabled(Mon.xy);
        ui->pbMonitorShowTime->setEnabled(Mon.time);
        ui->pbMonitorShowAngle->setEnabled(Mon.angle);
        ui->pbMonitorShowWaveIndex->setEnabled(Mon.wave);
        ui->pbMonitorShowWavelength->setEnabled(Mon.wave);
    }
}

void APhotSimWin::on_cobMonitor_activated(int)
{
    updateMonitorGui();
}

void APhotSimWin::on_sbMonitorIndex_editingFinished()
{
    int mon = ui->sbMonitorIndex->value();
    if (mon >= ui->cobMonitor->count()) mon = 0;
    ui->sbMonitorIndex->setValue(mon);
    if (mon < ui->cobMonitor->count()) ui->cobMonitor->setCurrentIndex(mon); //protection: can be empty
    updateMonitorGui();
}

void APhotSimWin::on_pbNextMonitor_clicked()
{
    int numMon = MonitorHub.countMonitors(AMonitorHub::Photon);
    if (numMon == 0) return;

    int iMon = ui->cobMonitor->currentIndex(); // can be -1 on start!
    int iMonStart = iMon;
    int hits = 0;
    do
    {
        iMon++;
        if (iMon >= numMon)
        {
            if (iMonStart == -1) return;
            iMon = 0;
        }
        if (iMon == iMonStart) return;
        hits = MonitorHub.PhotonMonitors[iMon].Monitor->getHits();
    }
    while (hits == 0);

    if (iMon < ui->cobMonitor->count()) ui->cobMonitor->setCurrentIndex(iMon);
    updateMonitorGui();
}

void APhotSimWin::on_pbMonitorShowAngle_clicked()
{
    const int numMonitors = MonitorHub.countMonitors(AMonitorHub::Photon);
    const int iMon = ui->cobMonitor->currentIndex();
    if (iMon >=0 && iMon < numMonitors)
    {
        TH1D * h = MonitorHub.PhotonMonitors[iMon].Monitor->angle;
        h->GetXaxis()->SetTitle("Angle of incidence, deg");
        emit requestDraw(h, "hist", false, true);
    }
}

void APhotSimWin::on_pbMonitorShowXY_clicked()
{
    const int numMonitors = MonitorHub.countMonitors(AMonitorHub::Photon);
    const int iMon = ui->cobMonitor->currentIndex();
    if (iMon >=0 && iMon < numMonitors)
    {
        TH2D * h = MonitorHub.PhotonMonitors[iMon].Monitor->xy;
        h->GetXaxis()->SetTitle("Local X, mm");
        h->GetYaxis()->SetTitle("Local Y, mm");
        emit requestDraw(h, "colz", false, true);
    }
}

void APhotSimWin::on_pbMonitorShowTime_clicked()
{
    const int numMonitors = MonitorHub.countMonitors(AMonitorHub::Photon);
    const int iMon = ui->cobMonitor->currentIndex();
    if (iMon >=0 && iMon < numMonitors)
    {
        TH1D * h = MonitorHub.PhotonMonitors[iMon].Monitor->time;
        TString title = "Time, ";
        title += MonitorHub.PhotonMonitors[iMon].Monitor->config.timeUnits.toLatin1().data();
        h->GetXaxis()->SetTitle(title);
        emit requestDraw(h, "hist", false, true);
    }
}

void APhotSimWin::on_pbMonitorShowWaveIndex_clicked()
{
    const int numMonitors = MonitorHub.countMonitors(AMonitorHub::Photon);
    const int iMon = ui->cobMonitor->currentIndex();
    if (iMon >=0 && iMon < numMonitors)
    {
        TH1D * h = MonitorHub.PhotonMonitors[iMon].Monitor->wave;
        h->GetXaxis()->SetTitle("Index");
        emit requestDraw(h, "hist", false, true);
    }
}

void APhotSimWin::on_pbMonitorShowWavelength_clicked()
{
    if (!SimSet.WaveSet.Enabled)
    {
        on_pbMonitorShowWaveIndex_clicked();
        return;
    }

    const int numMonitors = MonitorHub.countMonitors(AMonitorHub::Photon);
    const int iMon = ui->cobMonitor->currentIndex();
    if (iMon >=0 && iMon < numMonitors)
    {
        TH1D * h = MonitorHub.PhotonMonitors[iMon].Monitor->wave;
        int nbins = h->GetXaxis()->GetNbins();

        /*
        double gsWaveFrom = SimSet.WaveSet.From;
        double gsWaveTo = SimSet.WaveSet.To;
        double gsWaveBins = SimSet.WaveSet.countNodes();
        if (gsWaveBins > 1) gsWaveBins--;
        double wavePerBin = (gsWaveTo - gsWaveFrom) / gsWaveBins;
        */
        const double gsWaveFrom = SimSet.WaveSet.From;
        const double wavePerBin = SimSet.WaveSet.Step;

        double binFrom = h->GetBinLowEdge(1);
        double waveFrom = gsWaveFrom + (binFrom - 0.5) * wavePerBin;
        double binTo = h->GetBinLowEdge(nbins+1);
        double waveTo = gsWaveFrom + (binTo - 0.5) * wavePerBin;

        TH1D * hnew = new TH1D("", "", nbins, waveFrom, waveTo);
        for (int i=1; i <= nbins; i++)
        {
            double y = h->GetBinContent(i);
            hnew->SetBinContent(i, y);
        }
        hnew->SetXTitle("Wavelength, nm");
        emit requestDraw(hnew, "hist", true, true);
    }
}

void APhotSimWin::on_pbShowMonitorHitDistribution_clicked()
{
    const int numMon = MonitorHub.countMonitors(AMonitorHub::Photon);
    if (numMon == 0) return;

    TH1D * h = new TH1D("", "Monitor hits", numMon, 0, numMon);
    int sumHits = 0;
    for (int iMon = 0; iMon < numMon; iMon++)
    {
        int hits = MonitorHub.PhotonMonitors[iMon].Monitor->getHits();
        sumHits += hits;
        if (hits > 0) h->Fill(iMon, hits);
    }

    if (sumHits == 0) return;
    h->SetEntries(sumHits);
    h->GetXaxis()->SetTitle("Monitor index");
    h->GetYaxis()->SetTitle("Hits");
    emit requestDraw(h, "hist", true, true);
}

void APhotSimWin::on_pbShowMonitorTimeOverall_clicked()
{
    const int numMon = MonitorHub.countMonitors(AMonitorHub::Photon);
    if (numMon == 0) return;

    int    bins = 1000;
    double from = -1e30;
    double to   = +1e30;

    for (int iM = 0; iM < numMon; iM++)
    {
        TH1D * hh = MonitorHub.PhotonMonitors[iM].Monitor->time;
        if (!hh) continue;

        int thisBins = hh->GetXaxis()->GetNbins();
        int thisFrom = hh->GetBinLowEdge(1);
        int thisTo   = hh->GetBinLowEdge(bins+1);

        if (thisBins < bins) bins = thisBins;
        if (thisFrom > from) from = thisFrom;
        if (thisTo   < to  ) to   = thisTo;
    }

    TH1D * time = new TH1D("", "Time of hits", bins, from, to);

    int sumHits = 0;
    for (int iMon = 0; iMon < numMon; iMon++)
    {
        TH1D * h = MonitorHub.PhotonMonitors[iMon].Monitor->time;
        int hits = h->GetEntries();
        if (hits == 0) continue;

        sumHits += hits;
        for (int iBin = 1; iBin <= h->GetNbinsX(); iBin++)
            time->Fill(h->GetBinCenter(iBin), h->GetBinContent(iBin));
    }

    // TODO under / overflow  !!!***

    time->BufferEmpty(1);
    time->SetEntries(sumHits);
    time->GetXaxis()->SetTitle("Time, ns");
    time->GetYaxis()->SetTitle("Hits");
    emit requestDraw(time, "hist", true, true);
}

// ---

void APhotSimWin::on_pbChangeDepositionFile_clicked()
{
    QString fileName = guitools::dialogLoadFile(this, "Select file with energy deposition data", "");
    if (fileName.isEmpty()) return;
    ui->leDepositionFile->setText(fileName);
    on_leDepositionFile_editingFinished();
}
void APhotSimWin::on_leDepositionFile_editingFinished()
{
    QString NewFileName = ui->leDepositionFile->text();
    if (NewFileName != SimSet.DepoSet.FileName)
    {
        SimSet.DepoSet.clear();
        SimSet.DepoSet.FileName = ui->leDepositionFile->text();
        updateDepoGui();
    }
}

void APhotSimWin::on_pbAnalyzeDepositionFile_clicked()
{
    ADepositionFileHandler fh(SimSet.DepoSet);
    fh.determineFormat();

    bool ok = fh.checkFile();
    if (!ok) guitools::message("Deposition file is invalid:\n" + AErrorHub::getQError(), this);
    updateDepoGui();
}

void APhotSimWin::on_pbCollectDepoFileStatistics_clicked()
{
    ADepositionFileHandler fh(SimSet.DepoSet);

    if (!SimSet.DepoSet.isValidated())
    {
        fh.determineFormat();

        if (SimSet.DepoSet.FileFormat == APhotonDepoSettings::Invalid)
        {
            guitools::message("Cannot open file!", this);
            updateDepoGui();
            return;
        }
        if (SimSet.DepoSet.FileFormat == APhotonDepoSettings::Undefined)
        {
            guitools::message("Unknown format of the depo file!", this);
            updateDepoGui();
            return;
        }
    }

    AErrorHub::clear();

    fh.collectStatistics();
    updateDepoGui();
    if (SimSet.DepoSet.NumEvents == -1)
    {
        guitools::message("Deposition file is invalid", this);
        SimSet.DepoSet.FileFormat = APhotonDepoSettings::Invalid;
    }
    else
    {
        QString txt = fh.formReportString();
        guitools::message1(txt, "Deposition file info", this);
    }
}

#include "adeporecord.h"
void APhotSimWin::on_pbViewDepositionFile_clicked()
{
    ADepositionFileHandler fh(SimSet.DepoSet);
    ADepoRecord record;
    QString text = fh.preview(record);
    guitools::message1(text, "", this);
}

void APhotSimWin::on_pbHelpDepositionFile_clicked()
{
    QString txt = ""
                  "ASCII file format\n"
                  "-----------------\n"
                  "#Event_index\n"
                  "ParticleName indexMat Energy[keV] X[mm] Y[mm] Z[mm] Time[ns] indexVolume\n"
                  "\n"
                  "Data can be loaded using the following script:\n"
                  "fn = \"/pathToFile/Deposition.dat\"\n"
                  "data = core.load3DArray(fn, '#', ['s', 'i', 'd',   'd','d','d',  'd', 'i'])\n"
                  "\n"
                  "data is a 3D array: data[eventIndex][depositionIndex][depositionData]\n"
                  "For example, data[0][0][2] gives the deposition energy in the first deposition of the first event.\n"
                  "\n"
                  "To create a file, you can use the following template:\n"
                  "array = [\n"
                  "\t[ [\"gamma\", indexMat, Energy_keV, X_mm, Y_mm, Z_mm, Time_ns, indexVolume],\n"
                  "\t  [\"e-\",    indexMat, Energy_keV, X_mm, Y_mm, Z_mm, Time_ns, indexVolume] ],\n"
                  "\t[ [\"gamma\", indexMat, Energy_keV, X_mm, Y_mm, Z_mm, Time_ns, indexVolume] ]\n"
                  "]\n"
                  "eventLabels = [[0],[1]]\n"
                  "core.save3DArray( array,  fileName,  \"#\", eventLabels )\n"
                  "\n"
                  "Binary file format\n"
                  "-----------------\n"
                  "Event record:\n"
                  "0xee EventIndex(int)\n"
                  "Data record:\n"
                  "0xff ParticleName(0-terminated) indexMat(int) Energy[keV](double) X[mm](double) Y[mm](double) Z[mm](double) Time[ns](double) indexVolume(int)\n"
                  "\n"
                  "Data can be loaded using the following script:\n"
                  "fn = \"/pathToFile/Deposition.dat\"\n"
                  "data = core.load3DBinaryArray(fn, 0xff, ['s', 'i', 'd',   'd','d','d',  'd', 'i'], 0xee, ['i'])\n"
                  "\n"
                  "To create a file, you can use the following template:\n"
                  "array = [\n"
                  "\t[ [\"gamma\", indexMat, Energy_keV, X_mm, Y_mm, Z_mm, Time_ns, indexVolume],\n"
                  "\t  [\"e-\",    indexMat, Energy_keV, X_mm, Y_mm, Z_mm, Time_ns, indexVolume] ],\n"
                  "\t[ [\"gamma\", indexMat, Energy_keV, X_mm, Y_mm, Z_mm, Time_ns, indexVolume] ]\n"
                  "]\n"
                  "eventLabels = [[0],[1]]\n"
                  "core.save3DBinaryArray( array,  fileName,  0xff,  ['s', 'i', 'd',   'd','d','d',  'd', 'i'],  0xee,  eventLabels,  ['i'] )\n"
                  "";

    guitools::message1(txt, "Deposition file format", this);
}

void APhotSimWin::on_pbdUpdateScanSettings_clicked()
{
    AGridSettings & g = SimSet.BombSet.GridSettings;

        //g.X0 = ui->ledOriginX->text().toDouble();
    processGeoConstAwareEditFinished(ui->ledOriginX, g.X0Str, g.X0, "X origin", this);
        //g.Y0 = ui->ledOriginY->text().toDouble();
    processGeoConstAwareEditFinished(ui->ledOriginY, g.Y0Str, g.Y0, "Y origin", this);
        //g.Z0 = ui->ledOriginZ->text().toDouble();
    processGeoConstAwareEditFinished(ui->ledOriginZ, g.Z0Str, g.Z0, "Z origin", this);

    g.ScanRecords[1].bEnabled = ui->cbSecondAxis->isChecked();
    g.ScanRecords[2].bEnabled = ui->cbThirdAxis->isChecked();

    for (int i = 0; i < 3; i++)
    {
        AOneLineTextEdit *leDX, *leDY, *leDZ;
        QSpinBox  *sbNodes;
        QComboBox *cobBiDir;
        QString tmpStr;
        switch (i)
        {
        case 0: leDX = ui->led0X; leDY = ui->led0Y; leDZ = ui->led0Z; sbNodes = ui->sb0nodes; cobBiDir = ui->cob0dir; tmpStr = "1"; break;
        case 1: leDX = ui->led1X; leDY = ui->led1Y; leDZ = ui->led1Z; sbNodes = ui->sb1nodes; cobBiDir = ui->cob1dir; tmpStr = "2"; break;
        case 2: leDX = ui->led2X; leDY = ui->led2Y; leDZ = ui->led2Z; sbNodes = ui->sb2nodes; cobBiDir = ui->cob2dir; tmpStr = "3"; break;
        }

        APhScanRecord & r = g.ScanRecords[i];
        if (!r.bEnabled) continue; // inactive axes retain their stored settings

            //r.DX = leDX->text().toDouble();
        processGeoConstAwareEditFinished(leDX, r.DXStr, r.DX, QString("Step in X [%1]").arg(tmpStr), this);
            //r.DY = leDY->text().toDouble();
        processGeoConstAwareEditFinished(leDY, r.DYStr, r.DY, QString("Step in Y [%1]").arg(tmpStr), this);
            //r.DZ = leDZ->text().toDouble();
        processGeoConstAwareEditFinished(leDZ, r.DZStr, r.DZ, QString("Step in Z [%1]").arg(tmpStr), this);

        r.Nodes = sbNodes->value();
        r.bBiDirect = (cobBiDir->currentIndex() == 1);
    }

    emit photonSourcesChanged();
}

#include "aphotgenoverridedialog.h"
void APhotSimWin::on_pbAdvancedBombSettings_clicked()
{
    APhotGenOverrideDialog dia(this);
    dia.exec();
    updateSettingsYellowWarnings();
}

// --- BombFile ---

void APhotSimWin::on_leNodeFileName_editingFinished()
{
    ABombFileSettings & s = SimSet.BombSet.BombFileSettings;
    QString NewFileName = ui->leNodeFileName->text();
    if (NewFileName != s.FileName)
    {
        s.clear();
        s.FileName = ui->leNodeFileName->text();
        updateBombFileGui();
    }
}

void APhotSimWin::on_pbNodeFileChange_clicked()
{
    QString fileName = guitools::dialogLoadFile(this, "Select file with photon bombs", "");
    if (fileName.isEmpty()) return;
    ui->leNodeFileName->setText(fileName);
    on_leNodeFileName_editingFinished();
}

#include "aphotonbombfilehandler.h"
void APhotSimWin::on_pbBombFileCheck_clicked()
{
    ABombFileSettings & bset = SimSet.BombSet.BombFileSettings;
    APhotonBombFileHandler fh(bset);

    bool ok = fh.checkFile();
    if (!ok) guitools::message("Photon bomb file is invalid:\n" + AErrorHub::getQError(), this);
    updateBombFileGui();
}

void APhotSimWin::on_pbBombFileStatistics_clicked()
{
    ABombFileSettings & bset = SimSet.BombSet.BombFileSettings;

    APhotonBombFileHandler fh(bset);

    bool ok = fh.collectStatistics();

    updateBombFileGui();

    if (ok) guitools::message1(fh.formReportString(), "Statistics for photon bomb file", this);
    else
    {
        guitools::message("Photon bomb file is invalid:\n" + AErrorHub::getQError(), this);
        bset.FileFormat = ABombFileSettings::Invalid;
    }
}

#include "anoderecord.h"
void APhotSimWin::on_pbNodeFilePreview_clicked()
{
    APhotonBombFileHandler fh(SimSet.BombSet.BombFileSettings);
    ANodeRecord rec;
    QString text = fh.preview(rec);
    guitools::message1(text, "", this);
}

void APhotSimWin::on_pbNodeFileHelp_clicked()
{
    QString txt;
    txt = "For ascii files, the format is the following:\n"
          "Event marks are given by the new line starting with '#' char and followed by the event index, e.g. #123\n"
          "Note that any file should start from event index of 0\n"
          "The photon bomb records (arbitrary number per event) start from new line and have the format of:\n"
          "x y z time numberPhotonons\n"
          "Positions are in mm, time is in ns\n"
          "The number of generated photons can be given directly\n"
          "or it can be set to -1 to use the configured generator for number of photons per node\n"
          "\nAn example of a file:\n"
          "#0\n"
          "0 0 100 0 10\n"
          "#1\n"
          "0 50 100 0 -1\n"
          "0 50 -100 0 -1\n"
          "\n\n"
          "Binary files are not yet implemented";
    guitools::message1(txt, "File format for photon bomb data", this);
}

// ---

void APhotSimWin::on_cobNodeGenerationMode_currentIndexChanged(int index)
{
    bool bFromFile = (index == 3);
    //ui->cobNumPhotonsMode->setDisabled(bFromFile);
    //ui->swNumPhotons->setDisabled(bFromFile);
    ui->labPhotonsPerBombWarning->setVisible(bFromFile);
    ui->frLimitBombPosition->setVisible(index != 0);
}

// ---

void APhotSimWin::on_leSinglePhotonsFile_editingFinished()
{
    APhotonFileSettings & s = SimSet.PhotFileSet;
    const QString NewFileName = ui->leSinglePhotonsFile->text();
    if (NewFileName != s.FileName)
    {
        s.clear();
        s.FileName = NewFileName;
        updatePhotonFileGui();
    }
}

void APhotSimWin::on_pbChangeSinglePhotonsFile_clicked()
{
    QString fileName = guitools::dialogLoadFile(this, "Select file with individual photon records", "");
    if (fileName.isEmpty()) return;
    ui->leSinglePhotonsFile->setText(fileName);
    on_leSinglePhotonsFile_editingFinished();
}

#include "aphotonfilehandler.h"
void APhotSimWin::on_pbCheckSinglePhotonsFile_clicked()
{
    APhotonFileSettings & bset = SimSet.PhotFileSet;
    APhotonFileHandler fh(bset);

    bool ok = fh.checkFile();
    if (!ok) guitools::message("File with individual photon records is invalid:\n" + AErrorHub::getQError(), this);
    updatePhotonFileGui();
}

void APhotSimWin::on_pbSeeStatisticsSinglePhotonsFile_clicked()
{
    APhotonFileSettings & bset = SimSet.PhotFileSet;
    APhotonFileHandler fh(bset);

    bool ok = fh.collectStatistics();
    updatePhotonFileGui();

    if (ok) guitools::message1(fh.formReportString(), "Statistics for single photon file", this);
    else
    {
        guitools::message("Single photon file is invalid:\n" + AErrorHub::getQError(), this);
        bset.FileFormat = AFileSettingsBase::Invalid;
    }
}

#include "aphoton.h"
void APhotSimWin::on_pbViewSinglePhotFile_clicked()
{
    APhotonFileHandler fh(SimSet.PhotFileSet);
    APhoton phot;
    QString text = fh.preview(phot);
    guitools::message1(text, "", this);
}
void APhotSimWin::on_pbSinglePhotonsHelp_clicked()
{
    QString txt;
    txt = "For ascii files, the format is the following:\n"
          "Event marks are given by the new line starting with '#' char and followed by the event index, e.g. #123\n"
          "Event indices start from 0 and must be consecutive; empty events are allowed\n"
          "The photon records (arbitrary number per event) start from new line and have the format of:\n"
          "x y z vx vy vz time waveIndex\n"
          "x y z are the global coordinates of the origin in mm, vx vy vz are the direction components, time is in ns.\n"
          "Position, direction and time must be finite. Nonzero directions are normalized during simulation.\n"
          "waveIndex is the wavelength grid index, or -1 for undefined wavelength. It is ignored when wavelength resolution is disabled.\n"
          "\nAn example of a file:\n"
          "#0\n"
          "10 0 100 1 0 0 1.1 -1\n"
          "10 0 100 0 1 0 11.1 5\n"
          "10 0 100 0 0 -1 111.1 10\n"
          "\n\n"
          "Binary files use native byte order and C++ types, with no padding between fields.\n"
          "Event header: byte 0xEE followed by an int event index.\n"
          "Photon record: byte 0xFF followed by seven doubles (x y z vx vy vz time) and an int wavelength index.";
    guitools::message1(txt, "File format for individual photon data", this);
}

// --- Show Photon bombs ---

void APhotSimWin::on_pbSelectBombsFile_clicked()
{
    QString fileName = QFileDialog::getOpenFileName(this, "Select file with photon bombs", SimSet.RunSet.OutputDirectory);
    if (!fileName.isEmpty()) ui->leBombsFile->setText(fileName);
}

void APhotSimWin::on_pbChangeWorkingDir_clicked()
{
    QString dir = guitools::dialogDirectory(this, "Select directory with photon data", SimSet.RunSet.OutputDirectory, true, false);
    if (!dir.isEmpty()) ui->leResultsWorkingDir->setText(dir);
}

void APhotSimWin::on_tbwResults_currentChanged(int index)
{
    ui->frEventNumber->setVisible(index > 1 && index < 5);
}

void APhotSimWin::on_pbShowEvent_clicked()
{
    setGuiEnabled(false);
    doShowEvent();
    setGuiEnabled(true);
}

void APhotSimWin::doShowEvent()
{
    switch (ui->tbwResults->currentIndex())
    {
    case 2 : showSensorSignals(true);   break;
    case 3 : showBombSingleEvent(true); break;
    case 4 : showTracksSingleEvent();   break;
    default :;
    }
}

void APhotSimWin::showSensorSignals(bool suppressMessage)
{
    QString name = ui->leSensorSigFileName->text();
    if (!name.contains('/')) name = ui->leResultsWorkingDir->text() + '/' + name;

    if (name.isEmpty())
    {
        if (!suppressMessage) guitools::message("File name is empty!", this);
        return;
    }

    if (SignalsFileSettings->FileName != name || !SignalsFileHandler->isInitialized())
    {
        SignalsFileSettings->clear();

        SignalsFileSettings->FileName = name;
        AErrorHub::clear();
        bool ok = SignalsFileHandler->init();
        if (!ok)
        {
            if (!suppressMessage) guitools::message(AErrorHub::getQError(), this);
            return;
        }
    }

    ASensorSignalArray ar;
    const int numSensors = ASensorHub::getConstInstance().countSensors();
    ar.Signals.resize(numSensors);

    AErrorHub::clear();
    bool ok = SignalsFileHandler->gotoEvent(ui->sbEvent->value());
    if (!ok)
    {
        if (!suppressMessage) guitools::message(AErrorHub::getQError(), this);
        return;
    }

    ok = SignalsFileHandler->readNextRecordSameEvent(ar);
    if (!ok)
    {
        if (!suppressMessage) guitools::message(AErrorHub::getQError(), this);
        return;
    }

    // !!!*** int --> size_t?
    std::vector<int> enabledSensors;
    fillListEnabledSensors(enabledSensors);

    showSensorSignalDraw(ar.Signals, enabledSensors);
    showSensorSignalTable(ar.Signals, enabledSensors);
}

void APhotSimWin::fillListEnabledSensors(std::vector<int> & enabledSensors)
{
    const int numSensors = ASensorHub::getConstInstance().countSensors();
    if (ui->cbSensorsAll->isChecked())
    {
        for (int i = 0; i < numSensors; i++)
            enabledSensors.push_back(i);
    }
    else
    {
        QString txt;
        if (ui->cbSensorsG1->isChecked()) txt += "," + ui->leSensorsG1->text();
        if (ui->cbSensorsG2->isChecked()) txt += "," + ui->leSensorsG2->text();
        if (ui->cbSensorsG3->isChecked()) txt += "," + ui->leSensorsG3->text();
        guitools::extractNumbersFromQString(txt, enabledSensors);
    }
}

void APhotSimWin::showSensorSignalDraw(const std::vector<float> & signalArray, const std::vector<int> & enabledSensors)
{
    gvSensors->updateGui(signalArray, enabledSensors);
}

void APhotSimWin::showSensorSignalTable(const std::vector<float> & signalArray, const std::vector<int> & enabledSensors)
{
    ui->twSensorTable->clearContents();

    const size_t numSensors = signalArray.size();
    const int numColumns = ui->sbSensorTableColumns->value();

    int numRows = ceil(1.0 * numSensors / numColumns);
    if (numRows < 1) numRows = 1;

    const bool bSwap = ui->cbSensorTableSwap->isChecked();
    const bool bHide = ui->cbSensorTableHideIndex->isChecked();

    double sum = 0;
    int currentRow = 0;
    int currentColumn = 0;
    for (int iSensorIndex : enabledSensors)
        if (iSensorIndex < numSensors)
        {
            QString txt;
            if (bHide) txt = QString("%0").arg(signalArray[iSensorIndex]);
            else       txt = QString("#%0: %1").arg(iSensorIndex).arg(signalArray[iSensorIndex]);

            QTableWidgetItem * item = ui->twSensorTable->item(currentRow, currentColumn);
            if (!item)
            {
                item = new QTableWidgetItem();
                ui->twSensorTable->setItem(currentRow, currentColumn, item);
            }
            item->setText(txt);

            if (!bSwap)
            {
                currentColumn++;
                if (currentColumn >= numColumns)
                {
                    currentColumn = 0;
                    currentRow++;
                }
            }
            else
            {
                currentRow++;
                if (currentRow >= numRows)
                {
                    currentRow = 0;
                    currentColumn++;
                }
            }

            sum += signalArray[iSensorIndex];
        }

    ui->lSensorSum->setText(QString::number(sum));
}

// ------

void APhotSimWin::showBombSingleEvent(bool suppressMessages)
{
    TGeoManager * GeoManager = AGeometryHub::getInstance().GeoManager;
    GeoManager->ClearTracks();
    emit requestClearGeoMarkers(0);
    emit requestShowGeometry(true, true, true);

    QString err = updateBombHandler();
    if (!err.isEmpty())
    {
        if (!suppressMessages) guitools::message(err, this);
        return;
    }

    int iEvent = ui->sbEvent->value();
    if (iEvent < 0)
    {
        ui->sbEvent->setValue(0);
        iEvent = 0;
    }

    /*
    if (iEvent >= BombFileSettings->NumEvents)
    {
        iEvent = BombFileSettings->NumEvents - 1;
        if (iEvent < 0) iEvent = 0;
        ui->sbEvent->setValue(iEvent);
    }
    */

    bool ok = BombFileHandler->gotoEvent(iEvent);
    if (!ok)
    {
        if (!suppressMessages) guitools::message("Cannot go to this event!", this);
        return;
    }

    ANodeRecord node(0,0,0);
    while (BombFileHandler->readNextRecordSameEvent(node))
        emit requestAddPhotonNodeGeoMarker(node);

    emit requestShowGeoMarkers();
}

void APhotSimWin::showTracksSingleEvent()
{
    emit requestClearGeoMarkers(0);

    int iShowEvent = ui->sbEvent->value();
    loadAndShowTracks(false, iShowEvent);
}

QString APhotSimWin::updateBombHandler()
{
    QString name = ui->leBombsFile->text();
    if (!name.contains('/')) name = ui->leResultsWorkingDir->text() + '/' + name;

    if (name.isEmpty()) return "File name is empty!";

    if (BombFileSettings->FileName != name || !BombFileHandler->isInitialized())
    {
        BombFileSettings->clear();

        BombFileSettings->FileName = name;
        AErrorHub::clear();
        bool ok = BombFileHandler->init();
        if (!ok) return AErrorHub::getQError();
    }

    return "";
}

void APhotSimWin::setGuiEnabled(bool flag)
{
    qApp->processEvents();
    setEnabled(flag);
    qApp->processEvents();
}

void APhotSimWin::on_pbEventNumberLess_clicked()
{
    int iEvent = ui->sbEvent->value();
    if (iEvent == 0) return;

    ui->sbEvent->setValue(iEvent - 1);
    on_pbShowEvent_clicked();
}

void APhotSimWin::on_pbEventNumberMore_clicked()
{
    ui->sbEvent->setValue(ui->sbEvent->value() + 1);
    on_pbShowEvent_clicked();
}

void APhotSimWin::on_pbChooseSensorSigFile_clicked()
{
    QString fileName = QFileDialog::getOpenFileName(this, "Select file with sensor data", SimSet.RunSet.OutputDirectory);
    if (!fileName.isEmpty()) ui->leSensorSigFileName->setText(fileName);
}

void APhotSimWin::on_pbShowBombsMultiple_clicked()
{
    showBombsMultiple(true);
}

void APhotSimWin::showBombsMultiple(bool showMessages)
{
    if (!showMessages)
    {
        // auto use, do not clear and redraw
        emit requestClearGeoMarkers(0);
        emit requestShowGeometry(true);
    }

    QString err = updateBombHandler();
    if (!err.isEmpty())
    {
        if (showMessages) guitools::message(err, this);
        return;
    }

    BombFileHandler->init();

    ANodeRecord node(0,0,0);
    while (!BombFileHandler->atEnd())
    {
        while (BombFileHandler->readNextRecordSameEvent(node))
            emit requestAddPhotonNodeGeoMarker(node);
        BombFileHandler->acknowledgeNextEvent();
    }
    emit requestShowGeoMarkers();
}

void APhotSimWin::on_cobTracingMode_currentIndexChanged(int index)
{
    if (index == 2)
    {
#ifdef USE_MERCURY
        ui->frLRF->setVisible(true);
#else
        ui->labNoMercury->setVisible(true);
#endif
    }
else
    {
        ui->frLRF->setVisible(false);
        ui->labNoMercury->setVisible(false);
    }

    updateSettingsYellowWarnings();
}

void APhotSimWin::on_sbEvent_editingFinished()
{
    ui->sbEvent->blockSignals(true);
    on_pbShowEvent_clicked();
    ui->sbEvent->blockSignals(false);
    //ui->sbEvent->setFocus();
}

void APhotSimWin::on_pbSelectLogFile_clicked()
{
    QString fileName = QFileDialog::getOpenFileName(this, "Select file with photon log data", SimSet.RunSet.OutputDirectory);
    if (!fileName.isEmpty()) ui->leLogFile->setText(fileName);
}

QString APhotSimWin::initPhotonLogHandler()
{
    QString fileName = ui->leLogFile->text();
    if (fileName.isEmpty()) return "File name not selected";
    if (!fileName.contains('/')) fileName = ui->leResultsWorkingDir->text() + '/' + fileName;

    delete LogHandler; LogHandler = new APhotonLogHandler();
    bool ok = LogHandler->init(fileName);

    if (!ok)
    {
        QString err = LogHandler->ErrorString;
        delete LogHandler; LogHandler = nullptr;
        return err;
    }
    return "";
}

void APhotSimWin::on_pbPhotonLog_first_clicked()
{
    QString err = initPhotonLogHandler();
    if (!err.isEmpty())
    {
        ui->pteLog->clear();
        guitools::message(err, this);
        return;
    }
    showLogRecord();
}

void APhotSimWin::showLogRecord()
{
    ui->pteLog->clear();

    bool ok;
    if (ui->cbLogAdditionalFilters->isChecked())
    {
        APhotonLogSettings sets;
        QString err = LogForm->updateSettings(sets);
        if (!err.isEmpty())
        {
            guitools::message(err, this);
            return;
        }
        ok = LogHandler->readNextPhotonLogFiltered(sets);
    }
    else ok = LogHandler->readNextPhotonLog();

    if (!ok)
    {
        delete LogHandler; LogHandler = nullptr;
        guitools::message(LogHandler->ErrorString, this);
        return;
    }

    QString txt;
    LogHandler->logToText(txt);
    ui->pteLog->appendPlainText(txt);

    TGeoManager * GeoManager = AGeometryHub::getInstance().GeoManager;
    GeoManager->ClearTracks();
    emit requestShowGeometry();

    LogHandler->populateTrack();

    emit requestShowTracks();
}

void APhotSimWin::on_pbPhotonLog_next_clicked()
{
    if (!LogHandler)
    {
        on_pbPhotonLog_first_clicked();
        return;
    }

    showLogRecord();
}

void APhotSimWin::on_pbPhotonLog_ShowAll_clicked()
{
    ui->pteLog->clear();
    QString err = initPhotonLogHandler();
    if (!err.isEmpty())
    {
        guitools::message(err, this);
        return;
    }

    bool doFiltering = ui->cbLogAdditionalFilters->isChecked();
    APhotonLogSettings sets;
    if (doFiltering)
    {
        QString err = LogForm->updateSettings(sets);
        if (!err.isEmpty())
        {
            guitools::message(err, this);
            return;
        }
    }

    TGeoManager * GeoManager = AGeometryHub::getInstance().GeoManager;
    GeoManager->ClearTracks();
    emit requestShowGeometry();

    LogHandler->populateAllTracks(doFiltering, sets);

    emit requestShowTracks();
}

void APhotSimWin::on_tbwResults_tabBarClicked(int index)
{
    if (index == 2 && bFreshDataLoaded && ui->twSensors->currentIndex() == 0) resetViewportOnNewData();
}

void APhotSimWin::on_twSensors_tabBarClicked(int index)
{
    if (index == 0 && bFreshDataLoaded) resetViewportOnNewData();
}

#include <QTimer>
void APhotSimWin::resetViewportOnNewData()
{
    qDebug() << "Resetting viewport";
    qApp->processEvents();
    bFreshDataLoaded = false;
    //gvSensors->resetViewport(); // viewport cannot be updated before the widget is visible
    QTimer::singleShot(0, gvSensors, [this](){gvSensors->resetViewport();});
}


void APhotSimWin::on_pbHelpAdvanced_clicked()
{
    QString str;
    str += "CheckQE calculates a conservative maximum detection probability over all physical sensors, "
           "including effective and spectral PDE, angular and area response. "
           "The bound does not depend on the initial photon wavelength, since wavelength can change during tracing. "
           "A random number is generated before tracing. If it exceeds the bound, tracing is skipped. "
           "Otherwise the same number is used to test detection at the sensor.\n\n"
           "Sensor signals and detected-photon distributions are statistically preserved (not identical event by event).\n\n"
           "WARNING: transport counters, photon monitors, sensor entry logs, tracks and photon histories "
           "do not represent the full photon population. Use default tracing mode for unbiased transport scoring. "
           "Statistics may still be saved for detected-photon distributions; do not interpret the transport counters "
           "as those of a normal tracing run.";
    guitools::message(str, this);
}

#ifdef USE_MERCURY
void APhotSimWin::on_pbLoadLrModel_clicked()
{
    QString fileName = guitools::dialogLoadFile(this, "Load response model from file", "*");
    if (fileName.isEmpty()) return;

    QString txt;
    bool ok = ftools::loadTextFromFile(txt, fileName);
    if (!ok)
    {
        guitools::message("Failed to open file: " + fileName, this);
        return;
    }

    ALightResponseHub & LRHub = ALightResponseHub::getInstance();
    QString err = LRHub.makeModel(txt);
    if (!err.isEmpty()) guitools::message("Failed to load the model:\n" + err);
    updateGeneralSettingsGui();

}
void APhotSimWin::on_pbShowLrmExplorer_clicked()
{
    ALightResponseHub & LRHub = ALightResponseHub::getInstance();
    if (!LRHub.Model)
    {
        guitools::message("Model is not defined!\nLoad a model or use 'response' scripting unit to define a new one", this);
        return;
    }

    ALrfMouseExplorer * expl = new ALrfMouseExplorer(LRHub.Model, 0, this);
    expl->Start();
    expl->deleteLater();
}
void APhotSimWin::on_pbShowLrfPlotter_clicked()
{
    ALightResponseHub & LRHub = ALightResponseHub::getInstance();
    if (!LRHub.Model)
    {
        guitools::message("Model is not defined!\nLoad a model or use 'response' scripting unit to define a new one", this);
        return;
    }

    emit requestShowLrfPlotterDialog();
}
#endif

void APhotSimWin::on_sbLRM_photonsPerNode_editingFinished()
{
    SimSet.OptSet.LRF_photonsPerNode = ui->sbLRM_photonsPerNode->value();
}

void APhotSimWin::on_ledLRF_photoElectrons_editingFinished()
{
    SimSet.OptSet.LRF_photoElectrons = ui->ledLRF_photoElectrons->text().toDouble();
}

void APhotSimWin::on_cobTracingMode_activated(int index)
{
    switch (index)
    {
    default: qWarning() << "Not implemented Tracing Mode, defaulting to 'Normal'";
    case 0: SimSet.OptSet.TracingMode = APhotOptSettings::Normal;        break;
    case 1: SimSet.OptSet.TracingMode = APhotOptSettings::CheckQeBefore; break;
    case 2: SimSet.OptSet.TracingMode = APhotOptSettings::LRF;           break;
    }
    updateSettingsYellowWarnings();
}

void APhotSimWin::on_cbSkipByMaterial_clicked(bool checked)
{
    APhotonBombAdvancedSettings & s = APhotonSimHub::getInstance().Settings.BombSet.AdvancedSettings;
    s.bOnlyMaterial = checked;
    if (FloodTester) FloodTester->refresh();
}

void APhotSimWin::on_leSkipOutsideMaterial_editingFinished()
{
    APhotonBombAdvancedSettings & s = APhotonSimHub::getInstance().Settings.BombSet.AdvancedSettings;
    s.Material = ui->leSkipOutsideMaterial->text();
    emit photonSourcesChanged();
}

void APhotSimWin::on_cbSkipByVolume_clicked(bool checked)
{
    APhotonBombAdvancedSettings & s = APhotonSimHub::getInstance().Settings.BombSet.AdvancedSettings;
    s.bOnlyVolume = checked;
    if (FloodTester) FloodTester->refresh();
}

void APhotSimWin::on_leSkipOutsideVolume_editingFinished()
{
    // !!!***
    // check volume * mat exist

    APhotonBombAdvancedSettings & s = APhotonSimHub::getInstance().Settings.BombSet.AdvancedSettings;
    s.Volume = ui->leSkipOutsideVolume->text();
    emit photonSourcesChanged();
}

void APhotSimWin::on_cobScintType_activated(int index)
{
    switch (index)
    {
    case 0: SimSet.PrimaryScint = true;  SimSet.SecondaryScint = false; break;
    case 1: SimSet.PrimaryScint = false; SimSet.SecondaryScint = true;  break;
    case 2: SimSet.PrimaryScint = true;  SimSet.SecondaryScint = true;  break;
    }
}

void APhotSimWin::on_pbHelpScintType_clicked()
{
    const QString text =
        "For energy deposits, primary light uses the deposition material. Secondary light uses ionization electrons drifting along global +Z to the first secondary scintillator. Zero drift speed stops transport.\n\n"
        "Photon bombs use the same +Z search and drift delays without ionization sampling or diffusion. Primary photons start at the node. Secondary photons are emitted uniformly along the available segment up to the next boundary.\n\n"
        "With both types enabled, each receives the same sampled bomb count. This is a diagnostic option. Use deposition input for material-dependent yields.\n\n"
        "Secondary emission uses the emitting material's decay time and spectrum unless overridden.";
    guitools::message(text, this);
}

void APhotSimWin::on_cbWaveResolved_clicked(bool checked)
{
    SimSet.WaveSet.Enabled = checked;
}

void APhotSimWin::on_cbSecondAxis_toggled(bool checked)
{
    ui->led1X->setEnabled(checked);
    ui->led1Y->setEnabled(checked);
    ui->led1Z->setEnabled(checked);
    ui->sb1nodes->setEnabled(checked);
    ui->cob1dir->setEnabled(checked);
}

void APhotSimWin::on_cbThirdAxis_toggled(bool checked)
{
    ui->led2X->setEnabled(checked);
    ui->led2Y->setEnabled(checked);
    ui->led2Z->setEnabled(checked);
    ui->sb2nodes->setEnabled(checked);
    ui->cob2dir->setEnabled(checked);
}

void APhotSimWin::on_cbSkipByMaterial_clicked()
{
    emit photonSourcesChanged();
}

void APhotSimWin::on_cbSkipByVolume_clicked()
{
    emit photonSourcesChanged();
}

#include "aphotontrackvisdialog.h"
void APhotSimWin::on_pbConfigureTracks_clicked()
{
    APhotonTrackVisDialog dia(this);
    dia.exec();
}

// ---------------- Flood ----------------
// Page switching is done in the .ui (combo box currentIndexChanged -> stacked widget setCurrentIndex):
//   cobFloodShape -> swFloodSize, swFloodProfiles;  cobFloodType<S> -> swFloodParam<S>

#include "afloodruntime.h"
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QPushButton>
#include "TAxis.h"

static QString floodNumOrStr(double val, const QString & str) {return (str.isEmpty() ? QString::number(val) : str);}

void APhotSimWin::setupFloodGui()
{
    // Use the style's full text width, including the drop-down arrow. In particular,
    // the sphere page must not shrink its profile combo to a clipped label.
    for (QComboBox * combo : {ui->cobFloodTypeX, ui->cobFloodTypeY, ui->cobFloodTypeZ,
                              ui->cobFloodTypeR, ui->cobFloodTypeA, ui->cobFloodTypeS})
        combo->setMinimumWidth(combo->sizeHint().width());

    // page switching (combo box -> stacked widget); must exist before the first updateGui()
    connect(ui->cobFloodShape, &QComboBox::currentIndexChanged, ui->swFloodSize,     &QStackedWidget::setCurrentIndex);
    connect(ui->cobFloodShape, &QComboBox::currentIndexChanged, ui->swFloodProfiles, &QStackedWidget::setCurrentIndex);
    connect(ui->cobFloodTypeX, &QComboBox::currentIndexChanged, ui->swFloodParamX,   &QStackedWidget::setCurrentIndex);
    connect(ui->cobFloodTypeY, &QComboBox::currentIndexChanged, ui->swFloodParamY,   &QStackedWidget::setCurrentIndex);
    connect(ui->cobFloodTypeZ, &QComboBox::currentIndexChanged, ui->swFloodParamZ,   &QStackedWidget::setCurrentIndex);
    connect(ui->cobFloodTypeR, &QComboBox::currentIndexChanged, ui->swFloodParamR,   &QStackedWidget::setCurrentIndex);
    connect(ui->cobFloodTypeA, &QComboBox::currentIndexChanged, ui->swFloodParamA,   &QStackedWidget::setCurrentIndex);
    connect(ui->cobFloodTypeS, &QComboBox::currentIndexChanged, ui->swFloodParamS,   &QStackedWidget::setCurrentIndex);

    // each stack takes the size of its current page, not of its largest one (e.g. cylinder: 2 profile rows, not 3)
    for (QStackedWidget * sw : {ui->swFloodSize, ui->swFloodProfiles,
                                ui->swFloodParamX, ui->swFloodParamY, ui->swFloodParamZ,
                                ui->swFloodParamR, ui->swFloodParamA, ui->swFloodParamS})
        guitools::fitStackedWidgetToCurrentPage(sw);

    AFloodSettings & fs = SimSet.BombSet.FloodSettings;

    FloodProfileUis.clear();
    {
        AFloodProfileUi r; r.Name = "Profile X"; r.Radial = false; r.Profile = &fs.ProfileX; r.cobType = ui->cobFloodTypeX;
        r.ledLambda = ui->ledFloodLambdaX; r.ledSigma = ui->ledFloodSigmaX;
        r.cobDir = ui->cobFloodDirX; r.ledMean = ui->ledFloodMeanX;
        r.leFormula = ui->leFloodFormulaX; r.sbBins = ui->sbFloodBinsX; r.pbCheck = ui->pbFloodCheckX;
        r.cobTableMode = ui->cobFloodTableModeX; r.pbLoad = ui->pbFloodLoadX; r.pbShow = ui->pbFloodShowX;
        FloodProfileUis.push_back(r);
    }
    {
        AFloodProfileUi r; r.Name = "Profile Y"; r.Radial = false; r.Profile = &fs.ProfileY; r.cobType = ui->cobFloodTypeY;
        r.ledLambda = ui->ledFloodLambdaY; r.ledSigma = ui->ledFloodSigmaY;
        r.cobDir = ui->cobFloodDirY; r.ledMean = ui->ledFloodMeanY;
        r.leFormula = ui->leFloodFormulaY; r.sbBins = ui->sbFloodBinsY; r.pbCheck = ui->pbFloodCheckY;
        r.cobTableMode = ui->cobFloodTableModeY; r.pbLoad = ui->pbFloodLoadY; r.pbShow = ui->pbFloodShowY;
        FloodProfileUis.push_back(r);
    }
    {
        AFloodProfileUi r; r.Name = "Profile Z"; r.Radial = false; r.Profile = &fs.ProfileZ; r.cobType = ui->cobFloodTypeZ;
        r.ledLambda = ui->ledFloodLambdaZ; r.ledSigma = ui->ledFloodSigmaZ;
        r.cobDir = ui->cobFloodDirZ; r.ledMean = ui->ledFloodMeanZ;
        r.leFormula = ui->leFloodFormulaZ; r.sbBins = ui->sbFloodBinsZ; r.pbCheck = ui->pbFloodCheckZ;
        r.cobTableMode = ui->cobFloodTableModeZ; r.pbLoad = ui->pbFloodLoadZ; r.pbShow = ui->pbFloodShowZ;
        FloodProfileUis.push_back(r);
    }
    {
        AFloodProfileUi r; r.Name = "Radial profile"; r.Radial = true; r.Profile = &fs.ProfileRadial; r.cobType = ui->cobFloodTypeR;
        r.ledLambda = ui->ledFloodLambdaR; r.ledSigma = ui->ledFloodSigmaR;
        r.leFormula = ui->leFloodFormulaR; r.sbBins = ui->sbFloodBinsR; r.pbCheck = ui->pbFloodCheckR;
        r.cobTableMode = ui->cobFloodTableModeR; r.pbLoad = ui->pbFloodLoadR; r.pbShow = ui->pbFloodShowR;
        FloodProfileUis.push_back(r);
    }
    {
        AFloodProfileUi r; r.Name = "Axial profile"; r.Radial = false; r.Profile = &fs.ProfileAxial; r.cobType = ui->cobFloodTypeA;
        r.ledLambda = ui->ledFloodLambdaA; r.ledSigma = ui->ledFloodSigmaA;
        r.cobDir = ui->cobFloodDirA; r.ledMean = ui->ledFloodMeanA;
        r.leFormula = ui->leFloodFormulaA; r.sbBins = ui->sbFloodBinsA; r.pbCheck = ui->pbFloodCheckA;
        r.cobTableMode = ui->cobFloodTableModeA; r.pbLoad = ui->pbFloodLoadA; r.pbShow = ui->pbFloodShowA;
        FloodProfileUis.push_back(r);
    }
    {
        AFloodProfileUi r; r.Name = "Radial profile"; r.Radial = true; r.Profile = &fs.ProfileSphereRadial; r.cobType = ui->cobFloodTypeS;
        r.ledLambda = ui->ledFloodLambdaS; r.ledSigma = ui->ledFloodSigmaS;
        r.leFormula = ui->leFloodFormulaS; r.sbBins = ui->sbFloodBinsS; r.pbCheck = ui->pbFloodCheckS;
        r.cobTableMode = ui->cobFloodTableModeS; r.pbLoad = ui->pbFloodLoadS; r.pbShow = ui->pbFloodShowS;
       
        FloodProfileUis.push_back(r);
    }

    // shape and axis
    connect(ui->cobFloodShape, &QComboBox::activated, this, [this](int index)
    {
        SimSet.BombSet.FloodSettings.Shape = static_cast<AFloodSettings::EShape>(index);
        AErrorHub::clear();
        SimSet.BombSet.FloodSettings.updateGeoConstRelatedSimProperties();
        updateFloodGui();
        if (AErrorHub::isError()) guitools::message(AErrorHub::getQError(), this);
        emit photonSourcesChanged();
    });
    connect(ui->cobFloodAxis, &QComboBox::activated, this, [this](int index)
    {
        SimSet.BombSet.FloodSettings.Axis = static_cast<AFloodSettings::EAxis>(index);
        updateFloodGui();
        emit photonSourcesChanged();
    });

    // position and sizes
    auto connectEdit = [this](AOneLineTextEdit * edit, double & val, QString & str, const QString & name)
    {
        connect(edit, &AOneLineTextEdit::editingFinished, this, [this, edit, &val, &str, name]()
        {
            processGeoConstAwareEditFinished(edit, str, val, name, this);
        });
    };
    connectEdit(ui->ledFloodCenterX,        fs.X0,            fs.X0Str,            "Flood position X");
    connectEdit(ui->ledFloodCenterY,        fs.Y0,            fs.Y0Str,            "Flood position Y");
    connectEdit(ui->ledFloodCenterZ,        fs.Z0,            fs.Z0Str,            "Flood position Z");
    connectEdit(ui->ledFloodSizeX,          fs.SizeX,         fs.SizeXStr,         "Flood size X");
    connectEdit(ui->ledFloodSizeY,          fs.SizeY,         fs.SizeYStr,         "Flood size Y");
    connectEdit(ui->ledFloodSizeZ,          fs.SizeZ,         fs.SizeZStr,         "Flood size Z");
    connectEdit(ui->ledFloodOuterDiameter,  fs.OuterDiameter, fs.OuterDiameterStr, "Flood outer diameter");
    connectEdit(ui->ledFloodInnerDiameter,  fs.InnerDiameter, fs.InnerDiameterStr, "Flood inner diameter");
    connectEdit(ui->ledFloodOuterDiameterS, fs.SphereOuterDiameter, fs.SphereOuterDiameterStr, "Flood outer diameter");
    connectEdit(ui->ledFloodInnerDiameterS, fs.SphereInnerDiameter, fs.SphereInnerDiameterStr, "Flood inner diameter");
    connectEdit(ui->ledFloodLength,         fs.Length,        fs.LengthStr,        "Flood length");

    // profile rows
    for (const AFloodProfileUi & r : FloodProfileUis)
    {
        AFloodProfile * p = r.Profile;

        connect(r.cobType, &QComboBox::activated, this, [this, r](int index)
        {
            r.Profile->Type = static_cast<AFloodProfile::EType>(index);
            AErrorHub::clear();
            SimSet.BombSet.FloodSettings.updateGeoConstRelatedSimProperties();
            updateFloodProfileRow(r);
            if (AErrorHub::isError()) guitools::message(AErrorHub::getQError(), this);
            emit photonSourcesChanged();
        });

        connectEdit(r.ledLambda, p->AttenuationLength, p->AttenuationLengthStr, "Flood " + r.Name + " attenuation length");
        connectEdit(r.ledSigma,  p->Sigma,             p->SigmaStr,             "Flood " + r.Name + " sigma");
        if (r.ledMean) connectEdit(r.ledMean, p->Mean, p->MeanStr, "Flood " + r.Name + " mean");

        if (r.cobDir)
            connect(r.cobDir, &QComboBox::activated, this, [this, p](int index)
            {
                p->Direction = (index == 0 ? AFloodProfile::Plus : AFloodProfile::Minus);
                emit photonSourcesChanged();
            });

        connect(r.leFormula, &QLineEdit::editingFinished, this, [this, r]()
        {
            if (r.Profile->FormulaText == r.leFormula->text()) return;
            r.Profile->FormulaText = r.leFormula->text();
            emit photonSourcesChanged();
        });
        connect(r.sbBins, &QSpinBox::editingFinished, this, [r]()
        {
            r.Profile->SamplingBins = r.sbBins->value();
        });
        connect(r.pbCheck, &QPushButton::clicked, this, [this, r]()
        {
            double value = 0;
            const AFloodSettings & fs = SimSet.BombSet.FloodSettings;
            const double x = r.Radial ? 0.25*fs.activeInnerDiameter()+0.25*fs.activeOuterDiameter() : 0;
            const QString err = AFloodRuntime::checkFormula(r.leFormula->text(), x, value);
            if (err.isEmpty()) guitools::message(QString("Formula evaluated at x = %1 mm.\nf(x) = %2").arg(x).arg(value), this);
            else               guitools::message(err, this);
        });

        connect(r.cobTableMode, &QComboBox::activated, this, [p](int index)
        {
            p->TableMode = (index == 0 ? AFloodProfile::Points : AFloodProfile::Bins);
        });
        connect(r.pbLoad, &QPushButton::clicked, this, [this, r]()
        {
            const QString fileName = guitools::dialogLoadFile(this, "Load profile table: two columns, x and value", "");
            if (fileName.isEmpty()) return;
            std::vector<std::pair<double,double>> data;
            // The common Flood validator checks every row, including the final one.
            QString err = ftools::loadPairs(fileName, data, false);
            if (err.isEmpty()) err = AFloodRuntime::validateTable(data, r.Radial, r.Name);
            if (!err.isEmpty())
            {
                guitools::message(err, this);
                return;
            }
            r.Profile->Data = data;
            updateFloodProfileRow(r);
            emit photonSourcesChanged();
        });
        connect(r.pbShow, &QPushButton::clicked, this, [this, r]()
        {
            if (r.Profile->Data.empty()) return;   // the button is disabled then
            TGraph * g = new TGraph();
            for (const auto & pair : r.Profile->Data) g->AddPoint(pair.first, pair.second);
            g->SetTitle(r.Name.toLatin1().data());
            g->GetXaxis()->SetTitle(r.Radial ? "Radius, mm" : "Local coordinate, mm");
            emit requestDraw(g, "APL", true, true);
        });


    }

    connect(ui->pbFloodTest, &QPushButton::clicked, this, &APhotSimWin::onFloodTestGeneration);
}

void APhotSimWin::updateFloodGui()
{
    const AFloodSettings & fs = SimSet.BombSet.FloodSettings;

    ui->cobFloodShape->setCurrentIndex(static_cast<int>(fs.Shape));   // emits currentIndexChanged: the .ui switches the pages
    ui->cobFloodAxis->setCurrentIndex(static_cast<int>(fs.Axis));

    ui->ledFloodCenterX->setText(floodNumOrStr(fs.X0, fs.X0Str));
    ui->ledFloodCenterY->setText(floodNumOrStr(fs.Y0, fs.Y0Str));
    ui->ledFloodCenterZ->setText(floodNumOrStr(fs.Z0, fs.Z0Str));
    ui->ledFloodSizeX->setText(floodNumOrStr(fs.SizeX, fs.SizeXStr));
    ui->ledFloodSizeY->setText(floodNumOrStr(fs.SizeY, fs.SizeYStr));
    ui->ledFloodSizeZ->setText(floodNumOrStr(fs.SizeZ, fs.SizeZStr));
    ui->ledFloodOuterDiameter->setText(floodNumOrStr(fs.OuterDiameter, fs.OuterDiameterStr));
    ui->ledFloodInnerDiameter->setText(floodNumOrStr(fs.InnerDiameter, fs.InnerDiameterStr));
    ui->ledFloodOuterDiameterS->setText(floodNumOrStr(fs.SphereOuterDiameter, fs.SphereOuterDiameterStr));
    ui->ledFloodInnerDiameterS->setText(floodNumOrStr(fs.SphereInnerDiameter, fs.SphereInnerDiameterStr));
    ui->ledFloodLength->setText(floodNumOrStr(fs.Length, fs.LengthStr));

    for (const AFloodProfileUi & r : FloodProfileUis)
    {
        const AFloodProfile & p = *r.Profile;
        r.cobType->setCurrentIndex(static_cast<int>(p.Type));   // the .ui switches the parameter page
        r.ledLambda->setText(floodNumOrStr(p.AttenuationLength, p.AttenuationLengthStr));
        r.ledSigma->setText(floodNumOrStr(p.Sigma, p.SigmaStr));
        if (r.ledMean) r.ledMean->setText(floodNumOrStr(p.Mean, p.MeanStr));
        if (r.cobDir)  r.cobDir->setCurrentIndex(p.Direction == AFloodProfile::Plus ? 0 : 1);
        r.leFormula->setText(p.FormulaText);
        r.sbBins->setValue(p.SamplingBins);
        r.cobTableMode->setCurrentIndex(p.TableMode == AFloodProfile::Points ? 0 : 1);
        updateFloodProfileRow(r);
    }

    on_cobFloodShape_currentIndexChanged(ui->cobFloodShape->currentIndex());
    if (FloodTester) FloodTester->refresh();
}

void APhotSimWin::updateFloodProfileRow(const AFloodProfileUi & r)
{
    const bool haveData = !r.Profile->Data.empty();
    r.pbShow->setEnabled(haveData);
    r.pbShow->setToolTip(haveData ? QString("Show the loaded table (%1 points)").arg(r.Profile->Data.size()) : "No table loaded");
}

void APhotSimWin::onFloodTestGeneration()
{
    if (!FloodTester)
    {
        FloodTester = new AFloodTestDialog(SimSet.BombSet, this);
        FloodTester->readFromJson(FloodTesterSettings);
        connect(FloodTester, &AFloodTestDialog::requestDraw, this, &APhotSimWin::requestDraw);
    }
    FloodTester->refresh();
    FloodTester->show();
    FloodTester->raise();
    FloodTester->activateWindow();
}

void APhotSimWin::on_cobFloodShape_currentIndexChanged(int index)
{
    ui->frFloodCylAxis->setVisible(index == 1);
}

