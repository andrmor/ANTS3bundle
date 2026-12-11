#include "ainterfacewidgetfactory.h"
#include "TH2.h"
#include "ainterfacerule.h"
#include "abasicinterfacerule.h"
#include "ametalinterfacerule.h"
#include "fsnpinterfacerule.h"
#include "asurfaceinterfacerule.h"
#include "aunifiedrule.h"
#include "awaveshifterinterfacerule.h"
#include "aspectralbasicinterfacerule.h"
#include "guitools.h"
#include "aphotonsimhub.h"
#include "agraphbuilder.h"
//#include "agraphwindow.h"
#include "alutinterfacerule.h"
#include "ageomeshhandler.h"
#include "ajsontools.h"

#include <QObject>
#include <QDebug>
#include <QWidget>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QDoubleValidator>
#include <QComboBox>
#include <QPushButton>
#include <QInputDialog>
#include <QLocale>
#include <QJsonObject>
#include <QJsonArray>

#include <cmath>
#include <limits>

#include "TGraph.h"
#include "TH1D.h"

AInterfaceRuleWidget * AInterfaceWidgetFactory::createEditWidget(AInterfaceRule * rule, QWidget * parent)
{
    ASpectralBasicInterfaceRule * spir = dynamic_cast<ASpectralBasicInterfaceRule*>(rule); // has to be before ABasicInterfaceRule
    if (spir) return new ASpectralBasicInterfaceWidget(spir, parent);

    ABasicInterfaceRule * bir = dynamic_cast<ABasicInterfaceRule*>(rule);
    if (bir) return new ABasicInterfaceWidget(bir, parent);

    AMetalInterfaceRule * mir = dynamic_cast<AMetalInterfaceRule*>(rule);
    if (mir) return new AMetalInterfaceWidget(mir, parent);

    FsnpInterfaceRule * fir = dynamic_cast<FsnpInterfaceRule*>(rule);
    if (fir) return new AFsnpInterfaceWidget(fir, parent);

    ASurfaceInterfaceRule * sir = dynamic_cast<ASurfaceInterfaceRule*>(rule);
    if (sir) return new ASurfaceInterfaceWidget(sir, parent);

    AUnifiedRule * uir = dynamic_cast<AUnifiedRule*>(rule);
    if (uir) return new AUnifiedInterfaceWidget(uir, parent);

    AWaveshifterInterfaceRule * wir = dynamic_cast<AWaveshifterInterfaceRule*>(rule);
    if (wir) return new AWaveshifterInterfaceWidget(wir, parent);

    ALutInterfaceRule * lir = dynamic_cast<ALutInterfaceRule*>(rule);
    if (lir) return new ALUTInterfaceWidget(lir, parent);


    qWarning() << "Unknown interface rule!";
    AInterfaceRuleWidget * f = new AInterfaceRuleWidget(parent);
    //f->setFrameStyle(QFrame::Box);
    //f->setFrameStyle(QFrame::StyledPanel);
    f->setMinimumHeight(100);
    return f;
}

ABasicInterfaceWidget::ABasicInterfaceWidget(ABasicInterfaceRule * rule, QWidget * parent) :
    AInterfaceRuleWidget(parent)
{
    QHBoxLayout * hl = new QHBoxLayout(this);
        QVBoxLayout * l = new QVBoxLayout();
            QLabel * lab = new QLabel("Absorption:");
        l->addWidget(lab);
            lab = new QLabel("Specular reflection:");
        l->addWidget(lab);
            lab = new QLabel("Scattering:");
        l->addWidget(lab);
    hl->addLayout(l);
        l = new QVBoxLayout();
            QLineEdit * le = new QLineEdit(QString::number(rule->Abs));
            QDoubleValidator* val = new QDoubleValidator(this);
            val->setNotation(QDoubleValidator::StandardNotation);
            val->setBottom(0);
            //val->setTop(1.0); //Qt(5.8.0) BUG: check does not work
            val->setDecimals(6);
            le->setValidator(val);
            QObject::connect(le, &QLineEdit::editingFinished, [le, rule]() { rule->Abs = le->text().toDouble(); } );
        l->addWidget(le);
            le = new QLineEdit(QString::number(rule->Spec));
            le->setValidator(val);
            QObject::connect(le, &QLineEdit::editingFinished, [le, rule]() { rule->Spec = le->text().toDouble(); } );
        l->addWidget(le);
            le = new QLineEdit(QString::number(rule->Scat));
            le->setValidator(val);
            QObject::connect(le, &QLineEdit::editingFinished, [le, rule]() { rule->Scat = le->text().toDouble(); } );
        l->addWidget(le);
    hl->addLayout(l);
        l = new QVBoxLayout();
            lab = new QLabel("");
        l->addWidget(lab);
            lab = new QLabel("");
        l->addWidget(lab);
            QComboBox* com = new QComboBox();
            com->addItem("Isotropic (4Pi)"); com->addItem("Lambertian, 2Pi back"); com->addItem("Lambertian, 2Pi forward");
            com->setCurrentIndex(rule->ScatterModel);
            QObject::connect(com, static_cast<void (QComboBox::*)(int)>(&QComboBox::activated), [rule](int index) { rule->ScatterModel = index; } );
        l->addWidget(com);
    hl->addLayout(l);
}

