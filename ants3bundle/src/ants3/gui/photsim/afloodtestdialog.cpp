#include "afloodtestdialog.h"
#include "aphotonsimsettings.h"
#include "aphotonsourceplotter.h"
#include "amaterialhub.h"
#include "aerrorhub.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QSpinBox>
#include <QCheckBox>
#include <QRadioButton>
#include <QButtonGroup>
#include <QComboBox>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QDoubleValidator>
#include <QMessageBox>
#include <QCoreApplication>
#include <QApplication>
#include <QCloseEvent>
#include <QPointer>
#include <QAbstractButton>
#include <QElapsedTimer>

#include "TH1D.h"
#include "TH2D.h"
#include "TGraph.h"
#include "TString.h"

#include <cmath>
#include <algorithm>

AFloodTestDialog::AFloodTestDialog(const APhotonBombsSettings & bombSettings, QWidget * parent) :
    QDialog(parent), BombSet(bombSettings)
{
    setWindowTitle("Flood: test generation");

    QVBoxLayout * v = new QVBoxLayout(this);
    QLabel * labInfo = new QLabel("Uses the current Flood settings and the same generator as the simulation. Results go to the graph window.", this);
    labInfo->setWordWrap(true);
    v->addWidget(labInfo);

    QGridLayout * g = new QGridLayout();
    int row = 0;

    g->addWidget(new QLabel("Points", this), row, 0);
    sbPoints = new QSpinBox(this);
    sbPoints->setRange(1, 10000000);
    sbPoints->setValue(10000);
    g->addWidget(sbPoints, row++, 1);

    cbLimits = new QCheckBox("Apply material/object limits", this);
    const APhotonBombAdvancedSettings & adv = BombSet.AdvancedSettings;
    const bool anyLimit = adv.bOnlyMaterial || adv.bOnlyVolume;
    cbLimits->setChecked(anyLimit);
    cbLimits->setEnabled(anyLimit);
    cbLimits->setToolTip(anyLimit ? "As set in \"Only accept bomb positions which are inside of\"" : "No limits are set");
    g->addWidget(cbLimits, row++, 1);

    g->addWidget(new QLabel("Coordinates", this), row, 0);
    {
        QHBoxLayout * h = new QHBoxLayout();
        rbGlobal = new QRadioButton("global", this);
        rbLocal  = new QRadioButton("local (minus Position)", this);
        rbGlobal->setChecked(true);
        QButtonGroup * bg = new QButtonGroup(this);
        bg->addButton(rbGlobal);
        bg->addButton(rbLocal);
        h->addWidget(rbGlobal);
        h->addWidget(rbLocal);
        h->addStretch();
        g->addLayout(h, row++, 1);
    }

    g->addWidget(new QLabel("Plot", this), row, 0);
    {
        QHBoxLayout * h = new QHBoxLayout();
        rb1D = new QRadioButton("1D", this);
        rb2D = new QRadioButton("2D", this);
        rb1D->setChecked(true);
        QButtonGroup * bg = new QButtonGroup(this);
        for (QRadioButton * rb : {rb1D, rb2D}) {bg->addButton(rb); h->addWidget(rb);}
        h->addStretch();
        g->addLayout(h, row++, 1);
        for (QRadioButton * rb : {rb1D, rb2D})
            connect(rb, &QRadioButton::toggled, this, [this](bool on){ if (on) {updateQuantities(); updateControls();} });
    }

    g->addWidget(new QLabel("Quantity", this), row, 0);
    cobQuantity = new QComboBox(this);
    g->addWidget(cobQuantity, row++, 1);
    connect(cobQuantity, &QComboBox::activated, this, [this](int){ updateControls(); });

    g->addWidget(new QLabel("Bins", this), row, 0);
    {
        QHBoxLayout * h = new QHBoxLayout();
        sbBins1D = new QSpinBox(this);
        sbBinsX = new QSpinBox(this);
        sbBinsY = new QSpinBox(this);
        sbBins1D->setRange(1,10000);
        sbBinsX->setRange(1,1000);
        sbBinsY->setRange(1,1000);
        for (QSpinBox * sb : {sbBins1D,sbBinsX,sbBinsY}) {sb->setValue(100); h->addWidget(sb);}
        sbBinsX->setPrefix("X: "); sbBinsY->setPrefix("Y: ");
        h->addStretch();
        g->addLayout(h,row++,1);
    }

    g->addWidget(new QLabel("Range", this), row, 0);
    {
        QVBoxLayout * vr = new QVBoxLayout();
        QHBoxLayout * h = new QHBoxLayout();
        rbAutoRange = new QRadioButton("auto", this);
        QRadioButton * rbManual = new QRadioButton("manual", this);
        rbAutoRange->setChecked(true);
        QButtonGroup * bg = new QButtonGroup(this);
        bg->addButton(rbAutoRange);
        bg->addButton(rbManual);
        h->addWidget(rbAutoRange);
        h->addWidget(rbManual);
        h->addStretch();
        vr->addLayout(h);
        QDoubleValidator * dv = new QDoubleValidator(this);
        for (int i = 0; i < 2; i++)
        {
            QHBoxLayout * ha = new QHBoxLayout();
            ha->addWidget(new QLabel(QString("axis %1: from").arg(i+1), this));
            leFrom[i] = new QLineEdit("0", this);   leFrom[i]->setValidator(dv);  ha->addWidget(leFrom[i]);
            ha->addWidget(new QLabel("to", this));
            leTo[i]   = new QLineEdit("10", this);  leTo[i]->setValidator(dv);    ha->addWidget(leTo[i]);
            ha->addWidget(new QLabel("mm", this));
            vr->addLayout(ha);
        }
        g->addLayout(vr, row++, 1);
        connect(rbAutoRange, &QRadioButton::toggled, this, [this](bool){ updateControls(); });
    }

    cbOverlay = new QCheckBox("Overlay expected curve", this);
    cbOverlay->setToolTip("1D only, for a profile coordinate of the shape, without material/object restrictions.");
    g->addWidget(cbOverlay, row++, 1);
    connect(cbLimits, &QCheckBox::toggled, this, [this](bool){updateControls();});

    v->addLayout(g);

    {
        QHBoxLayout * h = new QHBoxLayout();
        h->addStretch();
        pbGenerate = new QPushButton("Generate", this);
        pbAbort    = new QPushButton("Abort", this);
        pbAbort->setEnabled(false);
        h->addWidget(pbGenerate);
        h->addWidget(pbAbort);
        h->addStretch();
        v->addLayout(h);
        connect(pbGenerate, &QPushButton::clicked, this, &AFloodTestDialog::generate);
        connect(pbAbort,    &QPushButton::clicked, this, [this](){ bAbortRequested = true; });
    }

    labStatus = new QLabel(this);
    labStatus->setWordWrap(true);
    labStatus->setTextInteractionFlags(Qt::TextSelectableByMouse);
    v->addWidget(labStatus);

    updateQuantities();
    updateControls();
}

