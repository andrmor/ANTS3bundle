#include "afunctionalmodelwidget.h"
#include "aonelinetextedit.h"
#include "ageobasedelegate.h"
#include "aphotonsimhub.h"
#include "afiletools.h"
#include "guitools.h"
#include "agraphbuilder.h"

#include <QComboBox>
#include <QGridLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QFontMetrics>
#include <QLocale>
#include <QDoubleValidator>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <cmath>
#include <QPushButton>
#include <QCheckBox>
#include <QDebug>

#include "TGraph.h"

AFunctionalModelWidget::AFunctionalModelWidget(const APhotonFunctionalModel * model, QWidget * parent) :
    QFrame(parent)
{
    MainLayout = new QVBoxLayout(this);
    MainLayout->setContentsMargins(3,0,3,0);

    DoubleValidator = new QDoubleValidator(this);
}

AFunctionalModelWidget * AFunctionalModelWidget::factory(const APhotonFunctionalModel * model, QWidget * parent)
{
    if (!model)
    {
        qWarning() << "Empty photon functional model in widget factory!";
        return new AFunctionalModelWidget_Dummy(model, parent);
    }

    const APFM_Dummy * dm = dynamic_cast<const APFM_Dummy*>(model);
    if (dm) return new AFunctionalModelWidget_Dummy(model, parent);

    const APFM_ThinLens * tlm = dynamic_cast<const APFM_ThinLens*>(model);
    if (tlm) return new AFunctionalModelWidget_ThinLens(tlm, parent);

    const APFM_OpticalFiber * ofm = dynamic_cast<const APFM_OpticalFiber*>(model);
    if (ofm) return new AFunctionalModelWidget_OpticalFiber(ofm, parent);

    const APFM_Filter * fm = dynamic_cast<const APFM_Filter*>(model);
    if (fm) return new AFunctionalModelWidget_Filter(fm, parent);

    const auto * grid = dynamic_cast<const APFM_WireGrid*>(model);
    if (grid) return new AFunctionalModelWidget_WireGrid(grid, parent);

    qWarning() << "Unknown photon functional model in widget factory:" << model->getType();
    return new AFunctionalModelWidget_Dummy(model, parent);
}

QString AFunctionalModelWidget::getModelDatabase()
{
    QString txt = ""
                         "* Basic optics\n"
                         "@Filter Applies a transmission probability on every entry after boundary transmission.<br><br>"
                         "Operating modes<br>"
                         "• Gray uses a constant transmission.<br>"
                         "• Spectral uses linear interpolation on the simulation grid and zero outside the supplied range.<br><br>"
                         "Scalar fallback<br>"
                         "• Used when wavelength resolution is off or the photon wavelength is undefined.<br>"
                         "• A wavelength-resolved non-gray filter requires a spectrum.<br><br>"
                         "Limitations<br>"
                         "• No angle or path-length dependence. Rejected photons terminate without reflection.<br>"
                         "• Material and boundary effects still apply. Avoid counting measured losses twice. #Filter\n"
                         "@WireGrid Geometrical shadow of perfectly absorbing round wires.<br><br>"
                         "• Parallel wires run along local Y. Crossed adds perpendicular wires in the same plane at local z = 0.<br>"
                         "• Zero shifts centre an opening at the origin. Positive shifts move the pattern along the corresponding local axes.<br>"
                         "• Use a box, solid cylinder or full regular polygonal prism without daughters. Thickness must be at least one wire diameter.<br>"
                         "• Use the surrounding material. Avoid scattering, re-emission and internal reflection in the carrier.<br>"
                         "• Each transmitted entry tests a straight ray. Blocked photons terminate at entry. Photons born inside bypass the test.<br>"
                         "• Virtual wires have no effect on particles or drifting electrons.<br><br>"
                         "Note the possibility of visualisation of the wire pattern by clicking 'Show' in the Designer. #WireGrid\n"
                         "@ThinLens Ideal bidirectional lens or equivalent optical assembly.<br><br>"
                         "Optical model<br>"
                         "• Local Z is the optical axis. Both principal planes coincide at local z = 0.<br>"
                         "• Positive focal length converges, negative diverges. Use a paraxial approximation.<br><br>"
                         "Aperture<br>"
                         "• The cross-section at z = 0 defines the aperture. An entering ray must reach it in the forward direction.<br>"
                         "• Other entering rays terminate. Use separate geometry for a stop or housing.<br><br>"
                         "Wavelength dependence<br>"
                         "• Focal length varies linearly between supplied values and stays constant beyond the endpoints.<br>"
                         "• Scalar fallback applies without a spectrum, wavelength resolution or a defined photon wavelength.<br><br>"
                         "Materials and timing<br>"
                         "• Use a transparent, nonscattering volume index-matched to its surroundings.<br>"
                         "• Entry to the plane adds flight time without bulk interactions. Ordinary transport resumes at the plane.<br>"
                         "• No internal assembly delay, aberrations or diffraction are modelled. #Lens\n"
                         "* Tunnels\n"
                         "@OpticalFiber Models light transport in long optical fibers analytically, avoiding the computational cost of tracing individual reflections. "
                         "The two fiber ends can be positioned and oriented independently.<br><br>"
                         "How to configure<br>"
                         "• Use two solid cylinders of equal radius and the same material for endpoints A and B.<br>"
                         "• Link A to B using A’s settings. Select Bidirectional to add the reverse link using B’s settings.<br>"
                         "• Align each cylinder independently. Point local +Z along the incoming beam at A and the outgoing beam at B.<br>"
                         "• Use an absorber to shield any flat face where light should never enter.<br>"
                         "• Select Disabled for unused, unconnected endpoints to let light travel through them normally.<br><br>"
                         "How it works<br>"
                         "• Photons teleport from the entrance surface of A to the exit surface of B.<br>"
                         "• Either flat face accepts light. Entry at local −Z gives exit at local +Z and vice versa. Side entries are rejected.<br>"
                         "• The model uses an equivalent straight fiber of the length you specify, regardless of endpoint spacing.<br>"
                         "• A ray that strikes the fiber wall is lost if its angle to the wall normal is below the cut-off.<br>"
                         "• The ray path, including any reflections, determines the travel time and absorption probability. #Fiber";
    return txt;
}