AMetalInterfaceWidget::AMetalInterfaceWidget(AMetalInterfaceRule * rule, QWidget * parent) :
    AInterfaceRuleWidget(parent)
{
    QHBoxLayout* hl = new QHBoxLayout(this);
    QVBoxLayout* l = new QVBoxLayout();
    QLabel* lab = new QLabel("Refractive index, real:");
    l->addWidget(lab);
    lab = new QLabel("Extinction coefficient (k):");
    l->addWidget(lab);
    hl->addLayout(l);
    l = new QVBoxLayout();
    QLineEdit* le = new QLineEdit(QString::number(rule->RealN));
    QDoubleValidator* val = new QDoubleValidator(this);
    val->setNotation(QDoubleValidator::StandardNotation);
    val->setDecimals(6);
    le->setValidator(val);
    QObject::connect(le, &QLineEdit::textChanged, [le, rule]()
    {
        bool ok;
        const double n = le->text().toDouble(&ok);
        rule->RealN = ok ? n : std::numeric_limits<double>::quiet_NaN();
    });
    l->addWidget(le);
    le = new QLineEdit(QString::number(std::abs(rule->ImaginaryN)));
    le->setToolTip("Either sign is accepted; the absolute value is used.");
    le->setValidator(val);
    QObject::connect(le, &QLineEdit::textChanged, [le, rule]()
    {
        bool ok;
        const double k = le->text().toDouble(&ok);
        rule->ImaginaryN = ok ? std::abs(k) : std::numeric_limits<double>::quiet_NaN();
    });
    QObject::connect(le, &QLineEdit::editingFinished, [le]()
    {
        bool ok;
        const double k = le->text().toDouble(&ok);
        if (ok && std::isfinite(k) && k < 0.0)
        {
            QString text = le->text().trimmed();
            if (text.startsWith('-')) le->setText(text.mid(1));
        }
    });
    l->addWidget(le);
    hl->addLayout(l);
}

AFsnpInterfaceWidget::AFsnpInterfaceWidget(FsnpInterfaceRule * rule, QWidget * parent) :
    AInterfaceRuleWidget(parent)
{
    QHBoxLayout* l = new QHBoxLayout(this);
        QLabel* lab = new QLabel("Albedo:");
    l->addWidget(lab);
        QLineEdit* le = new QLineEdit(QString::number(rule->Albedo));
        QDoubleValidator* val = new QDoubleValidator(this);
        val->setNotation(QDoubleValidator::StandardNotation);
        val->setBottom(0);
        //val->setTop(1.0); //Qt(5.8.0) BUG: check does not work
        val->setDecimals(6);
        le->setValidator(val);
        QObject::connect(le, &QLineEdit::editingFinished, [le, rule]() { rule->Albedo = le->text().toDouble(); } );
    l->addWidget(le);
}

#include <QCheckBox>
AWaveshifterInterfaceWidget::AWaveshifterInterfaceWidget(AWaveshifterInterfaceRule * rule, QWidget * parent) :
    AInterfaceRuleWidget(parent), Rule(rule)
{
    QVBoxLayout* vl = new QVBoxLayout(this);
        QHBoxLayout* l = new QHBoxLayout();
            QLabel* lab = new QLabel("Reemission generation:");
        l->addWidget(lab);
            QComboBox* com = new QComboBox();
            com->addItem("Isotropic (4Pi)"); com->addItem("Lambertian, 2Pi back"); com->addItem("Lambertian, 2Pi forward");
            com->setCurrentIndex(rule->ReemissionModel);
            QObject::connect(com, static_cast<void (QComboBox::*)(int)>(&QComboBox::activated), [rule](int index) { rule->ReemissionModel = index; } );
        l->addWidget(com);
    vl->addLayout(l);
        l = new QHBoxLayout();
            QVBoxLayout* vv = new QVBoxLayout();
                lab = new QLabel("Reemission probability:");
            vv->addWidget(lab);
                lab = new QLabel("Emission spectrum:");
            vv->addWidget(lab);
        l->addLayout(vv);
            vv = new QVBoxLayout();
                QPushButton* pb = new QPushButton("Load");
                pb->setToolTip("Every line of the file should contain 2 numbers:\nwavelength[nm] reemission_probability[0..1]");
                QObject::connect(pb, &QPushButton::clicked, this, &AWaveshifterInterfaceWidget::loadReemissionProbability);
            vv->addWidget(pb);
                pb = new QPushButton("Load");
                pb->setToolTip("Every line of the file should contain 2 numbers:\nwavelength[nm] relative_intencity[>=0]");
                QObject::connect(pb, &QPushButton::clicked, this, &AWaveshifterInterfaceWidget::loadEmissionSpectrum);
            vv->addWidget(pb);
        l->addLayout(vv);
            vv = new QVBoxLayout();
                pbShowRP = new QPushButton("Show");
                QObject::connect(pbShowRP, &QPushButton::clicked, this, &AWaveshifterInterfaceWidget::showReemissionProbability);
            vv->addWidget(pbShowRP);
                pbShowES = new QPushButton("Show");
                QObject::connect(pbShowES, &QPushButton::clicked, this, &AWaveshifterInterfaceWidget::showEmissionSpectrum);
            vv->addWidget(pbShowES);
        l->addLayout(vv);
            vv = new QVBoxLayout();
                pbShowRPbinned = new QPushButton("Binned");
                QObject::connect(pbShowRPbinned, &QPushButton::clicked, this, &AWaveshifterInterfaceWidget::showBinnedReemissionProbability);
            vv->addWidget(pbShowRPbinned);
                pbShowESbinned = new QPushButton("Binned");
                QObject::connect(pbShowESbinned, &QPushButton::clicked, this, &AWaveshifterInterfaceWidget::showBinnedEmissionSpectrum);
            vv->addWidget(pbShowESbinned);
        l->addLayout(vv);
    vl->addLayout(l);
        QCheckBox * cbIgnoreEnergyConservation = new QCheckBox("Ignore energy conservation");
        cbIgnoreEnergyConservation->setChecked(!rule->ConserveEnergy);
        QObject::connect(cbIgnoreEnergyConservation, &QCheckBox::clicked, [rule](bool checked) { rule->ConserveEnergy = !checked; } );
    vl->addWidget(cbIgnoreEnergyConservation);
        lab = new QLabel("Photons without a defined wavelength are absorbed.");
        lab->setAlignment(Qt::AlignCenter);
    vl->addWidget(lab);
    updateButtons();
}