int AFloodTestDialog::dimension() const
{
    if (rb2D->isChecked()) return 2;
    return 1;
}

QString AFloodTestDialog::quantityTitle(EQuantity q, int index)
{
    switch (q)
    {
    case QX      : return "X";
    case QY      : return "Y";
    case QZ      : return "Z";
    case QR      : return "R from the Position";
    case QAxial  : return "Axial (local)";
    case QXY     : return (index == 0 ? "X" : "Y");
    case QXZ     : return (index == 0 ? "X" : "Z");
    case QYZ     : return (index == 0 ? "Y" : "Z");
    case QAxialR : return (index == 0 ? "Axial (local)" : "R");
    }
    return "";
}

void AFloodTestDialog::updateQuantities()
{
    const AFloodSettings & fs = BombSet.FloodSettings;
    const bool cyl = (fs.Shape == AFloodSettings::Cylinder);
    const QString old = cobQuantity->currentText();

    ShownQuantities.clear();
    QStringList names;
    switch (dimension())
    {
    case 1 :
        ShownQuantities = {QX, QY, QZ, QR};
        names = {"X", "Y", "Z", (fs.Shape == AFloodSettings::Cylinder ? "R (transverse)" : "R from the Position")};
        if (cyl) {ShownQuantities.push_back(QAxial); names << "Axial";}
        break;
    case 2 :
        ShownQuantities = {QXY, QXZ, QYZ};
        names = {"XY", "XZ", "YZ"};
        if (cyl) {ShownQuantities.push_back(QAxialR); names << "Axial vs R";}
        break;
    default: break;
    }

    cobQuantity->clear();
    cobQuantity->addItems(names);
    const int index = names.indexOf(old);
    cobQuantity->setCurrentIndex(index >= 0 ? index : 0);
}