// ---

AFunctionalModelWidget_Dummy::AFunctionalModelWidget_Dummy(const APhotonFunctionalModel * model, QWidget * parent) :
    AFunctionalModelWidget(model, parent) {}

// ---

AFunctionalModelWidget_ThinLens::AFunctionalModelWidget_ThinLens(const APFM_ThinLens * model, QWidget * parent) :
    AFunctionalModelWidget(model, parent)
{
    QHBoxLayout * lay = new QHBoxLayout(); lay->setContentsMargins(3,0,3,0);

    lay->addWidget(new QLabel("Scalar focal length:"));
    leFocalLength = new QLineEdit(); leFocalLength->setValidator(DoubleValidator);
    connect(leFocalLength, &QLineEdit::editingFinished, this, &AFunctionalModelWidget::modified);
    leFocalLength->setToolTip("Positive for a converging lens, negative for a diverging lens. Zero is invalid.\n"
                              "Used with no spectrum, without wavelength resolution or for an undefined wavelength.");
    lay->addWidget(leFocalLength);
    lay->addWidget(new QLabel("mm"));
    lay->addStretch(2);
    MainLayout->addLayout(lay);

    lay = new QHBoxLayout(); lay->setContentsMargins(3,0,3,0);
    lay->addWidget( new QLabel(QString("    Focal length vs %0:").arg(QChar(0x3bb))) );

    pbShow = new QPushButton("Show", this);
    pbShow->setToolTip("Click for supplied focal lengths in mm. Right-click for focal lengths on the simulation grid.\n"
                       "Linear interpolation between points, constant beyond the endpoints.");
    connect(pbShow, &QPushButton::clicked, this, &AFunctionalModelWidget_ThinLens::onShowClicked);
    pbShow->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(pbShow, &QPushButton::customContextMenuRequested, this, &AFunctionalModelWidget_ThinLens::onShowRightClicked);
    lay->addWidget(pbShow);
    pbLoad = new QPushButton("Load", this);
    pbLoad->setToolTip("Increasing wavelength in nm and focal length in mm. Use all positive or all negative focal lengths.");
    connect(pbLoad, &QPushButton::clicked, this, &AFunctionalModelWidget_ThinLens::onLoadClicked);
    lay->addWidget(pbLoad);
    pbDelete = new QPushButton("X", this); pbDelete->setMaximumWidth(25);
    connect(pbDelete, &QPushButton::clicked, this, &AFunctionalModelWidget_ThinLens::onDeleteClicked);
    lay->addWidget(pbDelete);
    lay->addStretch(1);
    MainLayout->addLayout(lay);

    leFocalLength->setText(QString::number(model->FocalLength_mm, 'g', QLocale::FloatingPointShortest));
    Spectrum = model->FocalLengthSpectrum_mm;
    updateButtons();
}

void AFunctionalModelWidget_ThinLens::updateButtons()
{
    bool bHaveSpectrum = (!Spectrum.empty());

    pbShow->setEnabled(bHaveSpectrum);
    pbDelete->setEnabled(bHaveSpectrum);
}

void AFunctionalModelWidget_ThinLens::onLoadClicked()
{
    QString fileName = guitools::dialogLoadFile(this, "Load file with two columns: wavelength[nm] FocalLength_mm", "Data files (*.txt *.dat); All files (*.*)");
    if (fileName.isEmpty()) return;

    std::vector<std::pair<double,double>> tmp;
    QString err = ftools::loadPairs(fileName, tmp, true);
    if (err.isEmpty()) err = APFM_ThinLens::checkSpectrum(tmp);
    if (!err.isEmpty()) guitools::message("ThinLens spectrum (wavelength in nm, focal length in mm): " + err, this);
    else
    {
        Spectrum = tmp;
        updateButtons();
        emit modified();
    }
}

