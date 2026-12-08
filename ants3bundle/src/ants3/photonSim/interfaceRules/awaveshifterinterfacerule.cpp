#include "awaveshifterinterfacerule.h"
#include "aspectralreemissionsampler.h"
#include "aerrorhub.h"
#include "aphoton.h"
#include "amaterial.h"
#include "arandomhub.h"
#include "aphotonstatistics.h"
#include "aphotonsimhub.h"
#include "ajsontools.h"
#include "afiletools.h"

#include <QJsonObject>
#include <QJsonArray>
#include <QDebug>

#include "TMath.h"
#include <cmath>
#include <utility>

AWaveshifterInterfaceRule::AWaveshifterInterfaceRule(int MatFrom, int MatTo)
    : AInterfaceRule(MatFrom, MatTo), WaveSet(APhotonSimHub::getConstInstance().Settings.WaveSet) {}

namespace
{
    using SpectralTable = std::vector<std::pair<double, double>>;

    QString checkTable(const SpectralTable & table, bool probability)
    {
        const QString name = probability ? "Reemission probability" : "Emission spectrum";
        if (table.empty()) return name + " not loaded";
        bool positive = false;
        for (size_t i = 0; i < table.size(); ++i)
        {
            const auto & rec = table[i];
            if (!std::isfinite(rec.first) || rec.first <= 0 ||
                (i != 0 && rec.first <= table[i-1].first))
                return name + ": wavelengths must be finite, positive and strictly increasing";
            if (!std::isfinite(rec.second) || rec.second < 0 || (probability && rec.second > 1))
                return name + (probability ? ": probabilities must be finite and in [0,1]" :
                                              ": intensities must be finite and nonnegative");
            positive |= rec.second > 0;
        }
        if (!probability && !positive) return name + ": at least one intensity must be positive";
        return {};
    }

    bool readTable(const QJsonValue & value, SpectralTable & table)
    {
        if (!value.isArray()) return false;
        SpectralTable candidate;
        for (const QJsonValue & row : value.toArray())
        {
            if (!row.isArray()) return false;
            const QJsonArray pair = row.toArray();
            if (pair.size() < 2 || !pair[0].isDouble() || !pair[1].isDouble()) return false;
            candidate.emplace_back(pair[0].toDouble(), pair[1].toDouble());
        }
        if (candidate.empty()) return false;
        table = std::move(candidate);
        return true;
    }
}

void AWaveshifterInterfaceRule::initializeWaveResolved()
{
    ReemissionProbabilityBinned.clear();
    EmissionSpectrumBinned.clear();
    EmissionCumulativeReverse.clear();
    if (!WaveSet.Enabled) return;

    // Each table can be previewed independently in the editor.
    if (checkTable(ReemissionProbability, true).isEmpty())
        WaveSet.toStandardBins(ReemissionProbability, ReemissionProbabilityBinned, AWaveResSettings::ExpandWithZero);
    if (checkTable(EmissionSpectrum, false).isEmpty())
    {
        WaveSet.toStandardBins(EmissionSpectrum, EmissionSpectrumBinned, AWaveResSettings::ExpandWithZero);
        SpectralReemission::buildReverseCumulative(EmissionSpectrumBinned, EmissionCumulativeReverse);
    }
}