void AFloodTestDialog::updateControls()
{
    const int dim = dimension();
    sbBins1D->setVisible(dim == 1);
    sbBinsX->setVisible(dim == 2);
    sbBinsY->setVisible(dim == 2);
    for (int i = 0; i < 2; i++)
    {
        const bool used = (i < dim);
        leFrom[i]->setEnabled(used && !rbAutoRange->isChecked());
        leTo[i]  ->setEnabled(used && !rbAutoRange->isChecked());
    }

    const int iq = cobQuantity->currentIndex();
    const bool profileCoord = (dim == 1 && iq >= 0 && iq < (int)ShownQuantities.size() &&
                               profileCoordinate(BombSet.FloodSettings, ShownQuantities[iq]) >= 0);
    cbOverlay->setEnabled(profileCoord && !(cbLimits->isEnabled() && cbLimits->isChecked()));
}

int AFloodTestDialog::profileCoordinate(const AFloodSettings & fs, EQuantity q)
{
    switch (fs.Shape)
    {
    case AFloodSettings::Box :
        if (q == QX) return 0;
        if (q == QY) return 1;
        if (q == QZ) return 2;
        return -1;
    case AFloodSettings::Cylinder :
        if (q == QR)     return 0;
        if (q == QAxial || (q == QX && fs.Axis == AFloodSettings::AxisX) ||
            (q == QY && fs.Axis == AFloodSettings::AxisY) || (q == QZ && fs.Axis == AFloodSettings::AxisZ)) return 1;
        return -1;
    case AFloodSettings::Sphere :
        return (q == QR ? 0 : -1);
    }
    return -1;
}

void AFloodTestDialog::quantityValues(const AFloodSettings & fs, EQuantity q, const double * global, bool local, double * out)
{
    const double center[3] = {fs.X0, fs.Y0, fs.Z0};
    double l[3], b[3];
    for (int i = 0; i < 3; i++)
    {
        l[i] = global[i] - center[i];
        b[i] = (local ? l[i] : global[i]);
    }

    const int axis = static_cast<int>(fs.Axis);
    double rTrans2 = 0;
    for (int i = 0; i < 3; i++) if (i != axis) rTrans2 += l[i] * l[i];
    const double r = (fs.Shape == AFloodSettings::Cylinder ? std::sqrt(rTrans2) : std::sqrt(l[0]*l[0] + l[1]*l[1] + l[2]*l[2]));

    switch (q)
    {
    case QX      : out[0] = b[0]; break;
    case QY      : out[0] = b[1]; break;
    case QZ      : out[0] = b[2]; break;
    case QR      : out[0] = r;    break;
    case QAxial  : out[0] = l[axis]; break;
    case QXY     : out[0] = b[0]; out[1] = b[1]; break;
    case QXZ     : out[0] = b[0]; out[1] = b[2]; break;
    case QYZ     : out[0] = b[1]; out[1] = b[2]; break;
    case QAxialR : out[0] = l[axis]; out[1] = r; break;
    }
}