void AWaveshifterInterfaceWidget::loadReemissionProbability()
{
    QString fileName = guitools::dialogLoadFile(Parent, "Load reemission probability", "Data files (*.dat *.txt);;All files (*)");
    if (fileName.isEmpty()) return;

    QString err = Rule->loadReemissionProbability(fileName);
    if (!err.isEmpty()) guitools::message(err, Parent);

    updateButtons();
}

void AWaveshifterInterfaceWidget::loadEmissionSpectrum()
{
    QString fileName = guitools::dialogLoadFile(Parent, "Load emission spectrum", "Data files (*.dat *.txt);;All files (*)");
    if (fileName.isEmpty()) return;

    QString err = Rule->loadEmissionSpectrum(fileName);
    if (!err.isEmpty()) guitools::message(err, Parent);

    updateButtons();
}

void AWaveshifterInterfaceWidget::showReemissionProbability()
{
    if (Rule->ReemissionProbability.empty())
    {
        guitools::message("No data were loaded", Parent);
        return;
    }

    TGraph * gr = AGraphBuilder::graph(Rule->ReemissionProbability);
    AGraphBuilder::configure(gr, "Reemission probability", "Wavelength, nm", "Reemission probability", 2, 20, 1, 2, 2);
    gr->SetMinimum(0);
    emit requestDraw(gr, "apl", true, true);
}

void AWaveshifterInterfaceWidget::showEmissionSpectrum()
{
    if (Rule->EmissionSpectrum.empty())
    {
        guitools::message("No data were loaded", Parent);
        return;
    }

    TGraph * gr = AGraphBuilder::graph(Rule->EmissionSpectrum);
    AGraphBuilder::configure(gr, "Emission spectrum", "Wavelength, nm", "Relative intensity, a.u.", 4, 20, 1, 4, 2);
    gr->SetMinimum(0);
    emit requestDraw(gr, "apl", true, true);
}

void AWaveshifterInterfaceWidget::showBinnedReemissionProbability()
{
    Rule->initializeWaveResolved();

    const AWaveResSettings & WaveSet = APhotonSimHub::getConstInstance().Settings.WaveSet;
    if (!WaveSet.Enabled)
    {
        guitools::message("Simulation is not wavelength resolved. Photons are absorbed.", Parent);
        return;
    }

    if (Rule->ReemissionProbabilityBinned.empty())
    {
        guitools::message("Invalid or missing re-emission probability table", Parent);
        return;
    }

    std::vector<double> wavelengths;
    WaveSet.getWavelengthBins(wavelengths);
    TGraph * gr = AGraphBuilder::graph(wavelengths, Rule->ReemissionProbabilityBinned);
    //std::vector<double> waveIndexes = WaveSet.getVectorOfIndexes();
    //TGraph * gr = AGraphBuilder::graph(waveIndexes, Rule->ReemissionProbabilityBinned);
    AGraphBuilder::configure(gr, "BinnedReemissionProbability", "Wavelength, nm", "Reemission probability",
                                              2, 20, 1,
                                              2, 2);
    gr->SetMinimum(0);
    emit requestDraw(gr, "apl", true, true);
}

void AWaveshifterInterfaceWidget::showBinnedEmissionSpectrum()
{
    Rule->initializeWaveResolved();

    const AWaveResSettings & WaveSet = APhotonSimHub::getConstInstance().Settings.WaveSet;
    if (!WaveSet.Enabled)
    {
        guitools::message("Simulation is not wavelength resolved. Photons are absorbed.", Parent);
        return;
    }

    const auto & weights = Rule->EmissionSpectrumBinned;
    if (weights.empty())
    {
        guitools::message("Invalid or missing emission spectrum", Parent);
        return;
    }
    const double from = WaveSet.From - 0.5 * WaveSet.Step;
    TH1D * SpectrumCopy = new TH1D("", "Binned emission spectrum", WaveSet.countNodes(),
                                   from, from + WaveSet.Step * WaveSet.countNodes());
    for (int j = 0; j < WaveSet.countNodes(); ++j) SpectrumCopy->SetBinContent(j+1, weights[j]);
    SpectrumCopy->GetXaxis()->SetTitle("Wavelength, nm");
    SpectrumCopy->GetYaxis()->SetTitle("Relative intensity, a.u.");
    emit requestDraw(SpectrumCopy, "hist", true, true);
}

void AWaveshifterInterfaceWidget::updateButtons()
{
    pbShowRP->setDisabled(Rule->ReemissionProbability.empty());
    pbShowES->setDisabled(Rule->EmissionSpectrum.empty());
    bool bWR = APhotonSimHub::getConstInstance().Settings.WaveSet.Enabled;
    pbShowRPbinned->setDisabled(!bWR || Rule->ReemissionProbability.empty());
    pbShowESbinned->setDisabled(!bWR || Rule->EmissionSpectrum.empty());
}

// -------------