#include "astatisticshub.h"
AInterfaceRule::EInterfaceRuleResult AWaveshifterInterfaceRule::calculate(APhoton *Photon, const double *NormalVector)
{
    //currently assuming there is no scattering on original wavelength - only reemission or absorption

    if (Photon->waveIndex < 0 ||
        static_cast<size_t>(Photon->waveIndex) >= ReemissionProbabilityBinned.size() ||
        EmissionCumulativeReverse.empty())
    {
        Status = Absorption;
        return Absorbed;
    }

    const double prob = ReemissionProbabilityBinned[Photon->waveIndex];
    if (RandomHub.uniform() < prob)
    {
        if (!SpectralReemission::sampleWaveIndex(EmissionCumulativeReverse, Photon->waveIndex,
                                                !ConserveEnergy, RandomHub))
        {
            Status = Absorption;
            return Absorbed;
        }
        AStatisticsHub::getInstance().SimStat.SurfaceReemission++;

        if (ReemissionModel == 0)
        {
            Photon->generateRandomDir();
            //enering new volume or backscattering?
            //normal is in the positive direction in respect to the original direction!
            if (Photon->v[0]*NormalVector[0] + Photon->v[1]*NormalVector[1] + Photon->v[2]*NormalVector[2] < 0)
            {
                // qDebug()<<"   scattering back";
                Status = LambertianReflection;
                return Back;
            }
            // qDebug()<<"   continuing to the next volume";
            Status = Transmission;
            return Forward;
        }

        double norm2 = 0;
        if (ReemissionModel == 1)
        {
            // qDebug()<<"2Pi lambertian scattering backward";
            do
            {
                Photon->generateRandomDir();
                Photon->v[0] -= NormalVector[0]; Photon->v[1] -= NormalVector[1]; Photon->v[2] -= NormalVector[2];
                norm2 = Photon->v[0]*Photon->v[0] + Photon->v[1]*Photon->v[1] + Photon->v[2]*Photon->v[2];
            }
            while (norm2 < 0.000001);

            double normInverted = 1.0/TMath::Sqrt(norm2);
            Photon->v[0] *= normInverted; Photon->v[1] *= normInverted; Photon->v[2] *= normInverted;
            Status = LambertianReflection;

            return Back;
        }

        // qDebug()<<"2Pi lambertian scattering forward";
        do
        {
            Photon->generateRandomDir();
            Photon->v[0] += NormalVector[0]; Photon->v[1] += NormalVector[1]; Photon->v[2] += NormalVector[2];
            norm2 = Photon->v[0]*Photon->v[0] + Photon->v[1]*Photon->v[1] + Photon->v[2]*Photon->v[2];
        }
        while (norm2 < 0.000001);

        double normInverted = 1.0/TMath::Sqrt(norm2);
        Photon->v[0] *= normInverted; Photon->v[1] *= normInverted; Photon->v[2] *= normInverted;
        Status = Transmission;
        return Forward;
    }

    // else absorption
    Status = Absorption;
    return Absorbed;
}

QString AWaveshifterInterfaceRule::getReportLine() const
{
    QString s = QString("RProb %1 pts; Spectr %2 pts; Mod: ").arg(ReemissionProbability.size()).arg(EmissionSpectrum.size());
    switch( ReemissionModel )
    {
    case 0:
        s += "Iso";
        break;
    case 1:
        s += "Lamb_B";
        break;
    case 2:
        s += "Lamb_F";
        break;
    }
    return s;
}

QString AWaveshifterInterfaceRule::getLongReportLine() const
{
    QString s = "--> Wavelength shifter <--\n";
    s += QString("Reemission probaility from %1 to %2 nm\n").arg(ReemissionProbability.front().first).arg(ReemissionProbability.back().first);
    s += QString("Number of points: %1\n").arg(ReemissionProbability.size());
    s += QString("Emission spectrum from %1 to %2 nm\n").arg(EmissionSpectrum.front().first).arg(EmissionSpectrum.back().first);
    s += QString("Number of points: %1\n").arg(EmissionSpectrum.size());
    s += "Reemission model: ";
    switch( ReemissionModel )
    {
    case 0:
        s += "isotropic";
        break;
    case 1:
        s += "Lambertian, back";
        break;
    case 2:
        s += "Lambertian, forward";
        break;
    }
    return s;
}

