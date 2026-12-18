#include "asensorwindow.h"
#include "ui_asensorwindow.h"
#include "asensorhub.h"
#include "asensormodel.h"
#include "guitools.h"
#include "afiletools.h"
#include "agraphbuilder.h"
#include "aphotonsimhub.h"
#include "amaterialhub.h"
#include "ageoobject.h"
#include "aerrorhub.h"
#include "alightsensorevent.h"

#include <QDoubleValidator>
#include <QCheckBox>
#include <QPlainTextEdit>
#include <QLocale>
#include <QRegularExpression>
#include <QDebug>
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "TGraph.h"
#include "TH2D.h"
#include "TLegend.h"

ASensorWindow::ASensorWindow(QWidget *parent) :
    AGuiWindow("Sens", parent),
    SensHub(ASensorHub::getInstance()),
    ui(new Ui::ASensorWindow)
{
    ui->setupUi(this);

    QDoubleValidator * dv = new QDoubleValidator(this);
    dv->setNotation(QDoubleValidator::ScientificNotation);
    QList<QLineEdit*> list = findChildren<QLineEdit *>();
    foreach(QLineEdit * w, list) if (w->objectName().startsWith("led")) w->setValidator(dv);

    QDoubleValidator * dvp = new QDoubleValidator(this);
    dvp->setNotation(QDoubleValidator::ScientificNotation);
    dvp->setBottom(0);
    foreach(QLineEdit * w, list) if (w->objectName().startsWith("lep")) w->setValidator(dvp);
    QDoubleValidator * ctValidator = new QDoubleValidator(this);
    ctValidator->setNotation(QDoubleValidator::ScientificNotation);
    ctValidator->setBottom(0);
    ctValidator->setLocale(QLocale::c());
    ui->lepCrosstalkProbability->setValidator(ctValidator);
    ui->lepNeighbourProbability->setValidator(ctValidator);
    ui->lepGammaShape->setToolTip("The shape parameter k determines the relative standard deviation: sigma / mean = 1 / sqrt(k). For example, k = 25 gives 20% relative standard deviation. For a desired relative standard deviation r, use k = 1 / r².");
    ui->lepAverageSignalPerPhE->setToolTip("Mean signal per avalanche (including secondary avalanches), not per primary photoelectron.");
    ui->lepAverageSignalPerPhE->setValidator(dv); // signed mean for Constant and Normal
    ui->lepIntegrationTime->setToolTip("Integration time in seconds for dark-count generation only; does not gate photon detection.");
    ui->lepElNoiseSigma->setToolTip("Standard deviation of additive output-referred electronic noise, after individual sensor gain.");

    ui->cbGains_ShowTable->setChecked(false);

    ui->frSiPM->setVisible(ui->cobSensorType->currentIndex() == 1);

    on_cobPDEmodel_currentIndexChanged(ui->cobPDEmodel->currentIndex());

    CellValidator = new QDoubleValidator(this);
    CellValidator->setBottom(0);

    updateGui();
}

ASensorWindow::~ASensorWindow()
{
    delete ui;
}

void ASensorWindow::updateGui()
{
    updateHeader();

    int iModel = ui->cobModel->currentIndex();

    ui->cobModel->clear();
    ui->cobModel->addItems(SensHub.getListOfModelNames());

    if (iModel < 0 || iModel >= SensHub.countModels()) iModel = 0;
    ui->cobModel->setCurrentIndex(iModel);
    on_cobModel_activated(iModel);

    updateModelGui();

    ui->cobAssignmentMode->setCurrentIndex(SensHub.CustomModelAssignmentEnabled ? 1 : 0);

    updateGains();
}

void ASensorWindow::updateModelGui()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel); // can be nullptr

    if (mod)
    {
        ui->leModelName->setText(mod->Name);

        ui->cobSensorType->setCurrentIndex(mod->SiPM ? 1 : 0);
        // Show the actual stored counts, even outside the normal editor range.
        ui->sbPixelsX->setRange(std::min(1, mod->PixelsX), std::max(100000, mod->PixelsX));
        ui->sbPixelsY->setRange(std::min(1, mod->PixelsY), std::max(100000, mod->PixelsY));
        ui->sbPixelsX->setValue(mod->PixelsX);
        ui->sbPixelsY->setValue(mod->PixelsY);
        ui->lepPixelSizeX->setText(QString::number(mod->PixelSizeX));
        ui->lepPixelSizeY->setText(QString::number(mod->PixelSizeY));
        ui->lepPixelSpacingX->setText(QString::number(mod->PixelSpacingX));
        ui->lepPixelSpacingY->setText(QString::number(mod->PixelSpacingY));
        updateNumPixels();

        int modIndex = mod->PDE_model;
        if (modIndex < 0 || modIndex >= ui->cobPDEmodel->count())
        {
            qWarning() << "Unknown PDE model index" << modIndex;
            modIndex = 0;
        }
        ui->cobPDEmodel->setCurrentIndex(modIndex);

        ui->ledEffectivePDE->setText( QString::number(mod->PDE_effective) );

        ui->ledAngularWave->setText( QString::number(mod->Angular_Wavelength) );

        ui->lepAreaStepX->setText(QString::number(mod->StepX));
        ui->lepAreaStepY->setText(QString::number(mod->StepY));

        ui->lepDarkRate->setText(QString::number(mod->DarkCountRate));
        ui->lepIntegrationTime->setText(QString::number(mod->IntegrationTime));

        ui->lepElNoiseSigma->setText(QString::number(mod->ElectronicNoiseSigma));

        int index = 0;
        switch (mod->PhElToSignalModel)
        {
        case ASensorModel::Constant : index = 0; break;
        case ASensorModel::Normal   : index = 1; break;
        case ASensorModel::Gamma    : index = 2; break;
        case ASensorModel::Custom   : index = 3; break;
        default: qWarning() << "Unknown ph.e- to signal model!\nSwitching to \"Constant\"";
        }
        ui->cobSignalModel->setCurrentIndex(index);
        on_cobSignalModel_currentIndexChanged(index);
        //ui->lepElGainFactor->setText(QString::number(mod->ElectronicGainFactor));
        ui->lepAverageSignalPerPhE->setText(QString::number(mod->AverageSignalPerPhEl));
        ui->lepNormalSigma->setText(QString::number(mod->NormalSigma));
        ui->lepGammaShape->setText(QString::number(mod->GammaShape));
    }

    updatePdeButtons();
    updateAngularButtons();
    updateAreaButtons();

    updatePhElToSigButtons();
    updatePromptCrosstalkGui();
}

void ASensorWindow::on_cobModel_activated(int)
{
    onModelIndexChanged();
}

void ASensorWindow::onModelIndexChanged()
{
    int index = ui->cobModel->currentIndex();
    if (index == -1) return;

    int numInUse = SensHub.countSensorsOfModel(index);
    ui->labNumSensorsThisModel->setText(QString::number(numInUse));
    ui->pbRemoveModel->setEnabled( numInUse == 0 );

    updateModelGui();
}

void ASensorWindow::updateHeader()
{
    const bool mismatch = SensHub.CustomModelAssignmentEnabled &&
                          SensHub.CustomModelAssignmentArray.size() != size_t(SensHub.countSensors());
    QString countText = QString::number(SensHub.countSensors());
    if (mismatch) countText += QString(" (%1 assignments!)").arg(qulonglong(SensHub.CustomModelAssignmentArray.size()));
    ui->labNumSensors->setText(countText);
    ui->labNumSensors->setStyleSheet(mismatch ? "color: red;" : "");
    ui->labNumSensors->setToolTip(mismatch ? "Custom assignment size mismatch: correct it or disable custom assignment before optical simulation." : "");
    ui->labNumModels->setText( QString::number(SensHub.countModels()) );

    ui->labDefinedGains->setVisible(SensHub.UseSensorGains);
    ui->labNumGains->setVisible(SensHub.UseSensorGains);
    if (SensHub.UseSensorGains)
    {
        ui->labNumGains->setText( QString::number(SensHub.SensorGains.size()) );
        ui->labGainMissmatch->setVisible( SensHub.countSensors() != SensHub.SensorGains.size() );
        ui->tabWidget->setTabIcon(1, SensHub.countSensors() == SensHub.SensorGains.size() ? QIcon() : guitools::createColorCircleIcon(ui->tabWidget->iconSize(), Qt::red) );
    }
    else
    {
        ui->tabWidget->setTabIcon(1, QIcon());
        ui->labGainMissmatch->setVisible(false);
    }

}

void ASensorWindow::on_cobSensorType_currentIndexChanged(int index)
{
    ui->frSiPM->setVisible(index == 1);
}

void ASensorWindow::on_pbAddNewModel_clicked()
{
    SensHub.addNewModel();
    updateGui();
    int index = SensHub.countModels() - 1;
    ui->cobModel->setCurrentIndex(index);
    on_cobModel_activated(index);
}