ASpectralBasicInterfaceWidget::ASpectralBasicInterfaceWidget(ASpectralBasicInterfaceRule * rule, QWidget * parent) :
    AInterfaceRuleWidget(parent), Rule(rule)
{
    QVBoxLayout* vl = new QVBoxLayout(this);
        QHBoxLayout* l = new QHBoxLayout();
            QLabel* lab = new QLabel("Absorption, reflection and scattering:");
        l->addWidget(lab);
            QPushButton* pb = new QPushButton("Load");
            pb->setToolTip("Every line of the file should contain 4 numbers:\nwavelength[nm] absorption_prob[0..1] reflection_prob[0..1] scattering_prob[0..1]");
            QObject::connect(pb, &QPushButton::clicked, this, &ASpectralBasicInterfaceWidget::loadSpectralData);
        l->addWidget(pb);
            pbShow = new QPushButton("Show");
            QObject::connect(pbShow, &QPushButton::clicked, this, &ASpectralBasicInterfaceWidget::showLoaded);
        l->addWidget(pbShow);
            pbShowBinned = new QPushButton("Binned");
            QObject::connect(pbShowBinned, &QPushButton::clicked, this, &ASpectralBasicInterfaceWidget::showBinned);
        l->addWidget(pbShowBinned);
    vl->addLayout(l);
        l = new QHBoxLayout();
            lab = new QLabel("Scattering model:");
        l->addWidget(lab);
            QComboBox* com = new QComboBox();
            com->addItem("Isotropic (4Pi)"); com->addItem("Lambertian, 2Pi back"); com->addItem("Lambertian, 2Pi forward");
            com->setCurrentIndex(Rule->ScatterModel);
            QObject::connect(com, static_cast<void (QComboBox::*)(int)>(&QComboBox::activated), [rule](int index) { rule->ScatterModel = index; } );
         l->addWidget(com);
    vl->addLayout(l);
         l = new QHBoxLayout();
            lab = new QLabel("For photons with WaveIndex=-1, assume wavelength of:");
         l->addWidget(lab);
            QLineEdit* le = new QLineEdit(QString::number(Rule->effectiveWavelength));
            QDoubleValidator* val = new QDoubleValidator(this);
            val->setNotation(QDoubleValidator::StandardNotation);
            val->setBottom(0);
            val->setDecimals(6);
            le->setValidator(val);
            QObject::connect(le, &QLineEdit::editingFinished, [le, rule]() { rule->effectiveWavelength = le->text().toDouble(); } );
        l->addWidget(le);
            lab = new QLabel("nm");
        l->addWidget(lab);
    vl->addLayout(l);

    updateButtons();
}

void ASpectralBasicInterfaceWidget::loadSpectralData()
{
    QString fileName = guitools::dialogLoadFile(this, "Load data from file", "Data files (*.dat *.txt);;All files (*.*)");
    if (fileName.isEmpty()) return;

    QString err = Rule->loadData(fileName);
    if (!err.isEmpty()) guitools::message(err, this);
    else updateButtons();
}

void ASpectralBasicInterfaceWidget::showLoaded()
{
    std::vector<double> fresnel(Rule->Wave.size());
    double max = 0.01;
    for (size_t i = 0; i < Rule->Wave.size(); i++)
    {
        fresnel[i] = 1.0 - Rule->ProbLoss[i] - Rule->ProbRef[i] - Rule->ProbDiff[i];
        max = std::max({max, Rule->ProbLoss[i],  Rule->ProbRef[i], Rule->ProbDiff[i], fresnel[i]});
    }

    TGraph * gLoss = AGraphBuilder::graph(Rule->Wave, Rule->ProbLoss);
    AGraphBuilder::configure(gLoss, "Absorption", "Wavelength, nm", "Probability", 2, 20, 1, 2);
    gLoss->SetMinimum(0);
    gLoss->SetMaximum(max);
    emit requestDraw(gLoss, "ALP", true, false);

    TGraph * gRef = AGraphBuilder::graph(Rule->Wave, Rule->ProbRef);
    AGraphBuilder::configure(gRef, "Specular reflection", "Wavelength, nm", "Probability", 4, 21, 1, 4);
    emit requestDraw(gRef, "LPsame", true, false);

    TGraph* gDiff = AGraphBuilder::graph(Rule->Wave, Rule->ProbDiff);
    AGraphBuilder::configure(gDiff, "Diffuse scattering", "Wavelength, nm", "Probability", 7, 22, 1, 7);
    emit requestDraw(gDiff, "LPsame", true, false);

    TGraph* gFr = AGraphBuilder::graph(Rule->Wave, fresnel);
    AGraphBuilder::configure(gFr, "Fresnel", "Wavelength, nm", "Probability", 1, 24, 1, 1, 1, 1);
    emit requestDraw(gFr, "LPsame", true, true);

    emit requestDrawLegend(0.7,0.8, 0.95,0.95, "");
}

void ASpectralBasicInterfaceWidget::showBinned()
{
    const QString err = Rule->checkOverrideData();
    if (!err.isEmpty())
    {
        guitools::message(err, Parent);
        return;
    }
    Rule->initializeWaveResolved();

    const AWaveResSettings & WaveSet = APhotonSimHub::getConstInstance().Settings.WaveSet;
    if (!WaveSet.Enabled)
    {
        QString s =  "Simulation is configured as not wavelength-resolved\n";
        s +=         "All photons will have the same properties:\n";
        s += QString("Absorption: %1").arg(Rule->EffectiveAbs) + "\n";
        s += QString("Specular reflection: %1").arg(Rule->EffectiveSpec) + "\n";
        s += QString("Scattering: %1").arg(Rule->EffectiveScat);
        guitools::message(s, Parent);
        return;
    }

    std::vector<double> waveIndexes = WaveSet.getVectorOfIndexes();

    std::vector<double> fresnel(waveIndexes.size());
    double max = 0.01;
    for (size_t i = 0; i < waveIndexes.size(); i++)
    {
        fresnel[i] = 1.0 - Rule->ProbLossBinned[i] - Rule->ProbRefBinned[i] - Rule->ProbDiffBinned[i];
        max = std::max({max, Rule->ProbLossBinned[i],  Rule->ProbRefBinned[i], Rule->ProbDiffBinned[i], fresnel[i]});
    }

    TGraph * gLoss = AGraphBuilder::graph(waveIndexes, Rule->ProbLossBinned);
    AGraphBuilder::configure(gLoss, "Absorption", "WaveIndex", "Probability", 2, 20, 1, 2);
    gLoss->SetMinimum(0);
    gLoss->SetMaximum(max);
    emit requestDraw(gLoss, "AP", true, false);

    TGraph * gRef = AGraphBuilder::graph(waveIndexes, Rule->ProbRefBinned);
    AGraphBuilder::configure(gRef, "Specular reflection", "WaveIndex", "Probability", 4, 21, 1, 4);
    emit requestDraw(gRef, "Psame", true, false);

    TGraph* gDiff = AGraphBuilder::graph(waveIndexes, Rule->ProbDiffBinned);
    AGraphBuilder::configure(gDiff, "Diffuse scattering", "WaveIndex", "Probability", 7, 22, 1, 7);
    emit requestDraw(gDiff, "Psame", true, false);

    TGraph* gFr = AGraphBuilder::graph(waveIndexes, fresnel);
    AGraphBuilder::configure(gFr, "Fresnel", "WaveIndex", "Probability", 1, 24, 1, 1, 1, 1);
    emit requestDraw(gFr, "Psame", true, true);

    emit requestDrawLegend(0.7,0.8, 0.95,0.95, "");
}

