#ifndef APHOTSIMWIN_H
#define APHOTSIMWIN_H

#include "aphotonsimsettings.h"
#include "aguiwindow.h"

#include <vector>
#include <QJsonObject>

namespace Ui {
class APhotSimWin;
}

class TObject;
class AMonitorHub;
class APhotonBombFileHandler; // tmp ?
class ANodeRecord; // tmp ?
class ASensorDrawWidget;
class AFileHandlerBase;
class APhotonLogHandler;
class APhotonLogSettingsForm;
class AFloodTestDialog;
class AOneLineTextEdit;
class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QPushButton;

// widgets of one Flood profile row (created in the .ui; suffix X, Y, Z (box), R, A (cylinder), S (sphere))
// the parameter pages are switched in the .ui: cobFloodType<S> -> swFloodParam<S>
struct AFloodProfileUi
{
    QString            Name;              // for messages, e.g. "Profile X"
    bool               Radial   = false;
    AFloodProfile    * Profile  = nullptr;

    QComboBox        * cobType      = nullptr;
    AOneLineTextEdit * ledLambda    = nullptr;
    QComboBox        * cobDir       = nullptr;  // axis rows only
    AOneLineTextEdit * ledMean      = nullptr;  // axis rows only
    AOneLineTextEdit * ledSigma     = nullptr;
    QLineEdit        * leFormula    = nullptr;
    QSpinBox         * sbBins       = nullptr;
    QPushButton      * pbCheck      = nullptr;
    QComboBox        * cobTableMode = nullptr;
    QPushButton      * pbLoad       = nullptr;
    QPushButton      * pbShow       = nullptr;
};

class APhotSimWin : public AGuiWindow
{
    Q_OBJECT

public:
    explicit APhotSimWin(QWidget * parent = nullptr);
    ~APhotSimWin();

    void writeToJson(QJsonObject & json) const;
    void readFromJson(const QJsonObject & json);

    void onNewConfigStartedInGui();

public slots:
    void updateGui();

private slots:
    void onProgressReceived(double progress);
    void showSimulationResults();

    void on_pbSimulate_clicked();

    void on_pbdWave_clicked();
    void on_sbMaxNumbPhTransitions_editingFinished();

    void on_cobSimType_activated(int index);
    void on_cobNumPhotonsMode_activated(int index);
    void on_cobNodeGenerationMode_activated(int index);

    void on_ledSingleX_editingFinished();
    void on_ledSingleY_editingFinished();
    void on_ledSingleZ_editingFinished();

    void on_sbFloodNumber_editingFinished();

    void on_sbNumPhotons_editingFinished();
    void on_ledPoissonMean_editingFinished();
    void on_sbNumMin_editingFinished();
    void on_sbNumMax_editingFinished();
    void on_ledGaussSigma_editingFinished();
    void on_ledGaussMean_editingFinished();
    void on_pbNumDistShow_clicked();
    void on_pbNumDistLoad_clicked();
    void on_pbNumDistDelete_clicked();

    void on_pbConfigureOutput_clicked();

    void on_pbSelectTracksFile_clicked();
    void on_pbLoadAndShowTracks_clicked();
    void on_pbSelectStatisticsFile_clicked();
    void on_pbLoadAndShowStatistics_clicked();
    void on_pbShowTransitionDistr_clicked();
    void on_pbShowWaveDistr_clicked();
    void on_pbShowTimeDistr_clicked();
    void on_pbShowAngleDistr_clicked();

    // monitors
    void on_cobMonitor_activated(int index);
    void on_sbMonitorIndex_editingFinished();
    void on_pbNextMonitor_clicked();
    void on_pbChooseMonitorsFile_clicked();
    void on_pbLoadMonitorsData_clicked();
    //
    void on_pbMonitorShowAngle_clicked();
    void on_pbMonitorShowXY_clicked();
    void on_pbMonitorShowTime_clicked();
    void on_pbMonitorShowWaveIndex_clicked();
    void on_pbMonitorShowWavelength_clicked();
    void on_pbShowMonitorHitDistribution_clicked();
    void on_pbShowMonitorTimeOverall_clicked();

    // deposition from file
    void on_pbChangeDepositionFile_clicked();
    void on_leDepositionFile_editingFinished();
    void on_pbAnalyzeDepositionFile_clicked();
    void on_pbCollectDepoFileStatistics_clicked();
    void on_pbAdvancedBombSettings_clicked();
    void on_pbViewDepositionFile_clicked();
    void on_pbHelpDepositionFile_clicked();

    // photon bombs from file
    void on_pbSelectBombsFile_clicked();
    void on_leNodeFileName_editingFinished();
    void on_pbNodeFileChange_clicked();
    void on_pbBombFileCheck_clicked();
    void on_pbBombFileStatistics_clicked();
    void on_pbNodeFilePreview_clicked();
    void on_pbNodeFileHelp_clicked();
    void on_pbShowBombsMultiple_clicked();
    void on_cobNodeGenerationMode_currentIndexChanged(int index);
    void on_pbdUpdateScanSettings_clicked();

    // single photons from file
    void on_leSinglePhotonsFile_editingFinished();
    void on_pbChangeSinglePhotonsFile_clicked();
    void on_pbCheckSinglePhotonsFile_clicked();
    void on_pbSeeStatisticsSinglePhotonsFile_clicked();
    void on_pbViewSinglePhotFile_clicked();
    void on_pbSinglePhotonsHelp_clicked();

    void on_pbChangeWorkingDir_clicked();
    void on_pbLoadAllResults_clicked();

    void on_tbwResults_currentChanged(int index);