void ASensorWindow::on_pbCloneModel_clicked()
{
    SensHub.cloneModel(ui->cobModel->currentIndex());
    updateGui();
    int index = SensHub.countModels() - 1;
    ui->cobModel->setCurrentIndex(index);
    on_cobModel_activated(index);
}

void ASensorWindow::on_pbRemoveModel_clicked()
{
    int iModel = ui->cobModel->currentIndex();

    bool ok = guitools::confirm("Remove this sensor model?", this);
    if (!ok) return;

    QString err = SensHub.removeModel(iModel);
    if (err.isEmpty()) updateGui();
    else guitools::message(err, this);
}

void ASensorWindow::on_leModelName_editingFinished()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    QString oldName = mod->Name;
    mod->Name = ui->leModelName->text();
    if (oldName != mod->Name)
        updateGui();
}

void ASensorWindow::on_ledEffectivePDE_editingFinished()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    bool ok;
    const double pde = ui->ledEffectivePDE->text().toDouble(&ok);
    const QString err = ok ? ASensorModel::checkEffectivePDE(pde) : QString("Invalid numerical PDE value");
    if (!err.isEmpty())
    {
        guitools::message(err, this);
        ui->ledEffectivePDE->setText(QString::number(mod->PDE_effective));
        return;
    }
    mod->PDE_effective = pde;
}

void ASensorWindow::on_cobSensorType_activated(int index)
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    mod->SiPM = (index == 1);
    updatePromptCrosstalkGui();
}

// Validate the edited field only; complete-model validation belongs to runtime initialization.
static bool setPixelCount(int & field, QSpinBox * editor, QWidget * parent)
{
    const int value = editor->value();
    if (value == field) return false;
    if (value < 1 || value > 100000)
    {
        editor->setValue(field);
        guitools::message("Pixel count must be between 1 and 100000", parent);
        return false;
    }
    field = value;
    editor->setRange(1, 100000);
    return true;
}

enum class ScalarRange { Signed, Nonnegative, Positive };

static void setSensorScalar(double & field, QLineEdit * editor, QWidget * parent, ScalarRange range, const QString & label)
{
    bool ok = false;
    const double value = editor->text().toDouble(&ok);
    if (ok && std::isfinite(value) &&
        (range == ScalarRange::Signed || (range == ScalarRange::Nonnegative && value >= 0) ||
         (range == ScalarRange::Positive && value > 0)))
    {
        field = value;
        return;
    }
    editor->setText(QString::number(field));
    const QString requirement = range == ScalarRange::Positive ? "finite and positive" :
                                range == ScalarRange::Nonnegative ? "finite and nonnegative" : "finite";
    guitools::message(label + " must be " + requirement, parent);
}

void ASensorWindow::on_sbPixelsX_editingFinished()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    if (setPixelCount(mod->PixelsX, ui->sbPixelsX, this)) updateNumPixels();
}
void ASensorWindow::on_sbPixelsY_editingFinished()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    if (setPixelCount(mod->PixelsY, ui->sbPixelsY, this)) updateNumPixels();
}
void ASensorWindow::on_lepPixelSizeX_editingFinished()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    setSensorScalar(mod->PixelSizeX, ui->lepPixelSizeX, this, ScalarRange::Positive, "Pixel width");
}
void ASensorWindow::on_lepPixelSizeY_editingFinished()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    setSensorScalar(mod->PixelSizeY, ui->lepPixelSizeY, this, ScalarRange::Positive, "Pixel height");
}
void ASensorWindow::on_lepPixelSpacingX_editingFinished()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    setSensorScalar(mod->PixelSpacingX, ui->lepPixelSpacingX, this, ScalarRange::Nonnegative, "Pixel X spacing");
}
void ASensorWindow::on_lepPixelSpacingY_editingFinished()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    setSensorScalar(mod->PixelSpacingY, ui->lepPixelSpacingY, this, ScalarRange::Nonnegative, "Pixel Y spacing");
}

void ASensorWindow::updateNumPixels()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    const qint64 num = qint64(mod->PixelsX) * mod->PixelsY;
    ui->labNumPixels->setText(QString::number(num));
}

#include "aconfig.h"
//#include "ageometryhub.h"
void ASensorWindow::on_cobAssignmentMode_activated(int index)
{
    if (index == (SensHub.CustomModelAssignmentEnabled ? 1 : 0)) return;
    if (index == 1)
    {
        guitools::message("The assignment mode can be changed to \"Custom\" using scripting!", this);
        ui->cobAssignmentMode->setCurrentIndex(0);
    }
    else
    {
        if (!guitools::confirm("Switching to geometry-based assignment will discard the custom model assignments.\n"
                               "To restore them, reload the original configuration or regenerate them using scripting.\nContinue?", this))
        {
            ui->cobAssignmentMode->setCurrentIndex(1);
            return;
        }
        SensHub.CustomModelAssignmentEnabled = false;
        SensHub.CustomModelAssignmentArray.clear();

        AConfig & Config = AConfig::getInstance();
        Config.updateJSONfromConfig();
        const QString err = Config.updateConfigFromJSON(true);
        if (!err.isEmpty()) guitools::message(err, this);
        //AGeometryHub::getInstance().populateGeoManager();
    }
}

void ASensorWindow::on_pbShowSensorsOfThisModel_clicked()
{
    emit requestShowSensorModels(ui->cobModel->currentIndex());
}

void ASensorWindow::updatePdeButtons()
{
    bool enabled = false;

    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (mod) enabled = !mod->PDE_spectral.empty();

    ui->pbShowPDE->setEnabled(enabled);
    ui->pbRemovePDE->setEnabled(enabled);
}

void ASensorWindow::updateAngularButtons()
{
    bool enabled = false;

    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (mod) enabled = !mod->AngularFactors.empty();

    ui->pbShowAngular->setEnabled(enabled);
    ui->pbRemoveAngular->setEnabled(enabled);
    ui->frAngularWave->setVisible(enabled && ui->cobPDEmodel->currentIndex() == 1);
}

void ASensorWindow::updateAreaButtons()
{
    bool enabled = false;

    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (mod) enabled = !mod->AreaFactors.empty();

    ui->pbShowArea->setEnabled(enabled);
    ui->pbRemoveArea->setEnabled(enabled);
    ui->frAreaSteps->setVisible(enabled);
}

void ASensorWindow::on_pbLoadPDE_clicked()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    QString fname =guitools::dialogLoadFile(this, "Load spectral PDE", "");
    if (fname.isEmpty()) return;

    std::vector<std::pair<double,double>> data;
    QString err = ftools::loadPairs(fname, data, true);
    if (err.isEmpty())
    {
        ASensorModel candidate;
        candidate.PDE_spectral = data;
        err = candidate.checkPDE_spectral();
    }
    if (!err.isEmpty()) { guitools::message(err, this); return; }
    mod->PDE_spectral = data;
    updatePdeButtons();
}

void ASensorWindow::on_pbRemovePDE_clicked()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    mod->PDE_spectral.clear();
    updatePdeButtons();
}

void ASensorWindow::on_pbShowPDE_clicked()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;
    if (mod->PDE_spectral.empty()) return;

    TGraph * gr = AGraphBuilder::graph(mod->PDE_spectral);
    AGraphBuilder::configure(gr, QString("PDE for model%0").arg(iModel), "Wavelength, nm", "PDE");
    gr->SetMinimum(0);
    emit requestDraw(gr, "APL", true, true);
}

void ASensorWindow::on_pbShowAngular_clicked()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;
    if (mod->AngularFactors.empty()) return;

    TGraph * gr = AGraphBuilder::graph(mod->AngularFactors);
    AGraphBuilder::configure(gr, QString("Angular sensitivity for model%0").arg(iModel), "Incidence angle, deg", "");
    emit requestDraw(gr, "APL", true, true);
}
void ASensorWindow::on_pbLoadAngular_clicked()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    QString fname = guitools::dialogLoadFile(this, "Load sensitivity vs angle of incidence [deg].\nShould start from 0 and end with 90 degrees!", "");
    if (fname.isEmpty()) return;

    std::vector<std::pair<double,double>> data;
    QString err = ftools::loadPairs(fname, data, true);
    if (err.isEmpty())
    {
        ASensorModel candidate;
        candidate.AngularFactors = data;
        err = candidate.checkAngularFactors();
    }
    if (!err.isEmpty()) { guitools::message(err, this); return; }
    mod->AngularFactors = data;
    updateAngularButtons();
}
void ASensorWindow::on_pbRemoveAngular_clicked()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    mod->AngularFactors.clear();
    updateAngularButtons();
}