void ASpectralBasicInterfaceWidget::updateButtons()
{
    pbShow->setDisabled(Rule->Wave.empty());
}

// -------

ASurfaceInterfaceWidget::ASurfaceInterfaceWidget(ASurfaceInterfaceRule * rule, QWidget * parent) :
    AInterfaceRuleWidget(parent)
{
    QHBoxLayout* l = new QHBoxLayout(this);
        QLabel* lab = new QLabel("Using Fresnel equations and Snell's law");
        lab->setAlignment(Qt::AlignHCenter);
    l->addWidget(lab);
}

AUnifiedInterfaceWidget::AUnifiedInterfaceWidget(AUnifiedRule * rule, QWidget * parent) :
    AInterfaceRuleWidget(parent)
{
    QVBoxLayout * mainLay = new QVBoxLayout(this);
    mainLay->setContentsMargins(0,0,0,0);

    QGridLayout * lay = new QGridLayout();

        lay->addWidget(new QLabel("Specular Spike:"), 0, 0);
        lay->addWidget(new QLabel("Specular Lobe:"), 0, 2);
        lay->addWidget(new QLabel("Diffuse Lobe:"), 1, 0);
        lay->addWidget(new QLabel("Backscatter Spike:"), 1, 2);

        QDoubleValidator* val = new QDoubleValidator(this);
        val->setNotation(QDoubleValidator::StandardNotation);
        val->setBottom(0.0);
        val->setTop(1.0);
        val->setDecimals(6);

        QLineEdit * leSS = new QLineEdit(QString::number(rule->Cspec));     leSS->setValidator(val);
            QLineEdit * leSL = new QLineEdit(QString::number(rule->Cspeclobe)); leSL->setValidator(val);
        QLineEdit * leDL = new QLineEdit(QString::number(rule->Cdiflobe));  leDL->setValidator(val);
        QLineEdit * leBS = new QLineEdit(QString::number(rule->Cback));     leBS->setValidator(val);

        lay->addWidget(leSS, 0, 1);
        lay->addWidget(leSL, 0, 3);
            lay->addWidget(leDL, 1, 1);
        lay->addWidget(leBS, 1, 3);

        QObject::connect(leSS, &QLineEdit::editingFinished, [leSS, rule]() { rule->Cspec = leSS->text().toDouble(); } );
        QObject::connect(leSL, &QLineEdit::editingFinished, [leSL, rule]() { rule->Cspeclobe = leSL->text().toDouble(); } );
        QObject::connect(leDL, &QLineEdit::editingFinished, [leDL, rule]() { rule->Cdiflobe = leDL->text().toDouble(); } );
        QObject::connect(leBS, &QLineEdit::editingFinished, [leBS, rule]() { rule->Cback = leBS->text().toDouble(); } );

    mainLay->addLayout(lay);

    QHBoxLayout * hLay = new QHBoxLayout();
        hLay->setContentsMargins(0,0,0,0);
        QCheckBox * cbOpaque = new QCheckBox("Opaque reflector");
        cbOpaque->setChecked(rule->OpaqueReflector);
        cbOpaque->setToolTip("Unchecked: Fresnel reflection and Snell refraction. Checked: no transmission.");
        QObject::connect(cbOpaque, &QCheckBox::toggled, [rule](bool checked) { rule->OpaqueReflector = checked; } );
        hLay->addWidget(cbOpaque);
        QLabel * labRef = new QLabel("Reflectivity:");
        hLay->addWidget(labRef);
        QLineEdit * leRef = new QLineEdit(QString::number(rule->Reflectivity)); leRef->setValidator(val);
        hLay->addWidget(leRef);
        QObject::connect(leRef, &QLineEdit::editingFinished, [leRef, rule]() { rule->Reflectivity = leRef->text().toDouble(); } );
        QObject::connect(cbOpaque, &QCheckBox::toggled, leRef, &QLineEdit::setEnabled);
        QObject::connect(cbOpaque, &QCheckBox::toggled, labRef, &QLabel::setEnabled);
        leRef->setEnabled(rule->OpaqueReflector);
        labRef->setEnabled(rule->OpaqueReflector);
    mainLay->addLayout(hLay);
}

// --------------