void AFloodTestDialog::autoRange(const AFloodSettings & fs, EQuantity q, bool local, double * from, double * to) const
{
    const double center[3] = {fs.X0, fs.Y0, fs.Z0};
    double half[3];
    const double rOut = 0.5 * fs.activeOuterDiameter();
    switch (fs.Shape)
    {
    case AFloodSettings::Box :
        half[0] = 0.5 * fs.SizeX;  half[1] = 0.5 * fs.SizeY;  half[2] = 0.5 * fs.SizeZ;
        break;
    case AFloodSettings::Cylinder :
        for (int i = 0; i < 3; i++) half[i] = rOut;
        half[static_cast<int>(fs.Axis)] = 0.5 * fs.Length;
        break;
    case AFloodSettings::Sphere :
        for (int i = 0; i < 3; i++) half[i] = rOut;
        break;
    }

    auto axisRange = [&](int i, int slot)
    {
        const double h = (half[i] > 0 ? half[i] : 1.0);
        const double c = (local ? 0 : center[i]);
        from[slot] = c - h;
        to[slot]   = std::nextafter(c + h, INFINITY);
    };
    auto radiusRange = [&](int slot)
    {
        double rMax = rOut;
        if (fs.Shape == AFloodSettings::Box) rMax = std::sqrt(half[0]*half[0] + half[1]*half[1] + half[2]*half[2]);
        const double rMin = (fs.Shape == AFloodSettings::Box ? 0 : 0.5 * fs.activeInnerDiameter());
        from[slot] = rMax > rMin ? rMin : std::max(0.0, rMin-1);
        to[slot] = rMax > rMin ? std::nextafter(rMax, INFINITY) : rMax+1;
    };
    auto axialRange = [&](int slot)
    {
        const double h = (fs.Length > 0 ? 0.5 * fs.Length : 1.0);
        from[slot] = -h;
        to[slot]   = std::nextafter(h, INFINITY);
    };

    switch (q)
    {
    case QX      : axisRange(0, 0); break;
    case QY      : axisRange(1, 0); break;
    case QZ      : axisRange(2, 0); break;
    case QR      : radiusRange(0);  break;
    case QAxial  : axialRange(0);   break;
    case QXY     : axisRange(0, 0); axisRange(1, 1); break;
    case QXZ     : axisRange(0, 0); axisRange(2, 1); break;
    case QYZ     : axisRange(1, 0); axisRange(2, 1); break;
    case QAxialR : axialRange(0);   radiusRange(1);  break;
    }
}

void AFloodTestDialog::closeEvent(QCloseEvent * event)
{
    if (Generating) { bAbortRequested = true; CloseRequested = true; event->ignore(); }
    else QDialog::closeEvent(event);
}

void AFloodTestDialog::reject()
{
    if (Generating) {bAbortRequested = true; CloseRequested = true;}
    else QDialog::reject();
}