void ASensorWindow::on_pbShowArea_clicked()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;
    if (mod->AreaFactors.empty()) return;

    const size_t xNum = mod->AreaFactors.front().size();
    const size_t yNum = mod->AreaFactors.size();
    const double & xStep = mod->StepX;
    const double & yStep = mod->StepY;

    TH2D * hist2D = new TH2D("", "AreaFactors", xNum, -0.5 * xNum * xStep, 0.5 * xNum * xStep,     yNum, -0.5 * yNum * yStep, 0.5 * yNum * yStep);
    for (size_t iY = 0; iY < yNum; iY++)
        for (size_t iX = 0; iX < xNum; iX++)
            hist2D->Fill(-0.5 * xNum * xStep + (0.5 + iX) * xStep, -0.5 * yNum * yStep + (0.5 + iY) * yStep, mod->AreaFactors[yNum-1 - iY][iX]);

    hist2D->SetXTitle("X, mm");
    hist2D->SetYTitle("Y, mm");
    emit requestDraw(hist2D, "colz", true, true);
}
void ASensorWindow::on_pbLoadArea_clicked()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    QString fname = guitools::dialogLoadFile(this, "Load matrix of area factors", "");
    if (fname.isEmpty()) return;

    std::vector<std::vector<double>> data;
    QString err = ftools::loadMatrix(fname, data);
    if (err.isEmpty())
    {
        ASensorModel candidate;
        candidate.AreaFactors = data;
        candidate.StepX = mod->StepX;
        candidate.StepY = mod->StepY;
        err = candidate.checkAreaFactors();
    }
    if (!err.isEmpty()) { guitools::message(err, this); return; }
    mod->AreaFactors = data;
    // note that the min index of y is on top of the matrix!
    updateAreaButtons();
}
void ASensorWindow::on_pbRemoveArea_clicked()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    mod->AreaFactors.clear();
    updateAreaButtons();
}
void ASensorWindow::on_lepAreaStepX_editingFinished()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    bool ok;
    const double step = ui->lepAreaStepX->text().toDouble(&ok);
    if (!ok || !std::isfinite(step) || step <= 0.0)
    {
        guitools::message("Area response step X must be finite and positive", this);
        ui->lepAreaStepX->setText(QString::number(mod->StepX));
        return;
    }
    mod->StepX = step;
}
void ASensorWindow::on_lepAreaStepY_editingFinished()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    bool ok;
    const double step = ui->lepAreaStepY->text().toDouble(&ok);
    if (!ok || !std::isfinite(step) || step <= 0.0)
    {
        guitools::message("Area response step Y must be finite and positive", this);
        ui->lepAreaStepY->setText(QString::number(mod->StepY));
        return;
    }
    mod->StepY = step;
}

void ASensorWindow::on_pbShowPixelMap_clicked()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

     const QString err = mod->updatePixelGeometry();
     if (!err.isEmpty()) { guitools::message(err, this); return; }
     if (!mod->SiPM) return;
     double dotsPerMin = ui->sbShowResolution->value();

     double & PX = mod->PixelSizeX;
     double & PY = mod->PixelSizeY;
     double & dX = mod->PixelSpacingX;
     double & dY = mod->PixelSpacingY;

     double minX = std::min(PX, dX); if (minX == 0) minX = PX;
     double minY = std::min(PY, dY); if (minY == 0) minY = PY;

     double scaleX = minX / dotsPerMin; // mm per dot
     double scaleY = minY / dotsPerMin; // mm per dot

     double fullSizeX = PX * mod->PixelsX + dX * (mod->PixelsX-1);
     double fullSizeY = PY * mod->PixelsY + dY * (mod->PixelsY-1);

     const double binsX = fullSizeX/scaleX + 1;
     const double binsY = fullSizeY/scaleY + 1;
     if (!std::isfinite(binsX) || !std::isfinite(binsY) || binsX < 1 || binsY < 1
         || (binsX + 2) * (binsY + 2) > std::numeric_limits<int>::max())
     {
         guitools::message("Pixel map resolution exceeds the supported histogram bin count; reduce resolution", this);
         return;
     }
     const int numX = binsX;
     const int numY = binsY;

     //qDebug() << std::fmod(6.3, 2); shows 0.3

     TH2D * h = new TH2D("", "", numX, -0.5*fullSizeX, 0.5*fullSizeX,   numY, -0.5*fullSizeY, 0.5*fullSizeY);

     size_t binX = -1;
     size_t binY = -1;
     size_t oldBinX = -2;
     size_t oldBinY = -2;
     bool bFlag = true;
     bool bFlagOnLineStart = true;
     for (int iy = 0; iy < numY; iy++)
     {
         const double y = iy * scaleY - 0.5*fullSizeY;
         for (int ix = 0; ix < numX; ix++)
         {
             const double x = ix * scaleX - 0.5*fullSizeX;
             const bool isPixel = mod->getPixelHit(x, y, binX, binY);
             //qDebug() << "binY, binX:" << binY << binX;
             if (!isPixel) continue;

             if (binX != oldBinX)
             {
                 bFlag = !bFlag;
                 oldBinX = binX;
             }

             if (binX == 0)
             {
                 if (binY != oldBinY) // new pixel in the line start!
                 {
                     if (bFlag == bFlagOnLineStart) bFlag = !bFlag;
                     bFlagOnLineStart = bFlag;
                     oldBinY = binY;
                 }
                 else bFlag = bFlagOnLineStart;
             }

             h->Fill(x, y, (bFlag ? 5 : 1) );
         }
     }

     h->SetXTitle("Local X, mm");
     h->SetYTitle("Local Y, mm");
     emit requestDraw(h, "col", true, true);
}


void ASensorWindow::on_lepDarkRate_editingFinished()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    setSensorScalar(mod->DarkCountRate, ui->lepDarkRate, this, ScalarRange::Nonnegative, "Dark count rate");
}

void ASensorWindow::on_lepIntegrationTime_editingFinished()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    setSensorScalar(mod->IntegrationTime, ui->lepIntegrationTime, this, ScalarRange::Nonnegative, "Integration time");
}

// These conversions are only for the GUI. The stored FourNeighbours parameter is p.
static double crosstalkFromNeighbour(double p)
{
    return p == 1 ? 1 : -std::expm1(4 * std::log1p(-p));
}

static double neighbourFromCrosstalk(double c)
{
    return c == 1 ? 1 : -std::expm1(0.25 * std::log1p(-c));
}

void ASensorWindow::updatePromptCrosstalkGui()
{
    const ASensorModel * mod = SensHub.model(ui->cobModel->currentIndex());
    const bool visible = mod && mod->SiPM;
    ui->labPromptCrosstalk->setVisible(visible);
    ui->cobPromptCrosstalk->setVisible(visible);
    ui->pbHelpPromptCrosstalk->setVisible(visible);
    ui->frPromptCrosstalkParameters->setVisible(false);
    if (!visible) return;

    using Model = ASensorModel::ECrosstalk;
    const Model mode = mod->PromptCrosstalkModel;
    const bool spatial = mode == Model::FourNeighbours;
    ui->cobPromptCrosstalk->setCurrentIndex(static_cast<int>(mode));
    const bool probability = mode == Model::Linear || mode == Model::Borel || spatial;
    ui->frPromptCrosstalkParameters->setVisible(mode != Model::None);
    ui->frCrosstalkProbability->setVisible(probability);
    ui->frCrosstalkCustom->setVisible(mode == Model::Custom);
    ui->pbShowCrosstalkCustom->setEnabled(!mod->CustomMultiplicity.empty());
    ui->pbRemoveCrosstalkCustom->setEnabled(!mod->CustomMultiplicity.empty());
    ui->labLinkedCrosstalk->setVisible(spatial);
    ui->labNeighbourProbability->setVisible(spatial);
    ui->lepNeighbourProbability->setVisible(spatial);
    if (!probability) return;

    const double value = mode == Model::Linear ? mod->LinearProbability :
                         mode == Model::Borel ? mod->BorelProbability : mod->FourNeighboursProbability;
    const QString err = ASensorModel::checkCrosstalkProbability(mode, value);
    const auto format = [](double x) { return QLocale::c().toString(x, 'g', QLocale::FloatingPointShortest); };
    const QString spatialTip = "Linked probabilities for an isolated interior cell: c = 1 − (1 − p)⁴. Edit either field.";
    ui->labCrosstalkProbability->setText("Crosstalk probability:");
    ui->labCrosstalkProbability->setToolTip(spatial ? spatialTip :
        "Probability of at least one secondary avalanche from an isolated primary.");
    ui->lepCrosstalkProbability->setText(spatial ? (err.isEmpty() ? format(crosstalkFromNeighbour(value)) : QString()) : format(value));
    ui->lepCrosstalkProbability->setCursorPosition(0);
    ui->lepCrosstalkProbability->setModified(false);
    ui->lepCrosstalkProbability->setStyleSheet(!spatial && !err.isEmpty() ? "color: red;" : "");
    ui->lepCrosstalkProbability->setToolTip(spatial ? spatialTip : ui->labCrosstalkProbability->toolTip());

    if (spatial)
    {
        ui->lepNeighbourProbability->setText(format(value));
        ui->lepNeighbourProbability->setCursorPosition(0);
        ui->lepNeighbourProbability->setModified(false);
        ui->lepNeighbourProbability->setStyleSheet(err.isEmpty() ? "" : "color: red;");
        ui->lepNeighbourProbability->setToolTip(err.isEmpty() ? spatialTip : err);
    }
    else if (err.isEmpty())
    {
        const double mean = mode == Model::Linear ? 1 / (1 - value) : 1 / (1 + std::log1p(-value));
        ui->lepCrosstalkProbability->setToolTip(QString("Corresponds to %1 mean avalanche multiplicity (including the primary)")
                                              .arg(mean, 0, 'g', 6));
    }
    else ui->lepCrosstalkProbability->setToolTip(err);
}