void AFunctionalModelWidget_ThinLens::onShowClicked()
{
    if (Spectrum.empty()) return;

    TGraph * g = AGraphBuilder::graph(Spectrum);
    AGraphBuilder::configure(g, "Focal length vs wavelength",
                             "Wavelength, nm", "Focal length, mm",
                             2, 20, 1,
                             2, 1,  1);
    emit requestDraw(g, "APL", true, true);
}

void AFunctionalModelWidget_ThinLens::onShowRightClicked(const QPoint &)
{
    const AWaveResSettings & WaveSet = APhotonSimHub::getInstance().Settings.WaveSet;
    if (!WaveSet.Enabled)
    {
        guitools::message("Simulation is currently configured not to be wavelength-resolved!", this);
        return;
    }

    APFM_ThinLens tmpMod;
    tmpMod.FocalLengthSpectrum_mm = Spectrum;
    QString err = tmpMod.updateRuntimeProperties(-1);
    if (!err.isEmpty())
    {
        guitools::message(err, this);
        return;
    }

    if (tmpMod._FocalLengthBinned.empty())
    {
        guitools::message("Wavelength-resolved binned data are empty!", this);
        return;
    }
    else
    {
        std::vector<double> wavelength;
        WaveSet.getWavelengthBins(wavelength);
        TGraph * g = AGraphBuilder::graph(wavelength, tmpMod._FocalLengthBinned);
        AGraphBuilder::configure(g, "Binned focal length vs wavelength",
                                 "Wavelength, nm", "Focal length, mm",
                                 4, 20, 1,
                                 4, 1,  1);
        emit requestDraw(g, "APL", true, true);
    }
}

void AFunctionalModelWidget_ThinLens::onDeleteClicked()
{
    Spectrum.clear();
    updateButtons();
    emit modified();
}

QString AFunctionalModelWidget_ThinLens::updateModel(APhotonFunctionalModel * model)
{
    APFM_ThinLens * tlm = dynamic_cast<APFM_ThinLens*>(model);
    if (tlm)
    {
        tlm->FocalLength_mm = leFocalLength->text().toDouble();
        tlm->FocalLengthSpectrum_mm = Spectrum;
    }
    return "";
}

// ---

