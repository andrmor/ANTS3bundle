#include "aspectralbasicinterfacerule.h"
#include "aphoton.h"
#include "aphotonsimhub.h"
#include "aphotonstatistics.h"
#include "ajsontools.h"

#include <QJsonObject>
#include <QDebug>
#include <QFile>
#include <QTextStream>
#include <QRegularExpression>
#include <QStringList>

#include <cmath>

ASpectralBasicInterfaceRule::ASpectralBasicInterfaceRule(int MatFrom, int MatTo)
    : ABasicInterfaceRule(MatFrom, MatTo), WaveSet(APhotonSimHub::getConstInstance().Settings.WaveSet)
{
    Wave     = {200, 800};
    ProbLoss = {0,   1.0};
    ProbRef  = {1.0, 0};
    ProbDiff = {0,   0};
}

AInterfaceRule::EInterfaceRuleResult ASpectralBasicInterfaceRule::calculate(APhoton *Photon, const double *NormalVector)
{
    const int waveIndex = Photon->waveIndex;
    if (!WaveSet.Enabled || waveIndex == -1)
    {
        Abs  = EffectiveAbs;
        Spec = EffectiveSpec;
        Scat = EffectiveScat;
    }
    else
    {
        Abs  = ProbLossBinned[waveIndex];
        Spec = ProbRefBinned[waveIndex];
        Scat = ProbDiffBinned[waveIndex];
    }

    return ABasicInterfaceRule::calculate(Photon, NormalVector);
}

QString ASpectralBasicInterfaceRule::getReportLine() const
{
    return QString("Spectral data with %1 points").arg(Wave.size());
}

QString ASpectralBasicInterfaceRule::getLongReportLine() const
{
    QString s = "--> Simplistic spectral <--\n";
    s += QString("Spectral data from %1 to %2 nm\n").arg(Wave.front()).arg(Wave.back());
    s += QString("Number of points: %1\n").arg(Wave.size());
    s += QString("Effective wavelength: %1").arg(effectiveWavelength);
    return s;
}

QString ASpectralBasicInterfaceRule::getDescription() const
{
    QString txt = "This interface defines three wavelength-dependent parameters:\n"
                  "1) Absorption - the probability the photon is killed\n"
                  "2) Specuar reflection - the probability of specular reflection (flat or rough surface: see below)\n"
                  "3) Scattering\n"
                  "    3a) Lambertian back in 2Pi\n"
                  "    3b) Lambertian forward in 2Pi\n"
                  "    3c) Isotropic scattering in 4Pi\n"
                  "All values must be in the range from 0 to 1\n"
                  "If the sum does not ammounts to 1, the remaining fraction is the \"normal\" Freshnel/Snell physics\n"
                  "\n"
                  "Data are to be loaded from a text file, with every line containing 4 numbers:\n"
                  "wavelength[nm] absorption_prob[0..1] reflection_prob[0..1] scattering_prob[0..1]\n"
                  "\n"
                  "Rough surface settings affect explicit specular reflection and the remaining Fresnel/Snell interactions. "
                  "Explicit isotropic and Lambertian scattering use the global surface normal.";
    return txt;
}

void ASpectralBasicInterfaceRule::doWriteToJson(QJsonObject & json) const
{
    json["ScatMode"] = ScatterModel;
    json["EffWavelength"] = effectiveWavelength;

    if (Wave.size() != ProbLoss.size() || Wave.size() != ProbRef.size() || Wave.size() != ProbDiff.size())
    {
        qWarning() << "Mismatch in data size for SpectralBasicOverride! skipping data!";
        return;
    }
    QJsonArray sp;
    for (size_t i = 0; i < Wave.size(); i++)
    {
        QJsonArray ar;
        ar << Wave.at(i) << ProbLoss.at(i) << ProbRef.at(i) << ProbDiff.at(i);
        sp << ar;
    }
    json["Data"] = sp;
}

bool ASpectralBasicInterfaceRule::doReadFromJson(const QJsonObject & json)
{
    const QJsonValue mode = json.value("ScatMode");
    if (!mode.isDouble()) return false;
    ScatterModel = mode.toInt(-1);  // do not round fractional values

    const QJsonValue effWave = json.value("EffWavelength");
    if (!effWave.isDouble()) return false;
    effectiveWavelength = effWave.toDouble();

    //after constructor vectors are not empty!
    Wave.clear();
    ProbLoss.clear();
    ProbRef.clear();
    ProbDiff.clear();

    QJsonArray sp;
    if ( !jstools::parseJson(json, "Data", sp) ) return false;
    size_t size = sp.size();
    if (size == 0) return false;

    Wave.    resize(size);
    ProbLoss.resize(size);
    ProbRef. resize(size);
    ProbDiff.resize(size);

    for (size_t i = 0; i < size; i++)
    {
        QJsonArray ar = sp[i].toArray();
        if (ar.size() != 4) return false;
        for (const QJsonValue & value : ar)
            if (!value.isDouble()) return false;

        Wave[i]     = ar[0].toDouble();
        ProbLoss[i] = ar[1].toDouble();
        ProbRef[i]  = ar[2].toDouble();
        ProbDiff[i] = ar[3].toDouble();
    }
    return true;
}