ALUTInterfaceWidget::ALUTInterfaceWidget(ALutInterfaceRule * rule, QWidget * parent) :
    AInterfaceRuleWidget(parent), Rule(rule)
{
    QVBoxLayout * mainLay = new QVBoxLayout(this);
    QHBoxLayout * files = new QHBoxLayout();
    QPushButton * pbLoad = new QPushButton("Load LUT");
    pbLoad->setToolTip("Load an ANTS3 LUT JSON file. See Info for the format and angular conventions.");
    pbSaveLut = new QPushButton("Save LUT");
    pbSaveLut->setToolTip("Export the LUT JSON, including raw weights and both schema identifiers.");
    pbSaveMesh = new QPushButton("Save mesh centres");
    pbSaveMesh->setToolTip("Export indexed unit directions and solid angles (sr) in LUT order, with MeshSchema.");
    files->addWidget(pbLoad);
    files->addWidget(pbSaveLut);
    files->addWidget(pbSaveMesh);
    mainLay->addLayout(files);
    labInfo = new QLabel();
    mainLay->addWidget(labInfo);

    frShow = new QFrame();
    QVBoxLayout * layV = new QVBoxLayout(frShow);
    layV->setContentsMargins(0,0,0,0);
    QHBoxLayout * angles = new QHBoxLayout();
    angles->addWidget(new QLabel("Incident angle (deg):"));
    cobAngles = new QComboBox();
    cobAngles->setEditable(true);
    cobAngles->setInsertPolicy(QComboBox::NoInsert);
    auto * validator = new QDoubleValidator(0.0,90.0,17,cobAngles);
    validator->setLocale(QLocale::c());
    cobAngles->setValidator(validator);
    cobAngles->setToolTip("Select a tabulated angle or type any angle from 0 to 90 degrees. "
                          "Between nodes the normalized distributions are mixed linearly in angle; "
                          "outside the grid the nearest endpoint is used. See Info for details.");
    angles->addWidget(cobAngles);
    angles->addStretch();
    layV->addLayout(angles);
    labProbabilities = new QLabel();
    layV->addWidget(labProbabilities);
    QHBoxLayout * show = new QHBoxLayout();
    show->addWidget(new QLabel("Show:"));
    pbShowRef = new QPushButton("Reflection");
    pbShowTrans = new QPushButton("Transmission");
    pbShowBoth = new QPushButton("Both");
    const QString colors = "Colours are scaled separately for each distribution and do not show absolute outcome probabilities.";
    for (auto * button : {pbShowRef,pbShowTrans,pbShowBoth})
    {
        show->addWidget(button);
        button->setToolTip(colors);
    }
    layV->addLayout(show);
    pbShowAbs = new QPushButton("Show probabilities vs incidence angle");
    layV->addWidget(pbShowAbs,0,Qt::AlignHCenter);
    mainLay->addWidget(frShow);

    connect(pbLoad, &QPushButton::clicked, this, &ALUTInterfaceWidget::onLoadLutPressed);
    connect(pbSaveLut, &QPushButton::clicked, this, &ALUTInterfaceWidget::onSaveLutPressed);
    connect(pbSaveMesh, &QPushButton::clicked, this, &ALUTInterfaceWidget::onSaveMeshPressed);
    connect(pbShowRef, &QPushButton::clicked, this, &ALUTInterfaceWidget::onShowReflectionPressed);
    connect(pbShowTrans, &QPushButton::clicked, this, &ALUTInterfaceWidget::onShowTransmittedPressed);
    connect(pbShowBoth, &QPushButton::clicked, this, &ALUTInterfaceWidget::onShowBothPressed);
    connect(pbShowAbs, &QPushButton::clicked, this, &ALUTInterfaceWidget::onShowProbabilitiesPressed);
    connect(cobAngles, &QComboBox::currentTextChanged, this, &ALUTInterfaceWidget::updateProbabilities);
    updateLutGui();
}

bool ALUTInterfaceWidget::getSelectedAngle(double & angle) const
{
    bool ok = false;
    angle = cobAngles->currentText().toDouble(&ok);
    return ok && std::isfinite(angle) && angle >= 0 && angle <= 90;
}

void ALUTInterfaceWidget::updateProbabilities()
{
    double angle;
    const bool valid = !Rule->getIncidentAngles().empty() && getSelectedAngle(angle);
    const bool ref = Rule->getMesh(true) != nullptr, trans = Rule->getMesh(false) != nullptr;
    pbShowRef->setEnabled(valid && ref);
    pbShowTrans->setEnabled(valid && trans);
    pbShowBoth->setEnabled(valid && ref && trans);
    if (!valid) {labProbabilities->setText("Enter an angle from 0 to 90 degrees"); return;}
    const auto p = Rule->getProbabilities(angle);
    labProbabilities->setText(QString("Absorption: %1%    Reflection: %2%    Transmission: %3%")
        .arg(100*p[0],0,'g',5).arg(100*p[1],0,'g',5).arg(100*p[2],0,'g',5));
}

void ALUTInterfaceWidget::updateLutGui()
{
    const auto & angles = Rule->getIncidentAngles();
    const bool valid = !angles.empty();
    auto meshSize = [&](bool reflection) -> qulonglong
    {
        const auto * mesh = Rule->getMesh(reflection);
        return mesh ? mesh->triangles.size() : 0;
    };
    labInfo->setText(valid ? QString("Incident-angle nodes: %1   |   Mesh cells (R / T): %2 / %3")
                             .arg(static_cast<qulonglong>(angles.size())).arg(meshSize(true)).arg(meshSize(false))
                           : QString("LUT not loaded"));
    pbSaveLut->setEnabled(valid);
    pbSaveMesh->setEnabled(valid && (meshSize(true) || meshSize(false)));
    frShow->setEnabled(valid);
    cobAngles->clear();
    for (double angle : angles) cobAngles->addItem(QString::number(angle,'g',17));
    updateProbabilities();
}

void ALUTInterfaceWidget::onLoadLutPressed()
{
    const QString fileName = guitools::dialogLoadFile(this, "Load LUT JSON file", "JSON files (*.json);;All files (*.*)");
    if (fileName.isEmpty()) return;
    QJsonObject json;
    if (!jstools::loadJsonFromFile(json,fileName)) {guitools::message("Failed to read LUT JSON file",this); return;}
    QString warning;
    const QString err = Rule->loadLUT(json,&warning);
    if (!err.isEmpty()) {guitools::message(err + "\nPrevious LUT retained.",this); return;}
    updateLutGui();
    if (!warning.isEmpty()) guitools::message(warning,this);
}

