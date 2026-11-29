#include "afloodtestdialog.h"
#include "aphotonsimsettings.h"
#include "aphotonsourceplotter.h"
#include "amaterialhub.h"
#include "aerrorhub.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QSpinBox>
#include <QCheckBox>
#include <QFrame>
#include <QJsonObject>
#include <QSignalBlocker>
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
    SettingsPanel = new QWidget(this);
    QVBoxLayout * settings = new QVBoxLayout(SettingsPanel);
    settings->setContentsMargins(0,0,0,0);
    v->addWidget(SettingsPanel);

    auto separator = [](QVBoxLayout * layout)
    {
        QFrame * line = new QFrame();
        line->setFrameShape(QFrame::HLine);
        line->setFrameShadow(QFrame::Sunken);
        layout->addWidget(line);
    };

    // What to plot
    {
        QHBoxLayout * h = new QHBoxLayout();
        h->addWidget(new QLabel("Plot:", this));
        cobDimension = new QComboBox(this);
        cobDimension->addItems({"1D", "2D"});
        h->addWidget(cobDimension);
        h->addWidget(new QLabel("Quantity:", this));
        cobQuantity = new QComboBox(this);
        cobQuantity->setSizeAdjustPolicy(QComboBox::AdjustToContents);
        h->addWidget(cobQuantity, 1);
        settings->addLayout(h);
    }
    cbLocal = new QCheckBox("Local (relative to center)", this);
    settings->addWidget(cbLocal);
    cbOverlay = new QCheckBox("Overlay expected curve", this);
    cbOverlay->setToolTip("1D only, for a profile coordinate of the shape, without material/object restrictions.");
    settings->addWidget(cbOverlay);
    separator(settings);

    // Histogram settings
    {
        QHBoxLayout * h = new QHBoxLayout();
        h->addWidget(new QLabel("Bins:", this));
        sbBins1D = new QSpinBox(this);
        sbBinsX = new QSpinBox(this);
        sbBinsY = new QSpinBox(this);
        sbBins1D->setRange(1,10000);
        sbBinsX->setRange(1,1000);
        sbBinsY->setRange(1,1000);
        for (QSpinBox * sb : {sbBins1D,sbBinsX,sbBinsY}) sb->setValue(100);
        h->addWidget(sbBins1D);
        labBinsX = new QLabel(this); h->addWidget(labBinsX); h->addWidget(sbBinsX);
        labBinsY = new QLabel(this); h->addWidget(labBinsY); h->addWidget(sbBinsY);
        h->addStretch();
        settings->addLayout(h);
    }
    {
        QHBoxLayout * h = new QHBoxLayout();
        h->addWidget(new QLabel("Range:", this));
        cbAutoRange = new QCheckBox("Auto range", this);
        cbAutoRange->setChecked(true);
        h->addWidget(cbAutoRange);
        h->addStretch();
        settings->addLayout(h);
        QDoubleValidator * dv = new QDoubleValidator(this);
        for (int i = 0; i < 2; i++)
        {
            RangeRows[i] = new QWidget(this);
            QHBoxLayout * ha = new QHBoxLayout(RangeRows[i]);
            ha->setContentsMargins(0,0,0,0);
            labRange[i] = new QLabel(this); ha->addWidget(labRange[i]);
            leFrom[i] = new QLineEdit("0", this); leFrom[i]->setValidator(dv); ha->addWidget(leFrom[i]);
            ha->addWidget(new QLabel("to", this));
            leTo[i] = new QLineEdit("10", this); leTo[i]->setValidator(dv); ha->addWidget(leTo[i]);
            ha->addWidget(new QLabel("mm", this));
            settings->addWidget(RangeRows[i]);
        }
    }
    separator(settings);

    // Generation settings
    {
        QHBoxLayout * h = new QHBoxLayout();
        h->addWidget(new QLabel("Positions:", this));
        sbPoints = new QSpinBox(this);
        sbPoints->setRange(1, 10000000);
        sbPoints->setValue(10000);
        h->addWidget(sbPoints);
        h->addStretch();
        settings->addLayout(h);
    }
    cbLimits = new QCheckBox("Apply material/object limits", this);
    settings->addWidget(cbLimits);
    separator(v);

    {
        QHBoxLayout * h = new QHBoxLayout();
        h->addStretch();
        pbGenerate = new QPushButton("Generate", this);
        pbAbort = new QPushButton("Abort", this);
        pbAbort->setEnabled(false);
        h->addWidget(pbGenerate);
        h->addWidget(pbAbort);
        h->addStretch();
        v->addLayout(h);
        connect(pbGenerate, &QPushButton::clicked, this, &AFloodTestDialog::generate);
        connect(pbAbort, &QPushButton::clicked, this, [this](){ bAbortRequested = true; });
    }
    separator(v);
    labStatus = new QLabel(this);
    labStatus->setWordWrap(true);
    labStatus->setTextInteractionFlags(Qt::TextSelectableByMouse);
    v->addWidget(labStatus);

    connect(cobDimension, &QComboBox::currentIndexChanged, this, [this](int){updateQuantities(); updateControls();});
    connect(cobQuantity, &QComboBox::activated, this, [this](int i)
    {
        if (i >= 0 && i < (int)ShownQuantities.size()) SelectedQuantity[dimension()-1] = ShownQuantities[i];
        updateControls();
    });
    connect(cbAutoRange, &QCheckBox::toggled, this, [this](bool){updateControls();});
    connect(cbLimits, &QCheckBox::clicked, this, [this](bool checked)
    {
        ApplyLimitsPreference = checked;
        updateControls();
    });
    readFromJson(QJsonObject());
}