void ASensorWindow::on_lepCrosstalkProbability_textEdited(const QString & text)
{
    using Model = ASensorModel::ECrosstalk;
    const Model mode = static_cast<Model>(ui->cobPromptCrosstalk->currentIndex());
    bool ok = false;
    const double c = text.toDouble(&ok);
    if (mode == Model::FourNeighbours)
    {
        if (ok && ASensorModel::checkCrosstalkProbability(mode, c).isEmpty())
            ui->lepNeighbourProbability->setText(QLocale::c().toString(neighbourFromCrosstalk(c), 'g', QLocale::FloatingPointShortest));
        else ui->lepNeighbourProbability->clear();
        ui->lepNeighbourProbability->setCursorPosition(0);
    }
    else if (mode == Model::Linear || mode == Model::Borel)
    {
        if (ok && ASensorModel::checkCrosstalkProbability(mode, c).isEmpty())
        {
            const double mean = mode == Model::Linear ? 1 / (1 - c) : 1 / (1 + std::log1p(-c));
            ui->lepCrosstalkProbability->setToolTip(QString("%1 — mean avalanche multiplicity per primary (including the primary)").arg(mean, 0, 'g', 6));
        }
    }
}

void ASensorWindow::on_lepNeighbourProbability_textEdited(const QString & text)
{
    if (ui->cobPromptCrosstalk->currentIndex() != static_cast<int>(ASensorModel::ECrosstalk::FourNeighbours)) return;
    bool ok = false;
    const double p = text.toDouble(&ok);
    if (ok && ASensorModel::checkCrosstalkProbability(ASensorModel::ECrosstalk::FourNeighbours, p).isEmpty())
        ui->lepCrosstalkProbability->setText(QLocale::c().toString(crosstalkFromNeighbour(p), 'g', QLocale::FloatingPointShortest));
    else ui->lepCrosstalkProbability->clear();
    ui->lepCrosstalkProbability->setCursorPosition(0);
}

void ASensorWindow::on_cobPromptCrosstalk_activated(int index)
{
    ASensorModel * mod = SensHub.model(ui->cobModel->currentIndex());
    if (!mod || index < 0 || index > 4) return;
    mod->PromptCrosstalkModel = static_cast<ASensorModel::ECrosstalk>(index);
    updatePromptCrosstalkGui();
}

void ASensorWindow::on_pbHelpPromptCrosstalk_clicked()
{
    const QString txt = "Prompt optical crosstalk is applied after photon and dark primary avalanches have been registered.\n\n"
        "Linear cascade: each avalanche can trigger one more, giving a geometric multiplicity distribution.\n"
        "Borel: each avalanche can trigger a Poisson-distributed number of additional avalanches.\n"
        "Four neighbours: each avalanche can independently trigger its available nearest neighbours; these can trigger further avalanches.\n"
        "Custom multiplicity: specify the total number of avalanches from one initial avalanche (1 = no crosstalk) and its relative probability.\n\n"
        "Linear, Borel and Custom modify only the signal-generating avalanche count, without additional microcell saturation. "
        "Four neighbours also occupies microcells and accounts for spatial saturation. It requires explicit photon tracing when its probability is nonzero.\n\n"
        "Use primary photon-detection probability (PDE), single-avalanche gain and primary dark count rate. Do not include correlated avalanches in these parameters, the single-hit pulse-height distribution or LRF input when using native crosstalk.";
    guitools::message(txt, this);
}

void ASensorWindow::on_lepCrosstalkProbability_editingFinished()
{
    if (!ui->lepCrosstalkProbability->isModified()) return;
    ASensorModel * mod = SensHub.model(ui->cobModel->currentIndex());
    if (!mod || !mod->SiPM) return;
    using Model = ASensorModel::ECrosstalk;
    const Model mode = mod->PromptCrosstalkModel;
    double * field = nullptr;
    if (mode == Model::Linear) field = &mod->LinearProbability;
    else if (mode == Model::Borel) field = &mod->BorelProbability;
    else if (mode == Model::FourNeighbours) field = &mod->FourNeighboursProbability;
    if (!field) return;
    bool ok = false;
    const double value = ui->lepCrosstalkProbability->text().toDouble(&ok);
    const QString err = ok ? ASensorModel::checkCrosstalkProbability(mode, value) : "Crosstalk probability must be numeric";
    if (err.isEmpty()) *field = mode == Model::FourNeighbours ? neighbourFromCrosstalk(value) : value;
    else guitools::message(err, this);
    updatePromptCrosstalkGui();
}

void ASensorWindow::on_lepNeighbourProbability_editingFinished()
{
    if (!ui->lepNeighbourProbability->isModified()) return;
    ASensorModel * mod = SensHub.model(ui->cobModel->currentIndex());
    if (!mod || !mod->SiPM || mod->PromptCrosstalkModel != ASensorModel::ECrosstalk::FourNeighbours) return;
    bool ok = false;
    const double p = ui->lepNeighbourProbability->text().toDouble(&ok);
    const QString err = ok ? ASensorModel::checkCrosstalkProbability(mod->PromptCrosstalkModel, p) : "Per-neighbour probability must be numeric";
    if (err.isEmpty()) mod->FourNeighboursProbability = p;
    else guitools::message(err, this);
    updatePromptCrosstalkGui();
}

void ASensorWindow::on_pbLoadCrosstalkCustom_clicked()
{
    ASensorModel * mod = SensHub.model(ui->cobModel->currentIndex());
    if (!mod) return;
    const QString fileName = guitools::dialogLoadFile(this, "Load custom crosstalk multiplicity distribution", "");
    if (fileName.isEmpty()) return;
    ASensorModel draft;
    QString err = ftools::loadPairs(fileName, draft.CustomMultiplicity, true);
    if (err.isEmpty()) err = draft.checkCustomMultiplicity();
    if (!err.isEmpty()) { guitools::message(err, this); return; }
    mod->CustomMultiplicity = std::move(draft.CustomMultiplicity);
    updatePromptCrosstalkGui();
}

#include <QDialog>
void ASensorWindow::on_pbEditCrosstalkCustom_clicked()
{
    ASensorModel * mod = SensHub.model(ui->cobModel->currentIndex());
    if (!mod) return;
    QString text;
    for (const auto & entry : mod->CustomMultiplicity)
        text += QString::number(entry.first, 'g', 17) + "  " + QString::number(entry.second, 'g', 17) + "\n";
    QDialog dialog(this);
    dialog.setWindowTitle("Custom crosstalk multiplicity");
    QVBoxLayout * vlay = new QVBoxLayout(&dialog);
        QLabel * info = new QLabel("Column 1: Total avalanches per initial avalanche (1 = no crosstalk, 2 = one additional avalanche, etc).\n"
                                  "Column 2: Relative probability (arbitrary units).");
        info->setWordWrap(true);
        QPlainTextEdit * editor = new QPlainTextEdit(text);
        editor->setLineWrapMode(QPlainTextEdit::NoWrap);
        vlay->addWidget(info);
        vlay->addWidget(editor, 1);
        QHBoxLayout * buttons = new QHBoxLayout();
            QPushButton * cancel = new QPushButton("Cancel");
            QPushButton * accept = new QPushButton("Accept");
            cancel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            accept->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            buttons->addWidget(cancel, 1);
            buttons->addWidget(accept, 1);
        vlay->addLayout(buttons);

    connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    connect(accept, &QPushButton::clicked, &dialog, [&]()
    {
        ASensorModel draft;
        const QRegularExpression separators("[\\s,:]+");
        for (const QString & row : editor->toPlainText().split('\n'))
        {
            const QString line = row.trimmed();
            if (line.isEmpty() || line.startsWith('#')) continue;
            const QStringList fields = line.split(separators, Qt::SkipEmptyParts);
            bool ok1 = false, ok2 = false;
            if (fields.size() == 2)
            {
                const double k = fields[0].toDouble(&ok1), weight = fields[1].toDouble(&ok2);
                if (ok1 && ok2) { draft.CustomMultiplicity.emplace_back(k, weight); continue; }
            }
            guitools::message("Each data row must contain two numbers", &dialog);
            return;
        }
        const QString err = draft.checkCustomMultiplicity();
        if (!err.isEmpty()) { guitools::message(err, &dialog); return; }
        mod->CustomMultiplicity = std::move(draft.CustomMultiplicity);
        dialog.accept();
    });
    dialog.resize(500, 300);
    if (dialog.exec() == QDialog::Accepted) updatePromptCrosstalkGui();
}