AFunctionalModelWidget_OpticalFiber::AFunctionalModelWidget_OpticalFiber(const APFM_OpticalFiber *model, QWidget * parent) :
    AFunctionalModelWidget(model, parent)
{
    QHBoxLayout * lay = new QHBoxLayout(); lay->setContentsMargins(3,0,3,0);

    QLabel * lengthLabel = new QLabel("Length:");
    lay->addWidget(lengthLabel);
    leLength = new AOneLineTextEdit();
    AGeoBaseDelegate::configureHighligherAndCompleter(leLength);
    lengthLabel->setToolTip("Enter a number or a GeoConst expression.\n"
                            "Axial length of the equivalent straight fiber in mm. Endpoint thicknesses are excluded.\n"
                            "Zero transfers the photon in local coordinates without internal reflections, attenuation or delay.\n"
                            "Endpoint rotations and the entrance and exit interfaces still apply.");
    connect(leLength, &AOneLineTextEdit::editingFinished, leLength, &AOneLineTextEdit::updateTooltip);
    connect(leLength, &AOneLineTextEdit::editingFinished, this, &AFunctionalModelWidget::modified);
    lay->addWidget(leLength, 1);
    lay->addWidget(new QLabel("mm  "));
    /*
    lay->addWidget(new QLabel("Core diameter:"));
    leCoreDiameter = new QLineEdit(); leCoreDiameter->setValidator(DoubleValidator);
    connect(leCoreDiameter, &QLineEdit::editingFinished, this, &AFunctionalModelWidget::modified);
    lay->addWidget(leCoreDiameter);
    lay->addWidget(new QLabel("mm"));
    */
    MainLayout->addLayout(lay);

    lay = new QHBoxLayout(); lay->setContentsMargins(3,0,3,0);
    lay->addWidget(new QLabel("Cut-off angle (default):"));
    leMaxAngle = new QLineEdit(); leMaxAngle->setValidator(DoubleValidator);
    leMaxAngle->setMinimumWidth(leMaxAngle->fontMetrics().horizontalAdvance("00.0000000") + 12);
    const QString defaultTip = "The default applies when no spectrum is loaded, wavelength resolution is off, "
                               "or the photon wavelength is undefined.";
    leMaxAngle->setToolTip("Minimum angle of incidence to the wall normal for reflection. For a step-index fiber use asin(nCladding / nCore).\n"
                           "0° reflects at every wall hit. 90° rejects every wall hit. Direct rays are unaffected.\n"
                           + defaultTip);
    connect(leMaxAngle, &QLineEdit::editingFinished, this, &AFunctionalModelWidget::modified);
    lay->addWidget(leMaxAngle);
    lay->addWidget(new QLabel("deg"));
    QPushButton * calculate = new QPushButton("Calculate...");
    calculate->setToolTip("Calculate the default cut-off angle from core and cladding refractive indices at the same wavelength.");
    connect(calculate, &QPushButton::clicked, this, &AFunctionalModelWidget_OpticalFiber::onCalculateClicked);
    lay->addWidget(calculate);
    MainLayout->addLayout(lay);

    lay = new QHBoxLayout(); lay->setContentsMargins(3 + fontMetrics().height(), 0, 3, 0);
    QLabel * waveLabel = new QLabel("Wavelength-resolved:");
    waveLabel->setToolTip("Cut-off angle as a function of wavelength.\n" + defaultTip);
    lay->addWidget(waveLabel);
    pbShowAng = new QPushButton("Show", this);
    connect(pbShowAng, &QPushButton::clicked, this, &AFunctionalModelWidget_OpticalFiber::onShowAngClicked);
    pbShowAng->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(pbShowAng, &QPushButton::customContextMenuRequested, this, &AFunctionalModelWidget_OpticalFiber::onShowAngRightClicked);
    lay->addWidget(pbShowAng);
    pbLoadAng = new QPushButton("Load", this);
    pbLoadAng->setToolTip("Increasing wavelength in nm and cut-off angle in degrees (0 to 90 inclusive).\n"
                          "Linear interpolation between points, constant beyond the endpoints.");
    connect(pbLoadAng, &QPushButton::clicked, this, &AFunctionalModelWidget_OpticalFiber::onLoadAngClicked);
    lay->addWidget(pbLoadAng);
    pbDeleteAng = new QPushButton("X", this); pbDeleteAng->setMaximumWidth(20);
    pbDeleteAng->setToolTip("Clear the spectrum and use the default cut-off angle for all wavelengths.");
    connect(pbDeleteAng, &QPushButton::clicked, this, &AFunctionalModelWidget_OpticalFiber::onDeleteAngClicked);
    lay->addWidget(pbDeleteAng);
    lay->addStretch();
    MainLayout->addLayout(lay);

    /*
    lay = new QHBoxLayout(); lay->setContentsMargins(3,0,3,0);
    lay->addWidget( new QLabel(QString("Effective absortion:")) );
    leAbs = new QLineEdit(); leAbs->setValidator(DoubleValidator);
    leAbs->setToolTip("'Effective' as average photon path can be significantly longer than the fiber length");
    connect(leAbs, &QLineEdit::editingFinished, this, &AFunctionalModelWidget::modified);
    lay->addWidget(leAbs);
    lay->addWidget(new QLabel("mm-1;  "));
    lay->addStretch();
    lay->addWidget(new QLabel(QString("vs %0:").arg(QChar(0x3bb))));
    pbShowAbsorb = new QPushButton("Show", this); pbShowAbsorb->setMaximumWidth(55);
    connect(pbShowAbsorb, &QPushButton::clicked, this, &AFunctionalModelWidget_OpticalFiber::onShowAbsorbClicked);
    pbShowAbsorb->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(pbShowAbsorb, &QPushButton::customContextMenuRequested, this, &AFunctionalModelWidget_OpticalFiber::onShowAbsorbRightClicked);
    lay->addWidget(pbShowAbsorb);
    pbLoadAbsorb = new QPushButton("Load", this);  pbLoadAbsorb->setMaximumWidth(55);
    connect(pbLoadAbsorb, &QPushButton::clicked, this, &AFunctionalModelWidget_OpticalFiber::onLoadAbsorbClicked);
    lay->addWidget(pbLoadAbsorb);
    pbDeleteAbsorb = new QPushButton("X", this); pbDeleteAbsorb->setMaximumWidth(20);
    connect(pbDeleteAbsorb, &QPushButton::clicked, this, &AFunctionalModelWidget_OpticalFiber::onDeleteAbsorbClicked);
    lay->addWidget(pbDeleteAbsorb);
    MainLayout->addLayout(lay);
    */

    //lay = new QHBoxLayout(); lay->setContentsMargins(3,0,3,0);
    //lay->addWidget( new QLabel(QString("    Max angle vs %0:").arg(QChar(0x3bb))) );
    //lay->addStretch();
    //MainLayout->addLayout(lay);

    leLength->setText(model->strLength_mm.isEmpty() ?
                      QString::number(model->Length_mm, 'g', QLocale::FloatingPointShortest) : model->strLength_mm);
    leMaxAngle->setText(QString::number(model->CutOffAngle_deg, 'g', QLocale::FloatingPointShortest));
    AngSpectrum = model->CutOffAngleSpectrum_deg;
    //leAbs->setText(QString::number(model->AbsCoeff));
    //AbsorbSpectrum = model->AbsCoeffSpectrum;
    updateButtons();
}