void ALUTInterfaceWidget::onSaveLutPressed()
{
    const QString fileName = guitools::dialogSaveFile(this,"Save LUT JSON file","JSON files (*.json)");
    if (fileName.isEmpty()) return;
    QJsonObject json;
    Rule->writeLUT(json);
    if (!jstools::saveJsonToFile(json,fileName)) guitools::message("Failed to save LUT",this);
}

void ALUTInterfaceWidget::onSaveMeshPressed()
{
    const auto * mesh = Rule->getMesh(true);
    const auto * trans = Rule->getMesh(false);
    if (!mesh) mesh = trans;
    else if (trans && trans->triangles.size() != mesh->triangles.size())
    {
        bool ok = false;
        const QString choice = QInputDialog::getItem(this,"Save mesh centres","Mesh:",
            QStringList() << "Reflection" << "Transmission",0,false,&ok);
        if (!ok) return;
        if (choice == "Transmission") mesh = trans;
    }
    if (!mesh) return;
    const QString fileName = guitools::dialogSaveFile(this,"Save mesh centres","JSON files (*.json)");
    if (fileName.isEmpty()) return;
    QJsonArray rows;
    for (size_t i = 0; i < mesh->triangles.size(); ++i)
    {
        const auto c = mesh->triangleCenter(i);
        rows.append(QJsonArray{static_cast<double>(i),c[0],c[1],c[2],c[3]});
    }
    QJsonObject json;
    json["MeshSchema"] = AGeoMeshHandler::Schema;
    json["Columns"] = QJsonArray{"Index","X","Y","Z","SolidAngle_sr"};
    json["Centers"] = rows;
    if (!jstools::saveJsonToFile(json,fileName)) guitools::message("Failed to save mesh centres",this);
}

void ALUTInterfaceWidget::onShowReflectionPressed()
{
    double angle;
    if (!getSelectedAngle(angle)) return;
    drawBaseGraph(0,1.0);
    showMeshNiceAndFast(true);
    drawDirectionLine(angle,0);
    drawSurfaceCircle(100,0.1);
}

void ALUTInterfaceWidget::onShowTransmittedPressed()
{
    double angle;
    if (!getSelectedAngle(angle)) return;
    drawBaseGraph(0,1.0);
    showMeshNiceAndFast(false,true);
    drawDirectionLine(angle,2);
    drawSurfaceCircle(100,0.1);
}

void ALUTInterfaceWidget::onShowBothPressed()
{
    double angle;
    if (!getSelectedAngle(angle)) return;
    drawBaseGraph(-1.0,1.0);
    showMeshNiceAndFast(false,false);
    showMeshNiceAndFast(true);
    drawDirectionLine(angle,1);
    drawSurfaceCircle(100,0.1);
}

void ALUTInterfaceWidget::onShowProbabilitiesPressed()
{
    auto angles = Rule->getIncidentAngles();
    if (angles.empty()) return;
    if (angles.front() > 0) angles.insert(angles.begin(),0);
    if (angles.back() < 90) angles.push_back(90);
    std::vector<double> reflected, transmitted, absorbed;
    for (double angle : angles)
    {
        const auto p = Rule->getProbabilities(angle);
        absorbed.push_back(p[0]); reflected.push_back(p[1]); transmitted.push_back(p[2]);
    }
    TGraph * gR = AGraphBuilder::graph(angles, reflected);   AGraphBuilder::configure(gR, "Reflection",   "Angle of incidence, deg", "Fraction",   3, 0, 1,   3, 1, 2);
    TGraph * gT = AGraphBuilder::graph(angles, transmitted); AGraphBuilder::configure(gT, "Transmission", "Angle of incidence, deg", "Fraction",   4, 0, 1,   4, 1, 2);
    TGraph * gA = AGraphBuilder::graph(angles, absorbed);    AGraphBuilder::configure(gA, "Absorption",   "Angle of incidence, deg", "Fraction",   1, 0, 1,   1, 1, 2);
    gR->SetMinimum(0);
    gR->SetMaximum(1.05);
    emit requestDraw(gR, "AL", true, false);
    emit requestDraw(gT, "Lsame", true, false);
    emit requestDraw(gA, "Lsame", true, true);
    emit requestDrawLegend(0.12,0.12,0.4,0.25, "");
}

#include "TView.h"
#include "TPolyLine3D.h"
#include "TPolyMarker3D.h"
#include "TGraph2D.h"
#include "TColor.h"
#include "TMath.h"
#include "TList.h"
#include "apersistentutils3d.h"
void ALUTInterfaceWidget::showMeshNiceAndFast(bool reflection, bool showTransitionInUpperHemisphere)
{
    double angle;
    if (!getSelectedAngle(angle)) return;
    auto * mesh = Rule->getMesh(reflection);
    if (!mesh) return;
    auto data = Rule->getAngularWeights(angle,reflection);
    if (data.empty() || *std::max_element(data.begin(),data.end()) == 0) return;
    TList * meshList = prepareMeshDataToDraw(mesh,data,reflection,showTransitionInUpperHemisphere);
    emit requestDraw(meshList,"same",true,false);
}