void ASensorWindow::on_pbShowCrosstalkCustom_clicked()
{
    const ASensorModel * mod = SensHub.model(ui->cobModel->currentIndex());
    if (!mod || mod->CustomMultiplicity.empty()) return;
    TGraph * graph = AGraphBuilder::graph(mod->CustomMultiplicity);
    AGraphBuilder::configure(graph, "Custom crosstalk multiplicity", "Total avalanche multiplicity", "Relative weight");
    emit requestDraw(graph, "AP", true, true);
}

void ASensorWindow::on_pbRemoveCrosstalkCustom_clicked()
{
    ASensorModel * mod = SensHub.model(ui->cobModel->currentIndex());
    if (!mod) return;
    mod->CustomMultiplicity.clear();
    updatePromptCrosstalkGui();
}

void ASensorWindow::on_lepElNoiseSigma_editingFinished()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    setSensorScalar(mod->ElectronicNoiseSigma, ui->lepElNoiseSigma, this, ScalarRange::Nonnegative, "Electronic noise sigma");
}

void ASensorWindow::on_cobSignalModel_currentIndexChanged(int index)
{
    ui->swSignalModel->setCurrentIndex(index);
    ui->frAverageSignalPerPhEl->setHidden(index == 3);
    ui->swSignalModel->setHidden(index == 0);
}

void ASensorWindow::on_cobSignalModel_activated(int index)
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    switch (index)
    {
    default: qWarning() << "Non-implemented value for PhElToSignalModel, assumong \"Constant\""; // fall-through
    case 0 : mod->PhElToSignalModel = ASensorModel::Constant; break;
    case 1 : mod->PhElToSignalModel = ASensorModel::Normal;   break;
    case 2 : mod->PhElToSignalModel = ASensorModel::Gamma;    break;
    case 3 : mod->PhElToSignalModel = ASensorModel::Custom;   break;
    }
}

/*
void ASensorWindow::on_lepElGainFactor_editingFinished()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    mod->ElectronicGainFactor = ui->lepElGainFactor->text().toDouble();
}
*/

void ASensorWindow::on_lepAverageSignalPerPhE_editingFinished()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    setSensorScalar(mod->AverageSignalPerPhEl, ui->lepAverageSignalPerPhE, this, mod->PhElToSignalModel == ASensorModel::Gamma ? ScalarRange::Positive : ScalarRange::Signed, "Average signal per hit");
}

void ASensorWindow::on_lepNormalSigma_editingFinished()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    setSensorScalar(mod->NormalSigma, ui->lepNormalSigma, this, ScalarRange::Nonnegative, "Normal single-hit sigma");
}

void ASensorWindow::on_lepGammaShape_editingFinished()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    setSensorScalar(mod->GammaShape, ui->lepGammaShape, this, ScalarRange::Positive, "Gamma shape");
}

void ASensorWindow::on_pbLoadCustomPhElSig_clicked()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    QString fname = guitools::dialogLoadFile(this, "Load custom pulse height distribution for single ph.e-", "");
    if (fname.isEmpty()) return;

    std::vector<std::pair<double,double>> data;
    QString err = ftools::loadPairs(fname, data, true);
    if (err.isEmpty())
    {
        ASensorModel dummy;
        dummy.SinglePhElPHS = data;
        err = dummy.checkCustomPHS(true);
        if (err.isEmpty())
        {
            mod->SinglePhElPHS = data;
            updatePhElToSigButtons();
            return;
        }
    }
    guitools::message(err, this);
}

void ASensorWindow::on_pbShowCustomPhElSig_clicked()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;
    if (mod->SinglePhElPHS.empty()) return;

    TGraph * gr = AGraphBuilder::graph(mod->SinglePhElPHS);
    AGraphBuilder::configure(gr, QString("Single ph.e- PHS for model%0").arg(iModel), "Sensor signal", "");
    emit requestDraw(gr, "APL", true, true);
}

void ASensorWindow::on_pbRemoveCustomPhElSig_clicked()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    mod->SinglePhElPHS.clear();
    updatePhElToSigButtons();
}

void ASensorWindow::updatePhElToSigButtons()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    ui->pbShowCustomPhElSig->setDisabled(mod->SinglePhElPHS.empty());
    ui->pbRemoveCustomPhElSig->setDisabled(mod->SinglePhElPHS.empty());
}

void ASensorWindow::updateGains()
{
    ui->cbGains->setChecked(SensHub.UseSensorGains);

    if (ui->cbGains_ShowTable->isChecked()) showTableWithGains();
}

#include <QDialog>
#include <QSpinBox>
#include <QDoubleValidator>
static int    lastSelectedTimes = 100000;
static double lastSelectedPhEl = 1.0;
static bool   lastIncludeElectronicNoise = false;
void ASensorWindow::on_pbTestPhElSignal_clicked()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    ASensorModel testModel;
    testModel.PhElToSignalModel = mod->PhElToSignalModel;
    testModel.AverageSignalPerPhEl = mod->AverageSignalPerPhEl;
    testModel.NormalSigma = mod->NormalSigma;
    testModel.GammaShape = mod->GammaShape;
    testModel.SinglePhElPHS = mod->SinglePhElPHS;
    testModel.ElectronicNoiseSigma = mod->ElectronicNoiseSigma;
    QString err = testModel.updateSignalConversionRuntimeProperties();
    if (!err.isEmpty())
    {
        guitools::message(err, this);
        return;
    }

    QDialog dia(this);
    QDialog * dialog = &dia;
    dialog->setWindowTitle("Ph.e- to signal conversion tester");
    QVBoxLayout * vlay = new QVBoxLayout(dialog);
    QPushButton * pb = new QPushButton("Generate");
    vlay->addWidget(pb);
    QHBoxLayout * lay = new QHBoxLayout();
        lay->addWidget(new QLabel("signal for"));
        QLineEdit * lePE = new QLineEdit(QString::number(lastSelectedPhEl)); lePE->setMaximumWidth(80);
        QDoubleValidator * dv = new QDoubleValidator(dialog); dv->setBottom(0); lePE->setValidator(dv);
        lay->addWidget(lePE);
        lay->addWidget(new QLabel("ph.e-"));
        QSpinBox * sbTimes = new QSpinBox(); sbTimes->setMaximum(1e9); sbTimes->setMinimum(1); sbTimes->setValue(lastSelectedTimes);
        lay->addWidget(sbTimes);
        lay->addWidget(new QLabel("times"));
        lay->addStretch();
    vlay->addLayout(lay);
    QCheckBox * cbNoise = new QCheckBox("Include electronic noise", dialog);
    cbNoise->setChecked(lastIncludeElectronicNoise);
    connect(cbNoise, &QCheckBox::toggled, dialog, [](bool checked) { lastIncludeElectronicNoise = checked; });
    vlay->addWidget(cbNoise);

    auto click = [this, &testModel, dialog, lePE, sbTimes, cbNoise]()
    {
        bool okHits = false;
        const double hits = lePE->text().toDouble(&okHits);
        if (!okHits || !std::isfinite(hits) || hits < 0)
        {
            guitools::message("Invalid hit count", dialog);
            return;
        }
        if (testModel.PhElToSignalModel == ASensorModel::Custom &&
            (std::floor(hits) != hits || hits > std::numeric_limits<int>::max()))
        {
            guitools::message("Custom pulse height sampling requires a representable integer hit count", dialog);
            return;
        }
        lastSelectedPhEl = hits;
        lastSelectedTimes = sbTimes->value();
        if (!cbNoise->isChecked()) testModel.ElectronicNoiseSigma = 0;
        auto hist1D = new TH1D("", "Signal distribution", 100, 0, 0);
        for (int i = 0; i < lastSelectedTimes; i++)
            hist1D->Fill(testModel.convertHitsToSignal(lastSelectedPhEl));
        hist1D->SetXTitle("Sensor signal");
        emit requestDraw(hist1D, "hist", true, true);

        dialog->accept();
    };
    connect(pb, &QPushButton::clicked, this, click);

    dialog->setMinimumWidth(width());
    dialog->show();
    dialog->move(dialog->x(), QCursor::pos().y() - 15);
    dialog->exec();
}