QString AFunctionalModelWidget_OpticalFiber::updateModel(APhotonFunctionalModel * model)
{
    APFM_OpticalFiber * ofm = dynamic_cast<APFM_OpticalFiber*>(model);
    if (ofm)
    {
        bool ok;
        const QString text = leLength->text();
        if (text.trimmed().isEmpty()) return "Enter a fiber length in mm or a GeoConst expression.";
        const double length = text.toDouble(&ok);
        // Preserve an unchanged numeric expression supplied through JSON.
        const bool numeric = ok && text != ofm->strLength_mm;
        const double cutOff = leMaxAngle->text().toDouble(&ok);
        if (!ok) return "Enter a numerical cut-off angle in degrees.";

        ofm->strLength_mm = numeric ? QString() : text;
        if (numeric) ofm->Length_mm = length;
        ofm->updateGeoConstRelatedProperties();
        ofm->CutOffAngle_deg = cutOff;
        ofm->CutOffAngleSpectrum_deg = AngSpectrum;
    }
    return "";
}

void AFunctionalModelWidget_OpticalFiber::updateButtons()
{
    bool bHaveAngSpectrum = (!AngSpectrum.empty());
    pbShowAng->setEnabled(bHaveAngSpectrum);
    pbShowAng->setToolTip(QString("Show the input spectrum. Number of points: %1.\nRight-click for values on the simulation wavelength grid.")
                          .arg(AngSpectrum.size()));
    pbDeleteAng->setEnabled(bHaveAngSpectrum);

    /*
    bool bHaveAbsorbSpectrum = (!AbsorbSpectrum.empty());
    pbShowAbsorb->setEnabled(bHaveAbsorbSpectrum);
    pbDeleteAbsorb->setEnabled(bHaveAbsorbSpectrum);
    */
}