QString AWaveshifterInterfaceRule::getDescription() const
{
    QString txt = "Each incoming photon is absorbed. A photon without a defined wavelength "
        "(including wavelength-unresolved simulation) is not re-emitted.\n\n"
        "For a wavelength-resolved photon, the re-emission probability is evaluated at its wavelength. "
        "If re-emission is triggered, a wavelength node is sampled from the emission spectrum.\n"
        "Unless Ignore energy conservation is checked, only the same or longer wavelengths are allowed. "
        "If no allowed emission intensity exists, the photon is absorbed.\n\n"
        "The re-emission direction is isotropic (4Pi) or Lambertian (backward or forward). "
        "No emission delay is added.";
    return txt;
}

QString AWaveshifterInterfaceRule::loadReemissionProbability(const QString & fileName)
{
    SpectralTable candidate;
    QString err = ftools::loadPairs(fileName, candidate, true);
    if (err.isEmpty()) err = checkTable(candidate, true);
    if (err.isEmpty()) ReemissionProbability = std::move(candidate);
    return err;
}

QString AWaveshifterInterfaceRule::loadEmissionSpectrum(const QString & fileName)
{
    SpectralTable candidate;
    QString err = ftools::loadPairs(fileName, candidate, true);
    if (err.isEmpty()) err = checkTable(candidate, false);
    if (err.isEmpty()) EmissionSpectrum = std::move(candidate);
    return err;
}

void AWaveshifterInterfaceRule::doWriteToJson(QJsonObject & json) const
{
    QJsonArray arRP;
    jstools::writeDPairVectorToArray(ReemissionProbability, arRP);
    json["ReemissionProbability"] = arRP;

    QJsonArray arEm;
    jstools::writeDPairVectorToArray(EmissionSpectrum, arEm);
    json["EmissionSpectrum"] = arEm;
    json["ReemissionModel"] = ReemissionModel;

    json["ConserveEnergy"] = ConserveEnergy;
}

bool AWaveshifterInterfaceRule::doReadFromJson(const QJsonObject & json)
{
    const QJsonValue model = json.value("ReemissionModel");
    if (model.isUndefined())
    {
        ReemissionModel = 1;
        qWarning() << "Load WLS optical override: ReemissionModel not given, assuming Lambert back";
    }
    else
    {
        if (!model.isDouble() || model.toDouble() != model.toInt(-1))
        {
            AErrorHub::addQError("SurfaceWLS ReemissionModel must be an integer");
            return false;
        }
        ReemissionModel = model.toInt();
    }

    if (!readTable(json.value("ReemissionProbability"), ReemissionProbability))
    {
        AErrorHub::addQError("SurfaceWLS ReemissionProbability must contain numeric wavelength/probability pairs");
        return false;
    }
    if (!readTable(json.value("EmissionSpectrum"), EmissionSpectrum))
    {
        AErrorHub::addQError("SurfaceWLS EmissionSpectrum must contain numeric wavelength/intensity pairs");
        return false;
    }

    const QJsonValue conserve = json.value("ConserveEnergy");
    if (!conserve.isUndefined() && !conserve.isBool())
    {
        AErrorHub::addQError("SurfaceWLS ConserveEnergy must be a Boolean");
        return false;
    }
    ConserveEnergy = conserve.toBool(false); // legacy default: ignore energy conservation
    return true;
}

QString AWaveshifterInterfaceRule::doCheckOverrideData()
{
    if (ReemissionModel < 0 || ReemissionModel > 2) return "Invalid reemission model";

    // The spectra are unused when wavelength resolution is off. Retain the
    // historical requirement for both tables, but defer their physical validation.
    if (ReemissionProbability.empty()) return "Reemission probability not loaded";
    if (EmissionSpectrum.empty()) return "Emission spectrum not loaded";
    if (!WaveSet.Enabled)
    {
        initializeWaveResolved();
        return {};
    }

    QString err = checkTable(ReemissionProbability, true);
    if (!err.isEmpty()) return err;
    err = checkTable(EmissionSpectrum, false);
    if (!err.isEmpty()) return err;

    initializeWaveResolved();
    if (WaveSet.Enabled && (EmissionCumulativeReverse.empty() || EmissionCumulativeReverse.back() <= 0))
        return "Binned emission spectrum: finite positive integral required";
    return "";
}