#include "amaterialhub.h"
void ASensorWindow::on_pbCompteEffectivePDE_clicked()
{
    int iSensorModel = ui->cobModel->currentIndex();
    if (iSensorModel < 0 || iSensorModel >= SensHub.countModels())
    {
        guitools::message("Sensor model does not exist!", this);
        return;
    }
    if (SensHub.model(iSensorModel)->PDE_spectral.empty())
    {
        guitools::message("Wavelength-resolved PDE is not defined for this sensor model", this);
        return;
    }

    QDialog dia(this);
    dia.setWindowTitle("Estimate effective PDE");
    QVBoxLayout * mainLay = new QVBoxLayout(&dia);
        QHBoxLayout * lay = new QHBoxLayout();
            lay->addWidget(new QLabel("Primary scintillation from"));
            QComboBox * cobMats = new QComboBox();
            cobMats->addItems(AMaterialHub::getInstance().getListOfMaterialNames());
            lay->addWidget(cobMats);
        mainLay->addLayout(lay);
            QPushButton * pbEst = new QPushButton("Compute mean PDE");
            connect(pbEst, &QPushButton::clicked, &dia, &QDialog::accept);
        mainLay->addWidget(pbEst);

    int res = dia.exec();
    if (res == QDialog::Rejected) return;

    int iMat = cobMats->currentIndex();
    AMaterialHub & MatHub = AMaterialHub::getInstance();
    if (iMat < 0 || iMat >= MatHub.countMaterials() )
    {
        guitools::message("Material does not exist!", this);
        return;
    }
    if (MatHub[iMat]->PrimarySpectrum.empty())
    {
        guitools::message(QString("Primary scintillation emission spectrum is not defined for the selected material"), this);
        return;
    }

    //qDebug() << "Converting data to standart wavelength: From To Nodes"<<WaveFrom<<WaveTo<<WaveNodes;
    const AWaveResSettings & WaveSet = APhotonSimHub::getConstInstance().Settings.WaveSet;
    std::vector<double> spec;
    WaveSet.toStandardBins(MatHub[iMat]->PrimarySpectrum, spec, AWaveResSettings::ExpandWithZero);
    std::vector<double> pde;
    WaveSet.toStandardBins(SensHub.model(iSensorModel)->PDE_spectral, pde, AWaveResSettings::ExpandWithZero);

    double weightedSum = 0;
    double weights = 0;
    for(size_t i = 0; i < spec.size(); i++)
    {
        //qDebug() << i << "sp:" << spec[i] << "pde:" << pde[i];
        weightedSum += spec[i] * pde[i];
        weights     += spec[i];
    }

    if (weights == 0)
    {
        guitools::message("Error: the overlap is zero!", this);
        return;
    }

    ui->ledEffectivePDE->setText(QString::number(weightedSum/weights, 'g', 4));
    on_ledEffectivePDE_editingFinished();
}


void ASensorWindow::on_cbGains_clicked(bool checked)
{
    SensHub.UseSensorGains = checked;

    if (checked)
    {
        if (ui->cbGains_ShowTable->isChecked())
            showTableWithGains();
    }
    else ui->cbGains_ShowTable->setChecked(false);

    updateHeader();
}

void ASensorWindow::on_pbGains_Clear_clicked()
{
    SensHub.SensorGains.resize(SensHub.countSensors());
    std::fill(SensHub.SensorGains.begin(), SensHub.SensorGains.end(), 1.0);

    if (ui->cbGains_ShowTable->isChecked()) showTableWithGains();
    updateHeader();
}

#include "arandomhub.h"
void ASensorWindow::on_pbGains_Randomize_clicked()
{
    bool okMean = false, okSigma = false;
    const double mean = ui->ledGains_Mean->text().toDouble(&okMean);
    const double sigma = ui->ledGains_Sigma->text().toDouble(&okSigma);
    if (!okMean || !okSigma || !std::isfinite(mean) || !std::isfinite(sigma) || mean < 0 || sigma < 0)
    {
        guitools::message("Gain mean and sigma must be finite and nonnegative", this);
        return;
    }
    std::vector<double> values(SensHub.countSensors());
    for (double & value : values)
    {
        const double val = ARandomHub::getInstance().gauss(mean, sigma);
        value = std::trunc(val * 1000.0) / 1000.0;
        if (!std::isfinite(val) || val < 0 || !std::isfinite(value))
        {
            guitools::message("Generated or truncated gain is not finite or is negative; previous gains were preserved", this);
            return;
        }
    }
    SensHub.SensorGains = std::move(values);

    if (ui->cbGains_ShowTable->isChecked()) showTableWithGains();
    updateHeader();
}

void ASensorWindow::showTableWithGains()
{
    ui->twGains->clearContents();

    const size_t num = SensHub.SensorGains.size();
    ui->twGains->setRowCount(num);

    QStringList headerLabels;
    for (size_t iSens = 0; iSens < num; iSens++)
    {
        QLineEdit * te = new QLineEdit("", 0);
        te->setValidator(CellValidator);
        te->setAlignment(Qt::AlignHCenter);
        te->setFrame(false);
        QObject::connect(te, &QLineEdit::editingFinished, this, &ASensorWindow::onGainCellEditingFinished);
        ui->twGains->setCellWidget(iSens, 0, te);

        te->setText( QString::number(SensHub.SensorGains[iSens]) );

        ui->twGains->setRowHeight(iSens, RowHeight);
        headerLabels << QString::number(iSens);
    }

    ui->twGains->setVerticalHeaderLabels(headerLabels);
}

void ASensorWindow::on_cbGains_ShowTable_toggled(bool checked)
{
    ui->twGains->setVisible(checked);
    if (checked) showTableWithGains();

    ui->spGainLower->changeSize(10, 10, QSizePolicy::Minimum,
                                checked? QSizePolicy::Ignored : QSizePolicy::Expanding);
}

void ASensorWindow::onGainCellEditingFinished()
{
    int row = ui->twGains->currentRow();
    if (row >= 0 && row < SensHub.SensorGains.size())
    {
        QWidget * widget = ui->twGains->cellWidget(row, 0);
        QLineEdit * le = dynamic_cast<QLineEdit*>(widget);
        if (le)
        {
            bool ok = false;
            const double value = le->text().toDouble(&ok);
            if (ok && std::isfinite(value) && value >= 0) SensHub.SensorGains[row] = value;
            else
            {
                le->setText(QString::number(SensHub.SensorGains[row]));
                guitools::message("Sensor gain must be finite and nonnegative", this);
            }
        }
        else guitools::message("Cell widget not found!", this);
    }
    else guitools::message("Cell not found!", this);
}

#include <QFileInfo>
void ASensorWindow::on_pbGains_Load_clicked()
{
    QString fileName = guitools::dialogLoadFile(this, "Load gains from a text file", "*.*");
    if (fileName.isEmpty()) return;

    if (!QFileInfo::exists(fileName))
    {
        guitools::message("File does not exist: " + fileName);
        return;
    }

    QFile file(fileName);
    if(!file.open(QIODevice::ReadOnly | QFile::Text))
    {
        guitools::message("Cannot open file: "+fileName);
        return;
    }

    QTextStream in(&file);
    const QRegularExpression rx("(\\ |\\,|\\:|\\t)"); //separators: ' ' or ',' or ':' or '\t'

    std::vector<double> vec;

    while (!in.atEnd())
    {
        const QString line = in.readLine();
        if (line.startsWith('#') || line.startsWith("//")) continue; // it is a comment

        const QStringList fields = line.split(rx, Qt::SkipEmptyParts);
        if (fields.isEmpty()) continue;

        bool bOK;
        double first = fields.first().toDouble(&bOK);
        if (!bOK || !std::isfinite(first) || first < 0)
        {
            guitools::message("Bad format of the file: numeric values are expected");
            return;
        }

        if      (fields.size() == 1)
            vec.push_back(first);
        else if (fields.size() == 2)
        {
            double second = fields[1].toDouble(&bOK);
            if (!bOK || !std::isfinite(second) || second < 0)
            {
                guitools::message("Bad format of the file: numeric values are expected");
                return;
            }
            vec.push_back(second);
        }
    }
    file.close();

    SensHub.SensorGains = vec;

    updateHeader();
    if (ui->cbGains_ShowTable->isChecked()) showTableWithGains();
}

void ASensorWindow::on_pbGains_Save_clicked()
{
    QString fn = guitools::dialogSaveFile(this, "Save gains to text file", "*.*");
    if (fn.isEmpty()) return;

    QString err = ftools::saveArrayOfDoublesToFile(fn, SensHub.SensorGains);
    if (!err.isEmpty()) guitools::message(err, this);
}