void AFunctionalModelWidget_OpticalFiber::onCalculateClicked()
{
    QDialog dialog(this);
    dialog.setWindowTitle("Step-index fiber");
    QFormLayout form(&dialog);
    QLineEdit core("1.50"), cladding("1.48");
    core.setValidator(DoubleValidator);
    cladding.setValidator(DoubleValidator);
    QLabel result, aperture;
    form.addRow("Core refractive index", &core);
    form.addRow("Cladding refractive index", &cladding);
    form.addRow("Cut-off angle", &result);
    form.addRow("Numerical aperture", &aperture);
    QDialogButtonBox buttons(QDialogButtonBox::Apply | QDialogButtonBox::Cancel);
    form.addRow(&buttons);
    QPushButton * apply = buttons.button(QDialogButtonBox::Apply);
    connect(apply, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    double angle = 0;
    auto recalculate = [&]()
    {
        bool okCore, okCladding;
        const double nCore = core.text().toDouble(&okCore);
        const double nCladding = cladding.text().toDouble(&okCladding);
        const bool valid = okCore && okCladding && std::isfinite(nCore) && std::isfinite(nCladding) &&
                           nCladding > 0 && nCladding <= nCore;
        apply->setEnabled(valid);
        if (!valid)
        {
            result.setText("Require 0 < nCladding ≤ nCore");
            aperture.clear();
            return;
        }

        const double ratio = nCladding / nCore;
        angle = std::asin(ratio) * (180.0 / std::acos(-1.0));
        result.setText(QString::number(angle, 'g', 10) + "°");
        aperture.setText(QString::number(nCore * std::sqrt((1.0 - ratio) * (1.0 + ratio)), 'g', 10));
    };
    connect(&core, &QLineEdit::textChanged, &dialog, recalculate);
    connect(&cladding, &QLineEdit::textChanged, &dialog, recalculate);
    recalculate();
    if (dialog.exec() != QDialog::Accepted) return;

    leMaxAngle->setText(QString::number(angle, 'g', QLocale::FloatingPointShortest));
    emit modified();
}

void AFunctionalModelWidget_OpticalFiber::onLoadAngClicked()
{
    QString fileName = guitools::dialogLoadFile(this, "Load wavelength (nm) and cut-off angle (deg)", "Data files (*.txt *.dat); All files (*.*)");
    if (fileName.isEmpty()) return;

    std::vector<std::pair<double,double>> tmp;
    QString err = ftools::loadPairs(fileName, tmp, true);
    if (err.isEmpty()) err = APFM_OpticalFiber::checkSpectrum(tmp);
    if (!err.isEmpty()) guitools::message("OpticalFiber spectrum (wavelength in nm, cut-off in degrees): " + err, this);
    else
    {
        AngSpectrum = tmp;
        updateButtons();
        emit modified();
    }
}

void AFunctionalModelWidget_OpticalFiber::onShowAngClicked()
{
    if (AngSpectrum.empty()) return;

    TGraph * g = AGraphBuilder::graph(AngSpectrum);
    AGraphBuilder::configure(g, "Cut-off angle vs wavelength",
                             "Wavelength, nm", "Cut-off angle, deg",
                             2, 20, 1,
                             2, 1,  1);
    emit requestDraw(g, "APL", true, true);
}

void AFunctionalModelWidget_OpticalFiber::onShowAngRightClicked(const QPoint &)
{
    const AWaveResSettings & WaveSet = APhotonSimHub::getInstance().Settings.WaveSet;
    if (!WaveSet.Enabled)
    {
        guitools::message("Simulation is currently configured not to be wavelength-resolved!", this);
        return;
    }

    APFM_OpticalFiber tmpMod;
    tmpMod.CutOffAngleSpectrum_deg = AngSpectrum;
    QString err = tmpMod.updateRuntimeProperties(-1);
    if (!err.isEmpty())
    {
        guitools::message(err, this);
        return;
    }

    if (tmpMod._cutOffAngleSpectrumBinned.empty())
    {
        guitools::message("Wavelength-resolved binned data are empty!", this);
        return;
    }
    else
    {
        std::vector<double> wavelength;
        WaveSet.getWavelengthBins(wavelength);
        TGraph * g = AGraphBuilder::graph(wavelength, tmpMod._cutOffAngleSpectrumBinned);
        AGraphBuilder::configure(g, "Binned cut-off angle vs wavelength",
                                 "Wavelength, nm", "Cut-off angle, deg",
                                 4, 20, 1,
                                 4, 1,  1);
        emit requestDraw(g, "APL", true, true);
    }
}

void AFunctionalModelWidget_OpticalFiber::onDeleteAngClicked()
{
    AngSpectrum.clear();
    updateButtons();
    emit modified();
}

/*
void AFunctionalModelWidget_OpticalFiber::onLoadAbsorbClicked()
{
    QString fileName = guitools::dialogLoadFile(this, "Load file with two columns: wavelength[nm] Absorption[mm-1]", "Data files (*.txt *.dat); All files (*.*)");
    if (fileName.isEmpty()) return;

    std::vector<std::pair<double,double>> tmp;
    QString err = ftools::loadPairs(fileName, tmp, true);
    if (!err.isEmpty()) guitools::message(err, this);
    else
    {
        for (const auto & p : tmp)
        {
            if (p.second < 1e-60)
            {
                guitools::message("Absorption values should be positive!", this);
                return;
            }
        }

        AbsorbSpectrum = tmp;
        updateButtons();
        emit modified();
    }
}

void AFunctionalModelWidget_OpticalFiber::onShowAbsorbClicked()
{
    if (AbsorbSpectrum.empty()) return;

    TGraph * g = AGraphBuilder::graph(AbsorbSpectrum);
    AGraphBuilder::configure(g, "Absorption vs wavelength",
                             "Wavelength, nm", "Absorption, mm-1",
                             2, 20, 1,
                             2, 1,  1);
    emit requestDraw(g, "APL", true, true);
}

void AFunctionalModelWidget_OpticalFiber::onShowAbsorbRightClicked(const QPoint &)
{
    const AWaveResSettings & WaveSet = APhotonSimHub::getInstance().Settings.WaveSet;
    if (!WaveSet.Enabled)
    {
        guitools::message("Simulation is currently configured not to be wavelength-resolved!", this);
        return;
    }

    APFM_OpticalFiber tmpMod;
    tmpMod.AbsCoeffSpectrum = AbsorbSpectrum;
    QString err = tmpMod.updateRuntimeProperties();
    if (!err.isEmpty())
    {
        guitools::message(err, this);
        return;
    }

    if (tmpMod._absCoeffSpectrumBinned.empty())
    {
        guitools::message("Wavelength-resolved binned data are empty!", this);
        return;
    }
    else
    {
        std::vector<double> wavelength;
        WaveSet.getWavelengthBins(wavelength);
        TGraph * g = AGraphBuilder::graph(wavelength, tmpMod._absCoeffSpectrumBinned);
        AGraphBuilder::configure(g, "Absorption vs wavelength",
                                 "Wavelength, nm", "Absorption, mm-1",
                                 4, 20, 1,
                                 4, 1,  1);
        emit requestDraw(g, "APL", true, true);
    }
}

void AFunctionalModelWidget_OpticalFiber::onDeleteAbsorbClicked()
{
    AbsorbSpectrum.clear();
    updateButtons();
    emit modified();
}
*/

// ---

AFunctionalModelWidget_Filter::AFunctionalModelWidget_Filter(const APFM_Filter *model, QWidget * parent) :
    AFunctionalModelWidget(model, parent)
{
    QHBoxLayout * lay = new QHBoxLayout(); lay->setContentsMargins(3,0,3,0);

    cbGray = new QCheckBox("Gray filter");
    connect(cbGray, &QCheckBox::toggled, this, &AFunctionalModelWidget_Filter::onGrayToggled);
    cbGray->setToolTip("Apply the same transmission on every entry, independent of wavelength, angle and path length.\n"
                       "Rejected photons terminate without reflection. Material and boundary effects still apply.");
    lay->addWidget(cbGray);

    lay->addWidget( new QLabel("Transmission"));
    lNonRes = new QLabel("(scalar fallback)");
    lay->addWidget(lNonRes);
    lay->addWidget(new QLabel(":"));

    leTransmission = new QLineEdit(); leTransmission->setValidator(DoubleValidator);
    connect(leTransmission, &QLineEdit::editingFinished, this, &AFunctionalModelWidget::modified);
    leTransmission->setToolTip("Transmission probability [0, 1] for a gray filter. Also used when wavelength resolution\n"
                               "is off or the photon wavelength is undefined. It does not replace a required spectrum.");
    lNonRes->setToolTip(leTransmission->toolTip());
    lay->addWidget(leTransmission);

    lay->addStretch(1);
    MainLayout->addLayout(lay);

    frTrVsLambda = new QFrame();
    {
        lay = new QHBoxLayout(frTrVsLambda); lay->setContentsMargins(3,0,3,0);

        lTrVsLambda = new QLabel(QString("     Transmission vs %0:").arg(QChar(0x3bb)));
        lTrVsLambda->setToolTip("Required in wavelength-resolved spectral mode. Supply increasing wavelengths in nm and transmission in [0, 1].\n"
                                 "Linear interpolation on the simulation grid, zero outside the supplied range.");
        lay->addWidget(lTrVsLambda);

        pbShow = new QPushButton("Show", this);
        pbShow->setToolTip("Click to plot the supplied spectrum. Right-click to see the simulation grid samples.\n"
                           "Check that the grid resolves narrow transmission bands.");
        connect(pbShow, &QPushButton::clicked, this, &AFunctionalModelWidget_Filter::onShowClicked);
        pbShow->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(pbShow, &QPushButton::customContextMenuRequested, this, &AFunctionalModelWidget_Filter::onShowRightClicked);
        lay->addWidget(pbShow);
        pbLoad = new QPushButton("Load", this);
        pbLoad->setToolTip(lTrVsLambda->toolTip());
        connect(pbLoad, &QPushButton::clicked, this, &AFunctionalModelWidget_Filter::onLoadClicked);
        lay->addWidget(pbLoad);
        pbDelete = new QPushButton("X", this); pbDelete->setMaximumWidth(25);
        connect(pbDelete, &QPushButton::clicked, this, &AFunctionalModelWidget_Filter::onDeleteClicked);
        lay->addWidget(pbDelete);
        lay->addStretch(1);
    }
    MainLayout->addWidget(frTrVsLambda);

    leTransmission->setText(QString::number(model->GrayTransmission, 'g', QLocale::FloatingPointShortest));
    cbGray->setChecked(model->Gray);
    Spectrum = model->TransmissionSpectrum;
    updateButtons();
}

QString AFunctionalModelWidget_Filter::updateModel(APhotonFunctionalModel * model)
{
    APFM_Filter * fm = dynamic_cast<APFM_Filter*>(model);
    if (fm)
    {
        fm->Gray = cbGray->isChecked();
        fm->GrayTransmission = leTransmission->text().toDouble();
        fm->TransmissionSpectrum = Spectrum;
    }
    return "";
}

void AFunctionalModelWidget_Filter::updateButtons()
{
    bool bHaveSpectrum = (!Spectrum.empty());

    pbShow->setEnabled(bHaveSpectrum);
    pbDelete->setEnabled(bHaveSpectrum);
}

void AFunctionalModelWidget_Filter::onGrayToggled(bool flag)
{
    lNonRes->setVisible(!flag);
    frTrVsLambda->setVisible(!flag);
    emit modified();
}

void AFunctionalModelWidget_Filter::onLoadClicked()
{
    QString fileName = guitools::dialogLoadFile(this, "Load file with two columns: wavelength[nm] Transmission [0..1]", "Data files (*.txt *.dat); All files (*.*)");
    if (fileName.isEmpty()) return;

    std::vector<std::pair<double,double>> tmp;
    QString err = ftools::loadPairs(fileName, tmp, true);
    if (err.isEmpty()) err = APFM_Filter::checkSpectrum(tmp);
    if (!err.isEmpty()) guitools::message("Filter spectrum (wavelength in nm, transmission): " + err, this);
    else
    {
        Spectrum = tmp;
        updateButtons();
        emit modified();
    }
}

void AFunctionalModelWidget_Filter::onShowClicked()
{
    if (Spectrum.empty()) return;

    TGraph * g = AGraphBuilder::graph(Spectrum);
    AGraphBuilder::configure(g, "Transmission vs wavelength",
                             "Wavelength, nm", "Transmission",
                             2, 20, 1,
                             2, 1,  1);
    emit requestDraw(g, "APL", true, true);
}

void AFunctionalModelWidget_Filter::onShowRightClicked(const QPoint &)
{
    const AWaveResSettings & WaveSet = APhotonSimHub::getInstance().Settings.WaveSet;
    if (!WaveSet.Enabled)
    {
        guitools::message("Simulation is currently configured not to be wavelength-resolved!", this);
        return;
    }

    APFM_Filter tmpMod;
    tmpMod.Gray = false;
    tmpMod.TransmissionSpectrum = Spectrum;
    QString err = tmpMod.updateRuntimeProperties(-1);
    if (!err.isEmpty())
    {
        guitools::message(err, this);
        return;
    }

    if (tmpMod._TransmissionBinned.empty())
    {
        guitools::message("Wavelength-resolved binned data are empty!", this);
        return;
    }
    else
    {
        std::vector<double> wavelength;
        WaveSet.getWavelengthBins(wavelength);
        TGraph * g = AGraphBuilder::graph(wavelength, tmpMod._TransmissionBinned);
        AGraphBuilder::configure(g, "Binned transmission vs wavelength",
                                 "Wavelength, nm", "Transmission",
                                 4, 20, 1,
                                 4, 1,  1);
        emit requestDraw(g, "APL", true, true);
    }
}

void AFunctionalModelWidget_Filter::onDeleteClicked()
{
    Spectrum.clear();
    updateButtons();
    emit modified();
}

// ---

AFunctionalModelWidget_WireGrid::AFunctionalModelWidget_WireGrid(const APFM_WireGrid * model, QWidget * parent) :
    AFunctionalModelWidget(model, parent)
{
    QGridLayout * grid = new QGridLayout();
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(4, 1);
    MainLayout->addLayout(grid);

    cobArrangement = new QComboBox();
    cobArrangement->addItem("Parallel");
    cobArrangement->addItem("Crossed");
    cobArrangement->setCurrentIndex(model->Crossed ? 1 : 0);
    cobArrangement->setToolTip("Parallel wires run along local Y. Crossed adds wires along local X.");
    grid->addWidget(new QLabel("Arrangement"), 0, 0);
    grid->addWidget(cobArrangement, 0, 1, 1, 2);

    auto addField = [this, grid, model](int i, int row, int column, const QString & label, const QString & tip)
    {
        Label[i] = new QLabel(label);
        if (i != APFM_WireGrid::Diameter) Label[i]->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        Label[i]->setToolTip(tip + "\nEnter a number or a GeoConst expression.");
        Edit[i] = new AOneLineTextEdit();
        AGeoBaseDelegate::configureHighligherAndCompleter(Edit[i]);
        Edit[i]->setText(model->Expression[i].isEmpty() ?
                         QString::number(model->Value_mm[i], 'g', QLocale::FloatingPointShortest) : model->Expression[i]);
        connect(Edit[i], &AOneLineTextEdit::editingFinished, Edit[i], &AOneLineTextEdit::updateTooltip);
        connect(Edit[i], &AOneLineTextEdit::editingFinished, this, &AFunctionalModelWidget::modified);
        Unit[i] = new QLabel("mm");
        grid->addWidget(Label[i], row, column);
        grid->addWidget(Edit[i], row, column + 1);
        grid->addWidget(Unit[i], row, column + 2);
    };

    addField(APFM_WireGrid::Diameter, 0, 3, "Diameter",
             "Must fit within the carrier thickness. A shared GeoConst can set both dimensions.");
    addField(APFM_WireGrid::PitchX, 1, 0, "Pitch X",
             "Spacing between wires running along local Y. Must exceed the diameter.");
    addField(APFM_WireGrid::ShiftX, 1, 3, "Shift X",
             "Positive values move the pattern towards +X. Zero centres an opening at x = 0.");
    addField(APFM_WireGrid::PitchY, 2, 0, "Pitch Y",
             "Spacing between wires running along local X. Must exceed the diameter.");
    addField(APFM_WireGrid::ShiftY, 2, 3, "Shift Y",
             "Positive values move the pattern towards +Y. Zero centres an opening at y = 0.");

    updateVisibility();
    connect(cobArrangement, &QComboBox::currentTextChanged, this, [this]()
    {
        updateVisibility();
        emit modified();
    });
}

void AFunctionalModelWidget_WireGrid::updateVisibility()
{
    const bool crossed = (cobArrangement->currentIndex() == 1);
    for (int i : {APFM_WireGrid::PitchY, APFM_WireGrid::ShiftY})
    {
        Label[i]->setVisible(crossed);
        Edit[i]->setVisible(crossed);
        Unit[i]->setVisible(crossed);
    }
}

QString AFunctionalModelWidget_WireGrid::updateModel(APhotonFunctionalModel * model)
{
    auto * grid = dynamic_cast<APFM_WireGrid*>(model);
    if (!grid) return "Expected a WireGrid model.";

    grid->Crossed = (cobArrangement->currentIndex() == 1);
    for (int i = 0; i < APFM_WireGrid::NumFields; ++i)
    {
        const QString text = Edit[i]->text();
        if (text.trimmed().isEmpty())
        {
            if (!grid->isActive(i)) continue;
            return "Enter a number or GeoConst expression for " + Label[i]->text() + ".";
        }
        bool numeric;
        const double value = text.toDouble(&numeric);
        if (numeric && std::isfinite(value) && text != grid->Expression[i])
        {
            grid->Expression[i].clear();
            grid->Value_mm[i] = value;
        }
        else grid->Expression[i] = text;
    }
    return grid->updateGeoConstRelatedProperties();
}