int AFloodTestDialog::dimension() const
{
    return cobDimension->currentIndex() == 1 ? 2 : 1;
}

QJsonObject AFloodTestDialog::writeToJson() const
{
    QJsonObject js;
    js["Dimension"] = dimension();
    js["Quantity1D"] = static_cast<int>(SelectedQuantity[0]);
    js["Quantity2D"] = static_cast<int>(SelectedQuantity[1]);
    js["Local"] = cbLocal->isChecked();
    js["Overlay"] = cbOverlay->isChecked();
    js["Bins1D"] = sbBins1D->value();
    js["BinsX"] = sbBinsX->value();
    js["BinsY"] = sbBinsY->value();
    js["AutoRange"] = cbAutoRange->isChecked();
    for (int i = 0; i < 2; ++i)
    {
        js[QString("From%1").arg(i)] = leFrom[i]->text();
        js[QString("To%1").arg(i)] = leTo[i]->text();
    }
    js["Positions"] = sbPoints->value();
    js["ApplyLimits"] = ApplyLimitsPreference;
    return js;
}

void AFloodTestDialog::readFromJson(const QJsonObject & js)
{
    // Missing keys (including old configurations) restore defaults, not values
    // from the previously loaded detector. Refresh controls once at the end.
    const QSignalBlocker blockDimension(cobDimension);
    const QSignalBlocker blockRange(cbAutoRange);
    int q = js.value("Quantity1D").toInt(int(QX));
    SelectedQuantity[0] = (q >= QX && q <= QAxial ? static_cast<EQuantity>(q) : QX);
    q = js.value("Quantity2D").toInt(int(QXY));
    SelectedQuantity[1] = (q >= QXY && q <= QAxialR ? static_cast<EQuantity>(q) : QXY);
    cobDimension->setCurrentIndex(js.value("Dimension").toInt(1) == 2 ? 1 : 0);
    cbLocal->setChecked(js.value("Local").toBool(false));
    cbOverlay->setChecked(js.value("Overlay").toBool(false));
    sbBins1D->setValue(js.value("Bins1D").toInt(100));
    sbBinsX->setValue(js.value("BinsX").toInt(100));
    sbBinsY->setValue(js.value("BinsY").toInt(100));
    cbAutoRange->setChecked(js.value("AutoRange").toBool(true));
    for (int i = 0; i < 2; ++i)
    {
        leFrom[i]->setText(js.value(QString("From%1").arg(i)).toString("0"));
        leTo[i]->setText(js.value(QString("To%1").arg(i)).toString("10"));
    }
    sbPoints->setValue(js.value("Positions").toInt(10000));
    ApplyLimitsPreference = js.value("ApplyLimits").toBool(true);
    labStatus->clear();
    refresh();
}

void AFloodTestDialog::refresh()
{
    if (Generating) return;
    const bool anyLimit = BombSet.AdvancedSettings.bOnlyMaterial || BombSet.AdvancedSettings.bOnlyVolume;
    cbLimits->setEnabled(anyLimit);
    cbLimits->setChecked(anyLimit && ApplyLimitsPreference);
    cbLimits->setToolTip(anyLimit ? "Apply the material/object restrictions configured in Advanced settings" : "No limits are set");
    updateQuantities();
    updateControls();
}