void AFloodTestDialog::generate()
{
    if (Generating) return;
    updateQuantities();   // the shape may have changed since the dialog was opened
    const bool anyLimit = BombSet.AdvancedSettings.bOnlyMaterial || BombSet.AdvancedSettings.bOnlyVolume;
    if (anyLimit && !cbLimits->isEnabled()) cbLimits->setChecked(true);
    cbLimits->setEnabled(anyLimit);
    updateControls();

    AFloodSettings fs = BombSet.FloodSettings;   // copy: runtime state stays in the dialog
    AErrorHub::clear();
    fs.updateGeoConstRelatedSimProperties();
    if (AErrorHub::isError()) {QMessageBox::warning(this, "", AErrorHub::getQError()); return;}
    const QString err = fs.updateRuntimeProperties();
    if (!err.isEmpty())
    {
        QMessageBox::warning(this, "", "Flood: " + err);
        return;
    }

    const APhotonBombAdvancedSettings adv = BombSet.AdvancedSettings;
    const bool applyLimits = cbLimits->isEnabled() && cbLimits->isChecked();
    TString limitVolume;
    int limitMaterial = -1;
    if (applyLimits && adv.bOnlyVolume) limitVolume = TString(adv.Volume.toLatin1().data());
    if (applyLimits && adv.bOnlyMaterial)
    {
        limitMaterial = AMaterialHub::getConstInstance().findMaterial(adv.Material);
        if (limitMaterial < 0)
        {
            QMessageBox::warning(this, "", "Unknown limiting material: " + adv.Material);
            return;
        }
    }

    const int iq = cobQuantity->currentIndex();
    if (iq < 0 || iq >= (int)ShownQuantities.size()) return;
    const EQuantity q   = ShownQuantities[iq];
    const int       dim = dimension();
    const bool      local = rbLocal->isChecked();
    const int       bins = dim == 1 ? sbBins1D->value() : sbBinsX->value();
    const int       binsY = sbBinsY->value();
    const bool overlay = cbOverlay->isEnabled() && cbOverlay->isChecked();

    double from[3] = {0, 0, 0}, to[3] = {1, 1, 1};
    autoRange(fs, q, local, from, to);
    if (!rbAutoRange->isChecked())
    {
        for (int i = 0; i < dim; i++)
        {
            bool ok1, ok2;
            from[i] = leFrom[i]->text().toDouble(&ok1);
            to[i]   = leTo[i]->text().toDouble(&ok2);
            if (!ok1 || !ok2 || !std::isfinite(from[i]) || !std::isfinite(to[i]) || !(to[i] > from[i]) || !std::isfinite(to[i]-from[i]))
            {
                QMessageBox::warning(this, "", "Manual range: 'to' must be larger than 'from'");
                return;
            }
        }
    }
    else
    {
        for (int i = 0; i < dim; i++)
        {
            leFrom[i]->setText(QString::number(from[i]));
            leTo[i]->setText(QString::number(to[i]));
        }
    }

    for (int i = 0; i < dim; ++i)
        if (!std::isfinite(from[i]) || !std::isfinite(to[i]) || !(to[i]>from[i]) || !std::isfinite(to[i]-from[i]))
        {QMessageBox::warning(this,"","Invalid histogram range");return;}

    const QString cs = (local && q != QAxial && q != QR && q != QAxialR ? " (local)" : "");
    TH1 * hist = nullptr;
    const TString title = TString("Flood test: ") + cobQuantity->currentText().toLatin1().data();
    if (dim == 1)
    {
        hist = new TH1D("", title, bins, from[0], to[0]);
        hist->GetXaxis()->SetTitle((quantityTitle(q, 0) + cs + ", mm").toLatin1().data());
    }
    else if (dim == 2)
    {
        hist = new TH2D("", title, bins, from[0], to[0], binsY, from[1], to[1]);
        hist->GetXaxis()->SetTitle((quantityTitle(q, 0) + cs + ", mm").toLatin1().data());
        hist->GetYaxis()->SetTitle((quantityTitle(q, 1) + cs + ", mm").toLatin1().data());
    }
    const int numPoints = sbPoints->value();
    long long attempts = 0;
    int accepted = 0;
    QString failure;
    bAbortRequested = false; CloseRequested = false; Generating = true;
    // Prevent re-entrant geometry/configuration edits while ROOT navigation is in use.
    std::vector<QPointer<QWidget>> disabledWindows, disabledControls;
    for (QWidget * w : QApplication::topLevelWidgets())
        if (w != this && w->isEnabled() && !isAncestorOf(w)) {disabledWindows.emplace_back(w); w->setEnabled(false);}
    for (QWidget * w : findChildren<QWidget*>())
        if (w != pbAbort && w != labStatus && w->isEnabled() &&
            (qobject_cast<QAbstractButton*>(w) || qobject_cast<QComboBox*>(w) || qobject_cast<QSpinBox*>(w) || qobject_cast<QLineEdit*>(w)))
        {disabledControls.emplace_back(w); w->setEnabled(false);}
    pbAbort->setEnabled(true);
    QElapsedTimer timer, responsiveness;
    timer.start(); responsiveness.start();

    double r[3], val[3];
    for (int iPoint = 0; iPoint < numPoints; iPoint++)
    {
        int watchdog = adv.MaxNodeAttempts;
        bool ok = false;
        while (true)
        {
            if (responsiveness.elapsed() >= 100)
            {
                labStatus->setText(QString("Generated %1 of %2 (%3 attempts)").arg(accepted).arg(numPoints).arg(attempts));
                QCoreApplication::processEvents();
                responsiveness.restart();
                if (bAbortRequested) {failure = "Aborted"; break;}
            }
            attempts++;
            if (!fs.generatePosition(r))
            {
                failure = "Failed to generate a position";
                break;
            }
            if ( (applyLimits && adv.bOnlyVolume   && !APhotonSourcePlotter::isInsideLimitingVolume(r, limitVolume)) ||
                 (applyLimits && adv.bOnlyMaterial && !APhotonSourcePlotter::isInsideLimitingMaterial(r, limitMaterial)) )
            {
                if (--watchdog < 0)
                {
                    failure = "Failed to generate a point inside the limiting volume/material";
                    break;
                }
                continue;
            }
            ok = true;
            break;
        }
        if (!ok) break;

        quantityValues(fs, q, r, local, val);
        if      (dim == 1) hist->Fill(val[0]);
        else if (dim == 2) static_cast<TH2D*>(hist)->Fill(val[0], val[1]);
        accepted++;

    }

    for (auto & w : disabledWindows) if (w) w->setEnabled(true);
    disabledWindows.clear();
    const char * opt = dim == 1 ? "hist" : "colz";
    emit requestDraw(hist, opt, true, true);

    // expected curve
    const int iCoord = profileCoordinate(fs, q);
    if (dim == 1 && overlay && !applyLimits && iCoord >= 0 && accepted > 0)
    {
        const AFloodRuntime & rt = fs.getRuntime();
        const AFloodCoordSampler & s = (iCoord == 0 ? rt.C1 : (iCoord == 1 ? rt.C2 : rt.C3));
        if (s.Mode != AFloodCoordSampler::Fixed)
        {
            double shift = 0;
            if (!local && (q == QX || q == QY || q == QZ))
                shift = q == QX ? fs.X0 : (q == QY ? fs.Y0 : fs.Z0);
            const double binWidth = (to[0] - from[0]) / bins;
            TGraph * g = new TGraph();
            const int nPoints = s.ReferenceDensity ? std::min(20000, std::max(400, s.ReferenceBins)) : 800;
            bool validCurve = true;
            auto point = [&](double x, double pdf)
            {
                const double y = pdf * accepted * binWidth;
                if (!std::isfinite(y) || y < 0) validCurve = false;
                else g->AddPoint(x,y);
            };
            if (s.Mode == AFloodCoordSampler::Grid && !s.ReferenceDensity && s.Histogram)
            {
                // Preserve step boundaries, including bins narrower than the graph spacing.
                double last = from[0];
                point(last,0);
                for (const auto & interval : s.Intervals)
                {
                    const double a = std::max(from[0],interval.Lo+shift);
                    const double b = std::min(to[0],interval.Hi+shift);
                    if (!(b>a)) continue;
                    if (a>last) {point(last,0); point(a,0);}
                    const double pdf = interval.Left / ((interval.Hi-interval.Lo)*s.GridTotal);
                    point(a,pdf); point(b,pdf);
                    last=b;
                }
                if (last<to[0]) {point(last,0); point(to[0],0);}
            }
            else
            {
                std::vector<double> xs;
                for (int i=0;i<=nPoints;++i) xs.push_back(from[0]+(to[0]-from[0])*i/nPoints);
                if (s.Mode == AFloodCoordSampler::Grid && !s.ReferenceDensity)
                    for (const auto & interval:s.Intervals)
                        for (double x:{interval.Lo+shift,interval.Hi+shift})
                            if (x>=from[0] && x<=to[0]) xs.push_back(x);
                auto addX = [&](double x){x+=shift; if (x>=from[0] && x<=to[0]) xs.push_back(x);};
                // Resolve narrow analytical profiles even when the plot range is broad.
                if (s.Mode == AFloodCoordSampler::Exponential || s.Mode == AFloodCoordSampler::CylinderAttenuation)
                {
                    const double width = std::min(s.Hi-s.Lo,20*s.Lambda);
                    for (int j=0;j<=200;++j) addX(s.Entry+s.Sign*width*j/200);
                }
                if (s.Mode == AFloodCoordSampler::Gauss)
                    for (const auto & e:s.GaussianEnvelope)
                    {
                        const double width = e.Rate==0 ? e.Width : std::min(e.Width,20/e.Rate);
                        for (int j=0;j<=200;++j) addX(e.Entry+e.Sign*width*j/200);
                    }
                // Add support boundaries for narrow or truncated profiles.
                for (double x:{s.Lo+shift,s.Hi+shift})
                    if (x>=from[0] && x<=to[0]) xs.push_back(x);
                std::sort(xs.begin(),xs.end());
                for (double x:xs) {point(x,s.expectedPdf(x-shift)); if (!validCurve) break;}
            }
            g->SetLineColor(2);
            g->SetLineWidth(2);
            if (validCurve) emit requestDraw(g, "L same", true, false);
            else {delete g; failure += "\nReference curve could not be normalized or evaluated.";}
        }
    }

    QString status = QString("%1 accepted · %2 attempts · acceptance %3 % · %4 s")
                         .arg(accepted).arg(attempts).arg(attempts > 0 ? 100.0 * accepted / attempts : 0, 0, 'g', 4)
                         .arg(0.001 * timer.elapsed(), 0, 'f', 2);
    if (!failure.isEmpty())  status += "\n" + failure;
    if (applyLimits) status += "\nReference overlay disabled with spatial restrictions.";
    labStatus->setText(status);
    for (auto & w : disabledWindows) if (w) w->setEnabled(true);
    for (auto & w : disabledControls) if (w) w->setEnabled(true);
    pbAbort->setEnabled(false);
    updateControls();
    Generating = false;
    if (CloseRequested) QDialog::reject();
}