void ASpectralBasicInterfaceRule::initializeWaveResolved()
{
    // Undefined-wavelength photons use the effective wavelength directly,
    // independently of the simulation wavelength grid.
    EffectiveAbs  = AWaveResSettings::getInterpolatedValue(effectiveWavelength, Wave, ProbLoss);
    EffectiveSpec = AWaveResSettings::getInterpolatedValue(effectiveWavelength, Wave, ProbRef);
    EffectiveScat = AWaveResSettings::getInterpolatedValue(effectiveWavelength, Wave, ProbDiff);

    if (WaveSet.Enabled)
    {
        WaveSet.toStandardBins(Wave, ProbLoss, ProbLossBinned, AWaveResSettings::ExpandWithLastValues);
        WaveSet.toStandardBins(Wave, ProbRef,  ProbRefBinned, AWaveResSettings::ExpandWithLastValues);
        WaveSet.toStandardBins(Wave, ProbDiff, ProbDiffBinned, AWaveResSettings::ExpandWithLastValues);
    }
    else
    {
        ProbLossBinned.clear();
        ProbRefBinned.clear();
        ProbDiffBinned.clear();
    }
}

namespace
{
    QString checkSpectralData(const std::vector<double> & wave,
                              const std::vector<double> & loss,
                              const std::vector<double> & ref,
                              const std::vector<double> & diff)
    {
        if (wave.empty()) return "Spectral data are not defined";
        if (wave.size() != loss.size() || wave.size() != ref.size() || wave.size() != diff.size())
            return "Spectral data do not match in size";

        for (size_t i = 0; i < wave.size(); i++)
        {
            if (!std::isfinite(wave[i]) || wave[i] <= 0)
                return "Wavelengths must be finite and positive";
            if (i != 0 && wave[i] <= wave[i-1])
                return QString("Wavelengths must be strictly increasing: %1 nm follows %2 nm").arg(wave[i]).arg(wave[i-1]);
            if (!std::isfinite(loss[i]) || loss[i] < 0 || loss[i] > 1.0)
                return "Absorption probability has to be finite and in the range of [0, 1.0]";
            if (!std::isfinite(ref[i]) || ref[i] < 0 || ref[i] > 1.0)
                return "Reflection probability has to be finite and in the range of [0, 1.0]";
            if (!std::isfinite(diff[i]) || diff[i] < 0 || diff[i] > 1.0)
                return "Scattering probability has to be finite and in the range of [0, 1.0]";
            const double sum = loss[i] + ref[i] + diff[i];
            if (sum > 1.0)
                return QString("Sum of probabilities is larger than 1.0 for wavelength of %1 nm").arg(wave[i]);
        }
        return "";
    }
}

QString ASpectralBasicInterfaceRule::loadData(const QString & fileName)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly | QFile::Text))
        return QString("Could not open file %1").arg(fileName);

    // Read into temporary vectors: preserve the old data on any error.
    std::vector<double> wave, loss, ref, diff;
    QTextStream in(&file);
    const QRegularExpression rx("[\\s,:]+");
    int lineNumber = 0;
    while (!in.atEnd())
    {
        QString line = in.readLine();
        ++lineNumber;
        const qsizetype comment = line.indexOf('#');
        if (comment >= 0) line.truncate(comment);
        line = line.trimmed();
        if (line.isEmpty()) continue;

        const QStringList fields = line.split(rx, Qt::SkipEmptyParts);
        if (fields.size() != 4)
            return QString("Expected four numerical values on line %1").arg(lineNumber);

        double values[4];
        for (int i = 0; i < 4; i++)
        {
            bool ok = false;
            values[i] = fields[i].toDouble(&ok);
            if (!ok || !std::isfinite(values[i]))
                return QString("Invalid numerical value on line %1, column %2").arg(lineNumber).arg(i+1);
        }
        wave.push_back(values[0]);
        loss.push_back(values[1]);
        ref.push_back(values[2]);
        diff.push_back(values[3]);
    }
    if (in.status() != QTextStream::Ok || file.error() != QFileDevice::NoError)
        return QString("Error reading file %1").arg(fileName);

    const QString err = checkSpectralData(wave, loss, ref, diff);
    if (!err.isEmpty()) return err;

    Wave.swap(wave);
    ProbLoss.swap(loss);
    ProbRef.swap(ref);
    ProbDiff.swap(diff);
    return "";
}

QString ASpectralBasicInterfaceRule::doCheckOverrideData()
{
    const QString err = checkSpectralData(Wave, ProbLoss, ProbRef, ProbDiff);
    if (!err.isEmpty()) return err;
    if (!std::isfinite(effectiveWavelength) || effectiveWavelength <= 0)
        return "Effective wavelength must be finite and positive";
    if (ScatterModel < 0 || ScatterModel > 2) return "Unknown scattering option";
    return "";
}