void ASensorWindow::on_pbGains_Save_customContextMenuRequested(const QPoint &)
{
    QString fn = guitools::dialogSaveFile(this, "Save gains to text file (with sensor index)", "*.*");
    if (fn.isEmpty()) return;

    const size_t size = SensHub.SensorGains.size();
    std::vector<std::pair<double, double>> vec(size);
    for (size_t i = 0; i < size; i++)
        vec[i] = {i, SensHub.SensorGains[i]};

    QString err = ftools::saveArrayOfDoublePairsToFile(fn, vec);
    if (!err.isEmpty()) guitools::message(err, this);
}

#include "ajsontools.h"
void ASensorWindow::on_actionSave_sensor_triggered()
{
    int iModel = ui->cobModel->currentIndex();
    if (iModel < 0 || iModel >= SensHub.countModels()) return;
    ASensorModel * mod = SensHub.model(iModel);

    QString fn = guitools::dialogSaveFile(this, "Save this sensor model to file", "*.json");
    if (fn.isEmpty()) return;
    if (!fn.endsWith(".json")) fn += ".json";

    QJsonObject json;
    mod->writeToJson(json);
    bool ok = jstools::saveJsonToFile(json, fn);
    if (!ok) guitools::message("Cannot open file for writing!", this);
}

void ASensorWindow::on_actionLoad_sensor_triggered()
{
    QString fn = guitools::dialogLoadFile(this, "Append new sensor model from file", "*.json");
    if (fn.isEmpty()) return;

    QJsonObject json;
    bool ok = jstools::loadJsonFromFile(json, fn);
    if (!ok) guitools::message("Cannot open file for reading!", this);

    const QString previousWarnings = AErrorHub::getQWarning();
    ASensorModel model;
    QString err = model.readFromJson(json);
    if (err.isEmpty()) err = model.checkPDE_spectral();
    if (!err.isEmpty())
    {
        guitools::message(err, this);
        return;
    }

    const QString newWarnings = AErrorHub::getQWarning().mid(previousWarnings.size()).trimmed();
    if (!newWarnings.isEmpty()) guitools::message(newWarnings, this);

    int index = SensHub.addModel(model);
    updateGui();

    ui->cobModel->setCurrentIndex(index);
    onModelIndexChanged();
}

static QString initializeModelForResponsePlot(ASensorHub & hub, int iModel, ASensorModel & model)
{
    std::vector<int> seenSensorMats;
    if (model.PDE_model == 1)
    {
        for (int iSensor = 0; iSensor < hub.countSensors(); ++iSensor)
        {
            const ASensorData * sd = hub.getSensorData(iSensor);
            if (sd->ModelIndex != iModel) continue;
            const int iMat = sd->GeoObj->Material;
            if (std::find(seenSensorMats.begin(), seenSensorMats.end(), iMat) == seenSensorMats.end())
                seenSensorMats.push_back(iMat);
        }
        if (seenSensorMats.empty())
            return "Assign this interface-aware model to a physical sensor before plotting the material-dependent response";
        AMaterialHub::getInstance().updateRuntimeProperties();
    }
    return model.updateDetectionResponseRuntimeProperties(seenSensorMats);
}

void ASensorWindow::on_pbShowPDE_customContextMenuRequested(const QPoint &)
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;
    if (mod->PDE_spectral.empty()) return;
    if (!APhotonSimHub::getConstInstance().Settings.WaveSet.Enabled)
    {
        guitools::message("Enable wavelength resolution to show binned spectral PDE", this);
        return;
    }

    const QString err = initializeModelForResponsePlot(SensHub, iModel, *mod);
    if (!err.isEmpty())
    {
        guitools::message(err, this);
        return;
    }

    const APhotonSimSettings SimSet = APhotonSimHub::getConstInstance().Settings;
    std::vector<double> wave;
    SimSet.WaveSet.getWavelengthBins(wave);

    if (ui->cobPDEmodel->currentIndex() == 0)
    {
        TGraph * gr = AGraphBuilder::graph(wave, mod->PDEbinned);
        AGraphBuilder::configure(gr, QString("BinnedPDE_mod%0").arg(iModel), "Wavelength, nm", "PDE", 4, 20, 1, 4);
        gr->SetMinimum(0);
        emit requestDraw(gr, "APL", true, true);
    }
    else
    {
        for (size_t i = 0; i < mod->_InterfaceAwarePDE.size(); i++)
        {
            int iMat = mod->_InterfaceAwarePDE[i].first;

            TGraph * gr = AGraphBuilder::graph(wave, mod->_InterfaceAwarePDE[i].second.PDEbinned);
            AGraphBuilder::configure(gr, QString("BinnedPDE_%0").arg(AMaterialHub::getConstInstance().getMaterialName(iMat)), "Wavelength, nm", "Conditional PDE", 4, 20, 1, 4);
            gr->SetMinimum(0);
            emit requestDraw(gr, (i == 0 ? "APL" : "PLsame"), true, true);
        }
    }
}

void ASensorWindow::on_pbShowAngular_customContextMenuRequested(const QPoint &)
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;
    if (mod->AngularFactors.empty()) return;

    const QString err = initializeModelForResponsePlot(SensHub, iModel, *mod);
    if (!err.isEmpty())
    {
        guitools::message(err, this);
        return;
    }

    std::vector<double> angles;
    size_t bins = mod->AngularBinned.size();
    for (size_t i = 0; i < mod->AngularBinned.size(); i++) angles.push_back(i * 90.0 / (bins - 1));

    if ( ui->cobPDEmodel->currentIndex() == 0)
    {
        TGraph * gr = AGraphBuilder::graph(angles, mod->AngularBinned);
        AGraphBuilder::configure(gr, QString("Binned angular sensitivity, model%0").arg(iModel), "Incidence angle, deg", "Sensitivity factor", 4, 20, 1, 4);
        gr->SetMinimum(0);
        emit requestDraw(gr, "APL", true, true);
    }
    else
    {
        for (size_t i = 0; i < mod->_InterfaceAwarePDE.size(); i++)
        {
            int iMat = mod->_InterfaceAwarePDE[i].first;
            const AMaterial & mat = *AMaterialHub::getConstInstance()[iMat];
            const QString angleType = mat.Dielectric ? "refracted" : "incident (metal)";
            const QString suffix = QString("_%1_%2").arg(mat.Name).arg(angleType);
            TGraph * gr = AGraphBuilder::graph(angles, mod->_InterfaceAwarePDE[i].second.AngularBinned);
            AGraphBuilder::configure(gr, QString("BinSens") + suffix, "Detection angle, deg", "Sensitivity factor", 4, 20, 1, 4);
            gr->SetMinimum(0);
            emit requestDraw(gr, (i == 0 ? "APL" : "PLsame"), true, true);

            gr = AGraphBuilder::graph(mod->_InterfaceAwarePDE[i].second.AngularCorrected);
            AGraphBuilder::configure(gr, QString("Sens") + suffix, "Detection angle, deg", "Sensitivity factor", 2, 31, 1, 2);
            gr->SetMinimum(0);
            emit requestDraw(gr, "Psame", true, true);
        }
    }
}

void ASensorWindow::on_pbHelpPDEmodeling_clicked()
{
    QString txt = "The detection test takes place after the photon enters a sensor, "
                  "following the actual optical interface processing (Fresnel reflection/refraction or a custom rule).\n\n"
        "The conditional detection probability is the product of three factors:\n"
        "1) Base PDE: effective PDE if the wavelength is undefined or spectral PDE is absent; otherwise the spectral PDE.\n"
        "2) Optional angular factor, usually unity at normal incidence.\n"
        "3) Optional area factor.\n\n"
        "'Simplistic' uses the supplied response directly, as conditional on sensor entry. "
        "For dielectric sensors the angular argument is the refracted angle; for polished metallic interfaces it is the incident angle.\n\n"
        "'Account for the interface' assumes PDE and angular data measured in air and removes the reference Fresnel losses. "
        "Effective PDE uses the effective optical index; spectral PDE uses the corresponding spectral optical index. "
        "For angular correction in wavelength-resolved simulation, the measurement wavelength is evaluated directly from the material table, "
        "independently of the simulation grid (effective index if spectral optical data are absent or wavelength resolution is disabled).\n"
        "Dielectric angular data are remapped to refracted angles. Metallic angular data retain the incident-angle argument; "
        "transfer to other incident media is approximate, and thin-film photocathode optics are not modeled.\n"
        "Points with zero reference transmission are excluded. At unmatched grazing incidence the supplied 90-degree value is ignored. "
        "Beyond the recoverable range, the last corrected value is extended, including zero. "
        "Matched reference indices preserve the original angular response.\n\n"
        "Both models require a valid combined detection probability. Right-click Show to plot the prepared response.\n\n"
        "See test config: General/Optical sim/SensorPdeModelTester.json";
    guitools::message(txt, this);
}

void ASensorWindow::on_ledAngularWave_editingFinished()
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    mod->Angular_Wavelength = ui->ledAngularWave->text().toDouble();
}