TList * ALUTInterfaceWidget::prepareMeshDataToDraw(AGeoMeshHandler * mesh, std::vector<double> & data, bool reflection, bool showTransitionInUpperHemisphere)
{
    std::vector<AGeoMeshHandler::Vec3> & vertices = mesh->vertices;
    std::vector<AGeoMeshHandler::Triangle> triangles = mesh->triangles;

    const int nPointsPerTriangle = 5;
    const int numColors = TColor::GetNumberOfColors();

    auto minMax = std::minmax_element(data.begin(), data.end());
    double valMin = *minMax.first;
    double valMax = *minMax.second;
    double valRange = (valMax == valMin) ? 1.0 : (valMax - valMin);

    std::vector<std::vector<double>> colorX(numColors);
    std::vector<std::vector<double>> colorY(numColors);
    std::vector<std::vector<double>> colorZ(numColors);

    for (size_t i = 0; i < triangles.size(); ++i)
    {
        double normVal = (data[i] - valMin) / valRange;

        // Safe protection against floating-point rounding exceeding 1.0
        if (normVal < 0.0) normVal = 0.0;
        if (normVal > 1.0) normVal = 1.0;

        // FIX: Calculate a local index from 0 to numColors-1 for our tracking vectors
        int paletteBin = static_cast<int>(normVal * (numColors - 1));

        // Pull coordinates for the 3 vertices defining this face
        const auto& p0 = vertices[triangles[i][0]];
        const auto& p1 = vertices[triangles[i][1]];
        const auto& p2 = vertices[triangles[i][2]];

        // Approximate a grid that will sum up roughly to nPointsPerTriangle
        int steps = std::max(2, (int)std::sqrt(2 * nPointsPerTriangle));

        for (int u = 0; u <= steps; ++u)
        {
            for (int v = 0; v <= steps - u; ++v)
            {
                double w0 = (double)u / steps;
                double w1 = (double)v / steps;
                double w2 = 1.0 - w0 - w1;

                // Compute exact internal coordinate position
                double px = w0 * p0[0] + w1 * p1[0] + w2 * p2[0];
                double py = w0 * p0[1] + w1 * p1[1] + w2 * p2[1];
                double pz = w0 * p0[2] + w1 * p1[2] + w2 * p2[2];

                // Safely push back using the guaranteed 0-bounded local index
                if (reflection)
                {
                    colorX[paletteBin].push_back(px);
                    colorY[paletteBin].push_back(py);
                    colorZ[paletteBin].push_back(pz);
                }
                else
                {
                    colorX[paletteBin].push_back(px);
                    //  showTransitionInUpperHemisphere - how it is stored
                    // !showTransitionInUpperHemisphere - rotate around x axis
                    colorY[paletteBin].push_back(showTransitionInUpperHemisphere ? py : -py);
                    colorZ[paletteBin].push_back(showTransitionInUpperHemisphere ? pz : -pz);
                }
            }
        }
    }

    TList * meshList = new TList();
    for (int bin = 0; bin < numColors; ++bin)
    {
        int nPointsInColor = colorX[bin].size();
        if (nPointsInColor == 0) continue;

        APersistentPolymarker3D * pm3d = new APersistentPolymarker3D(nPointsInColor);
        for (int p = 0; p < nPointsInColor; ++p)
            pm3d->SetPoint(p, colorX[bin][p], colorY[bin][p], colorZ[bin][p]);

        // FIX: Translate the safe local loop index back to ROOT's global color unique ID
        int actualRootColorIdx = TColor::GetColorPalette(bin);

        pm3d->SetMarkerColor(actualRootColorIdx);
        pm3d->SetMarkerStyle(20); // Solid circular dot
        pm3d->SetMarkerSize(0.6);

        meshList->Add(pm3d);
    }
    return meshList;
}

void ALUTInterfaceWidget::drawDirectionLine(double angle, int flagRef0Both1Trans2)
{
    angle *= 3.1415926535/180.0;
    double factor = 1.2;  //(reflection ? 1.2 : 0.6);

    // incoming
    APersistentPolyLine3D * line3d = new APersistentPolyLine3D(2);
    line3d->SetPoint(0, -factor*sin(angle), 0.0, (flagRef0Both1Trans2 < 2 ? 1.0 : -1.0) * factor*cos(angle));
    line3d->SetPoint(1, 0, 0, 0);
    line3d->SetLineColor(kRed);
    line3d->SetLineWidth(4);
    emit requestDraw(line3d, "same", true, false);

    // outcoming
    APersistentPolyLine3D * line3dout = new APersistentPolyLine3D(2);
    line3dout->SetPoint(0, 1.2*sin(angle), 0.0, 1.2*cos(angle));
    line3dout->SetPoint(1, 0, 0, 0);
    line3dout->SetLineColor(kRed);
    line3dout->SetLineStyle(2);
    line3dout->SetLineWidth(2);
    emit requestDraw(line3dout, "same", true, false);

    if (flagRef0Both1Trans2 == 1)
    {
        APersistentPolyLine3D * line3dout = new APersistentPolyLine3D(2);
        line3dout->SetPoint(0, 1.2*sin(angle), 0.0, -1.2*cos(angle));
        line3dout->SetPoint(1, 0, 0, 0);
        line3dout->SetLineColor(kRed);
        line3dout->SetLineStyle(2);
        line3dout->SetLineWidth(2);
        emit requestDraw(line3dout, "same", true, false);
    }
}

void ALUTInterfaceWidget::drawSurfaceCircle(int nPoints, double radius)
{
    APersistentPolyLine3D * circle = new APersistentPolyLine3D(nPoints + 1);

    for (int i = 0; i <= nPoints; ++i)
    {
        double theta = 2.0 * 3.1415926535 * i / nPoints;
        double x = radius * std::cos(theta);
        double y = radius * std::sin(theta);
        double z = 0.0;

        circle->SetPoint(i, x, y, z);
    }

    circle->SetLineColor(kBlack);
    circle->SetLineWidth(2);

    emit requestDraw(circle, "same", true, false);
}

void ALUTInterfaceWidget::drawBaseGraph(double min, double max)
{
    TGraph2D * g = new TGraph2D();
    g->AddPoint(1,1,1);
    g->AddPoint(-1,1,1);
    g->AddPoint(-1,-1,-1);
    g->AddPoint(1,-1,-1);

    g->SetMinimum(min);
    g->SetMaximum(max);

    //g->GetHistogram()->GetXaxis()->SetNdivisions(101, false); // copy to basket will forget this

    emit requestDraw(g, "P", true, true);
}