QString AFloodTestDialog::quantityTitle(EQuantity q, int index)
{
    switch (q)
    {
    case QX      : return "X";
    case QY      : return "Y";
    case QZ      : return "Z";
    case QR      : return "R";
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

    ShownQuantities.clear();
    QStringList names;
    switch (dimension())
    {
    case 1 :
        ShownQuantities = {QX, QY, QZ, QR};
        names = {"X", "Y", "Z", "R"};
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
    const auto it = std::find(ShownQuantities.begin(), ShownQuantities.end(), SelectedQuantity[dimension()-1]);
    cobQuantity->setCurrentIndex(it == ShownQuantities.end() ? 0 : int(it - ShownQuantities.begin()));
}

void AFloodTestDialog::updateControls()
{
    const int dim = dimension();
    sbBins1D->setVisible(dim == 1);
    sbBinsX->setVisible(dim == 2);
    sbBinsY->setVisible(dim == 2);
    labBinsX->setVisible(dim == 2);
    labBinsY->setVisible(dim == 2);
    const int iq = cobQuantity->currentIndex();
    const bool valid = iq >= 0 && iq < (int)ShownQuantities.size();
    const EQuantity q = valid ? ShownQuantities[iq] : QX;
    auto axisName = [q](int i)
    {
        if (q == QAxial || (q == QAxialR && i == 0)) return QString("Axial");
        return quantityTitle(q, i);
    };
    labBinsX->setText(axisName(0) + ":");
    labBinsY->setText(axisName(1) + ":");
    for (int i = 0; i < 2; i++)
    {
        RangeRows[i]->setVisible(i < dim && !cbAutoRange->isChecked());
        labRange[i]->setText(axisName(i) + ": from");
    }
    cbLocal->setEnabled(valid && q != QR && q != QAxial && q != QAxialR);
    cobQuantity->setToolTip(BombSet.FloodSettings.Shape == AFloodSettings::Cylinder
                           ? "R is the perpendicular distance to the cylinder axis; Axial is relative to the center."
                           : "R is the distance from the center.");
    const bool profileCoord = dim == 1 && valid && profileCoordinate(BombSet.FloodSettings, q) >= 0;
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
    refresh(); // the shape or restrictions may have changed since the dialog was opened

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
    const bool      local = cbLocal->isChecked();
    const int       bins = dim == 1 ? sbBins1D->value() : sbBinsX->value();
    const int       binsY = sbBinsY->value();
    const bool overlay = cbOverlay->isEnabled() && cbOverlay->isChecked();

    double from[3] = {0, 0, 0}, to[3] = {1, 1, 1};
    autoRange(fs, q, local, from, to);
    if (!cbAutoRange->isChecked())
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
    std::vector<QPointer<QWidget>> disabledWindows;
    for (QWidget * w : QApplication::topLevelWidgets())
        if (w != this && w->isEnabled() && !isAncestorOf(w)) {disabledWindows.emplace_back(w); w->setEnabled(false);}
    // Disabling the parent can implicitly disable this modeless dialog as well.
    // Re-enable this window explicitly, then lock only its configuration controls.
    setEnabled(true);
    SettingsPanel->setEnabled(false);
    pbGenerate->setEnabled(false);
    pbAbort->setEnabled(true);
    const QPointer<AFloodTestDialog> alive(this);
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
                if (!alive)
                {
                    delete hist;
                    for (auto & w : disabledWindows) if (w) w->setEnabled(true);
                    return;
                }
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

    const double generationSeconds = 0.001 * timer.elapsed();
    pbAbort->setEnabled(false);
    for (auto & w : disabledWindows) if (w) w->setEnabled(true);
    disabledWindows.clear();
    const char * opt = dim == 1 ? "hist" : "colz";
    emit requestDraw(hist, opt, true, true);
    if (!alive) return;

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
            if (!alive) return;
        }
    }

    QString status = QString("%1 accepted · %2 attempts · acceptance %3 % · %4 s")
                         .arg(accepted).arg(attempts).arg(attempts > 0 ? 100.0 * accepted / attempts : 0, 0, 'g', 4)
                         .arg(generationSeconds, 0, 'f', 2);
    if (!failure.isEmpty())  status += "\n" + failure;
    if (applyLimits) status += "\nReference overlay disabled with spatial restrictions.";
    labStatus->setText(status);
    SettingsPanel->setEnabled(true);
    pbGenerate->setEnabled(true);
    pbAbort->setEnabled(false);
    Generating = false;
    refresh();
    if (CloseRequested) QDialog::reject();
}