void ASensorWindow::on_cobPDEmodel_activated(int index)
{
    int iModel = ui->cobModel->currentIndex();
    ASensorModel * mod = SensHub.model(iModel);
    if (!mod) return;

    mod->PDE_model = index;
    updateAngularButtons();
}
void ASensorWindow::on_cobPDEmodel_currentIndexChanged(int index)
{
    ui->labInAir1->setVisible(index == 1);
    ui->labInAir2->setVisible(index == 1);
    ui->labInAir3->setVisible(index == 1);
}

void ASensorWindow::on_pbCheckTimeFraction_clicked()
{
    ASensorModel * mod = SensHub.model(ui->cobModel->currentIndex());
    if (!mod) return;

    ASensorModel & model = *mod;
    QString err = model.checkDarkCountParameters();
    if (err.isEmpty() && model.SiPM) err = model.checkSiPMGeometry();
    if (err.isEmpty() && model.SiPM) err = model.updatePromptCrosstalkRuntimeProperties();
    if (!err.isEmpty())
    {
        guitools::message(err, this);
        return;
    }
    model.updateDarkCountRuntimeProperties();

    using Model = ASensorModel::ECrosstalk;
    const bool crosstalk = model.SiPM && model.PromptCrosstalkModel != Model::None;
    const bool spatial = crosstalk && model.PromptCrosstalkModel == Model::FourNeighbours &&
                         model.FourNeighboursProbability != 0;
    const int numPixels = model.SiPM ? model.PixelsX * model.PixelsY : 0;
    QBitArray pixels(spatial ? numPixels : 0);
    std::vector<int> work;
    ARandomHub & random = ARandomHub::getInstance();

    const size_t num = 100000;
    std::vector<double> primaries;
    std::vector<double> totals;
    primaries.reserve(num);
    if (crosstalk) totals.reserve(num);
    const QString previousErrors = AErrorHub::getQError();
    for (size_t i = 0; i < num; ++i)
    {
        double hits = 0;
        if (spatial && model._AverageDarkCounts != 0)
        {
            pixels.fill(false);
            work.clear();
            ALightSensorEvent::addSiPMdarkCounts(model, hits, pixels, work, true);
        }
        else if (model.SiPM) // dark-only, fresh map: exactly independent Bernoulli occupancy per pixel
        {
            if (model._PixelDarkFiringProbability == 1) hits = numPixels;
            else if (model._PixelDarkFiringProbability != 0)
                hits = random.binomialFast(numPixels, model._PixelDarkFiringProbability);
        }
        else if (model._AverageDarkCounts != 0)
        {
            int primaryCount = 0;
            if (!random.poissonInt(model._AverageDarkCounts, std::numeric_limits<int>::max(), primaryCount))
            {
                guitools::message("Dark count sample is outside the supported diagnostic count range", this);
                return;
            }
            hits = primaryCount;
        }
        primaries.push_back(hits);
        if (crosstalk)
        {
            if (spatial && hits != 0)
                ALightSensorEvent::applySpatialCrosstalk(model, hits, pixels, work);
            else if (!model.applyStatisticalCrosstalk(hits))
            {
                guitools::message(AErrorHub::getQError().mid(previousErrors.size()).trimmed(), this);
                return;
            }
            totals.push_back(hits);
        }
    }

    // Both populations define the adaptive displayed range.
    const auto primaryRange = std::minmax_element(primaries.begin(), primaries.end());
    double lo = *primaryRange.first, hi = *primaryRange.second;
    if (crosstalk)
    {
        const auto totalRange = std::minmax_element(totals.begin(), totals.end());
        lo = std::min(lo, *totalRange.first);
        hi = std::max(hi, *totalRange.second);
    }
    // Bound the number of display bins for very wide spectra, without dropping samples.
    const double span = hi - lo + 1;
    const double binWidth = std::max(1.0, std::ceil(span / 10000));
    const int requiredBins = static_cast<int>(std::ceil(span / binWidth));
    // Integer bin edges and at most eight primary axis divisions.
    // Extend the upper edge to a complete tick interval; all samples remain in range.
    const int binsPerDivision = (requiredBins + 7) / 8;
    const int divisions = (requiredBins + binsPerDivision - 1) / binsPerDivision;
    const int bins = divisions * binsPerDivision;
    const double from = lo;
    const double to = from + bins * binWidth;
    const double weight = 1.0 / num;
    auto hPrimary = new TH1D("", "Dark avalanche distribution", bins, from, to);
    for (double value : primaries) hPrimary->Fill(value, weight);
    hPrimary->SetLineWidth(2);
    hPrimary->SetLineColor(kBlue + 1);
    hPrimary->SetXTitle("Number of avalanches per event");
    hPrimary->GetXaxis()->SetNdivisions(divisions, false);
    hPrimary->SetMinimum(0);
    hPrimary->SetYTitle(binWidth == 1 ? "Probability" : "Probability per bin");

    TH1D * hTotal = nullptr;
    if (crosstalk)
    {
        hTotal = new TH1D("", "Including crosstalk", bins, from, to);
        for (double value : totals) hTotal->Fill(value, weight);
        hTotal->SetLineWidth(2);
        hTotal->SetLineColor(kRed + 1);
        hTotal->SetLineStyle(2);
        hTotal->GetXaxis()->SetNdivisions(divisions, false);
        hTotal->SetMinimum(0);
        hPrimary->SetMaximum(1.1 * std::max(hPrimary->GetMaximum(), hTotal->GetMaximum()));
    }
    emit requestDraw(hPrimary, "hist", true, true);
    if (hTotal)
    {
        emit requestDraw(hTotal, "hist same", true, true);
        auto legend = new TLegend(0.55, 0.74, 0.88, 0.88);
        legend->AddEntry(hPrimary, "Primary dark avalanches", "l");
        legend->AddEntry(hTotal, "Including crosstalk", "l");
        emit requestDraw(legend, "same", true, true);
    }
}

#include "TPaveText.h"
void ASensorWindow::on_pbCheckTimeFraction_customContextMenuRequested(const QPoint &)
{
    int iSensorModel = ui->cobModel->currentIndex();
    if (iSensorModel < 0 || iSensorModel >= SensHub.countModels())
    {
        guitools::message("Sensor model does not exist!", this);
        return;
    }

    double inteTime = ui->lepIntegrationTime->text().toDouble() * 1e9; // in ns
    if (inteTime == 0)
    {
        guitools::message("Use non-zero integration time", this);
        return;
    }

    QDialog dia(this);
    dia.setWindowTitle("Photon fraction estimator");
    QVBoxLayout * mainLay = new QVBoxLayout(&dia);
    QHBoxLayout * lay = new QHBoxLayout();
    lay->addWidget(new QLabel("Primary scintillation from"));
    QComboBox * cobMats = new QComboBox();
    cobMats->addItems(AMaterialHub::getInstance().getListOfMaterialNames());
    lay->addWidget(cobMats);
    mainLay->addLayout(lay);
    QPushButton * pbEst = new QPushButton("Compute fraction of photons within integration time");
    connect(pbEst, &QPushButton::clicked, &dia, &QDialog::accept);
    mainLay->addWidget(pbEst);

    int res = dia.exec();
    if (res == QDialog::Rejected) return;

    int iMat = cobMats->currentIndex();
    AMaterialHub & MatHub = AMaterialHub::getInstance();
    if (iMat < 0 || iMat >= MatHub.countMaterials() )
    {
        guitools::message("Material does not exist!", this);
        return;
    }
    if (MatHub[iMat]->PrimarySpectrum.empty())
    {
        guitools::message(QString("Primary scintillation emission spectrum is not defined for the selected material"), this);
        return;
    }

    MatHub[iMat]->updateRuntimeOpticalProperties();

    TH1D * h = new TH1D("", "", 100,0,0);
    const size_t numPhot = 100000;
    size_t inside = 0;
    double delta = 1.0 / numPhot;
    for (size_t iPh = 0; iPh < numPhot; iPh++)
    {
        double time = MatHub[iMat]->generatePrimScintTime(ARandomHub::getInstance());
        h->Fill(time, delta);
        if (time < inteTime) inside++;
    }
    double fraction = 1.0 * inside / numPhot;

    h->GetXaxis()->SetTitle("Time, ns");
    emit requestDraw(h, "hist", true, true);

    TPaveText * la = new TPaveText(0.3, 0.5, 0.7, 0.6, "NDC");
    la->SetFillColor(0);
    la->SetBorderSize(1);
    la->SetLineColor(1);
    int alignLeftCenterRight = 0;
    la->SetTextAlign( (alignLeftCenterRight + 1) * 10 + 2);
    la->AddText("Fraction of photons emitted");

    QString frtxt = QString::number(fraction, 'g', 4);
    TString txt = "  within the integration time: " + TString(frtxt.toLatin1().data());
    qDebug() << txt;
    la->AddText(txt);
    emit requestDraw(la, "same", true, true);
}