    void on_sbEvent_editingFinished();
    void on_pbEventNumberLess_clicked();
    void on_pbEventNumberMore_clicked();
    void on_pbShowEvent_clicked();

    void on_pbChooseSensorSigFile_clicked();
    void on_sbSensorTableColumns_editingFinished();
    void on_cbSensorTableSwap_clicked();
    void on_cbSensorTableHideIndex_clicked();
    void on_pbUpdateSensorIndication_clicked();
    void on_pbSensorStatIndividual_clicked();
    void on_pbSensorStatGroup_clicked();

    void on_pbSelectLogFile_clicked();
    void on_pbPhotonLog_first_clicked();
    void on_pbPhotonLog_next_clicked();
    void on_pbPhotonLog_ShowAll_clicked();

    void on_pbShowWaveDistr_customContextMenuRequested(const QPoint &pos);

    void on_pbAbort_clicked();

    void on_tbwResults_tabBarClicked(int index);

    void on_twSensors_tabBarClicked(int index);


    void on_pbHelpAdvanced_clicked();

    void on_sbLRM_photonsPerNode_editingFinished();
    void on_ledLRF_photoElectrons_editingFinished();
    void on_cobTracingMode_activated(int index);
    void on_cobTracingMode_currentIndexChanged(int index);

    void on_leSkipOutsideMaterial_editingFinished();
    void on_cbSkipByVolume_clicked(bool checked);
    void on_leSkipOutsideVolume_editingFinished();   // !!!*** checks!
    void on_cbSkipByMaterial_clicked(bool checked);

#ifdef USE_MERCURY
    void on_pbLoadLrModel_clicked();
    void on_pbShowLrmExplorer_clicked();
    void on_pbShowLrfPlotter_clicked();
#endif

    void on_cobScintType_activated(int index);
    void on_pbHelpScintType_clicked();

    void on_cbWaveResolved_clicked(bool checked);


    void on_cbSecondAxis_toggled(bool checked);

    void on_cbThirdAxis_toggled(bool checked);

    void on_cbSkipByMaterial_clicked();

    void on_cbSkipByVolume_clicked();

    void on_pbConfigureTracks_clicked();

    void on_cobFloodShape_currentIndexChanged(int index);

private:
    APhotonSimSettings & SimSet;
    const AMonitorHub  & MonitorHub;

    std::vector<AFloodProfileUi> FloodProfileUis;   // X, Y, Z, R, A, S
    AFloodTestDialog * FloodTester = nullptr; // owned by this window, retained when closed
    QJsonObject FloodTesterSettings; // loaded configuration settings before first opening

    Ui::APhotSimWin    * ui        = nullptr;
    ASensorDrawWidget  * gvSensors = nullptr;

    ABombFileSettings      * BombFileSettings = nullptr; // !!!*** tmp, move to simMamager to be accessible from scripts ?
    APhotonBombFileHandler * BombFileHandler  = nullptr; // !!!*** tmp, move to simMamager to be accessible from scripts ?

    AFileSettingsBase * SignalsFileSettings = nullptr;
    AFileHandlerBase  * SignalsFileHandler  = nullptr;

    APhotonLogHandler * LogHandler = nullptr;

    APhotonLogSettingsForm * LogForm = nullptr;

    QPixmap YellowCircle;

    bool bFreshDataLoaded = false;

    std::vector<std::vector<float>> SensorSignals;

    void updatePhotBombGui();
    void updateDepoGui();
    void updateBombFileGui();
    void updatePhotonFileGui();
    void updateGeneralSettingsGui();
    void updateMonitorGui();

    void storeGeneralSettings();

    void disableInterface(bool flag);

    void setGuiEnabled(bool flag); // make it public to use in global disable/enable?

    void doShowEvent();

    void showSensorSignals(bool suppressMessage);
    void showSensorSignalDraw(const std::vector<float> & signalArray, const std::vector<int> & enabledSensors);
    void showSensorSignalTable(const std::vector<float> & signalArray, const std::vector<int> & enabledSensors);
    void fillListEnabledSensors(std::vector<int> & enabledSensors);
    void reshapeSensorSignalTable();
    void loadAllSensorSignals();

    void showBombSingleEvent(bool suppressMessages);
    QString updateBombHandler();

    void loadStatistics(bool suppressMessage);
    void loadMonitorsData(bool suppressMessage);
    void loadAndShowTracks(bool suppressMessage, int selectedEvent = -1);
    void showTracksSingleEvent();

    QString initPhotonLogHandler(); // returns error if any
    void showLogRecord();
    void resetViewportOnNewData();

    void showBombsMultiple(bool showMessages);

    void processGeoConstAwareEditFinished(AOneLineTextEdit * edit, QString & str, double & val, const QString & name, QWidget * parent);

    void updateSettingsYellowWarnings();

    // Flood
    void setupFloodGui();
    void updateFloodGui();
    void updateFloodProfileRow(const AFloodProfileUi & r);
    void onFloodTestGeneration();

signals:
    void requestShowGeometry(bool ActivateWindow = true, bool SAME = true, bool ColorUpdateAllowed = true);
    void requestShowTracks(bool activateWindow = false);
    void requestDraw(TObject * obj, const QString & options, bool transferOwnership, bool focusWindow);

    void requestClearGeoMarkers(int All_Rec_True);
    void requestAddPhotonNodeGeoMarker(const ANodeRecord & record);
    void requestShowGeoMarkers();
    void requestShowPosition(const double * pos, bool keepTracks);
    void requestConfigureExchangeDir();
    void requestShowLrfPlotterDialog();

    void photonSourcesChanged();
};

#endif // APHOTSIMWIN_H
