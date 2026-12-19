#include "amaterial.h"
#include "aspectralreemissionsampler.h"
#include "ajsontools.h"
#include "afiletools.h"
#include "aerrorhub.h"
#include "arandomhub.h"

#include <QDebug>
#include <QStandardPaths>
#include <QFile>

#include "TH1D.h"
#include "TRandom2.h"
#include "TGeoMaterial.h"

#include <algorithm>
#include <cmath>

AMaterial::AMaterial()
{
    clear();
}

double AMaterial::getRefractiveIndex(int iWave) const
{
    if (iWave == -1 || _RefIndex_WaveBinned.empty()) return RefIndex;
    return _RefIndex_WaveBinned[iWave];
}

const std::complex<double> & AMaterial::getComplexRefractiveIndex(int iWave) const
{
    if (iWave == -1 || _RefIndex_Comlex_WaveBinned.empty()) return RefIndexComplex;
    return _RefIndex_Comlex_WaveBinned[iWave];
}

bool AMaterial::isValidMetalIndex(double n, double k)
{
    return std::isfinite(n) && n > 0.0 && std::isfinite(k);
}

QString AMaterial::checkMetalIndexTable(const std::vector<std::pair<double, std::complex<double>>> & data)
{
    // Empty table is valid: use the scalar complex index in that case.
    for (size_t i = 0; i < data.size(); ++i)
    {
        const auto & rec = data[i];
        if (!std::isfinite(rec.first) || rec.first <= 0.0)
            return "Metal refractive-index wavelengths must be finite and positive";
        if (i != 0 && rec.first <= data[i-1].first)
            return "Metal refractive-index wavelengths must be strictly increasing";
        if (!isValidMetalIndex(rec.second.real(), rec.second.imag()))
            return "Metal refractive index requires finite n > 0 and finite extinction coefficient k";
    }
    return "";
}

double AMaterial::calculateMetalReflectivity(double cosTheta, double nFrom, const std::complex<double> & index)
{
    const std::complex<double> N(index.real(), std::abs(index.imag()));
    const double cos1 = std::min(std::abs(cosTheta), 1.0);
    // Equal lossless indices have no interface reflection, even at grazing incidence.
    if (N.real() == nFrom && N.imag() == 0.0) return 0.0;
    if (cos1 == 0.0) return 1.0;

    const double sin1 = std::sqrt((1.0 - cos1) * (1.0 + cos1));
    if (N.imag() == 0.0 && nFrom*sin1 >= N.real()) return 1.0;
    const std::complex<double> sin2 = sin1 / N * nFrom;
    const std::complex<double> cos2 = std::sqrt(1.0 - sin2*sin2);
    const std::complex<double> rs = (nFrom*cos1 - N*cos2) / (nFrom*cos1 + N*cos2);
    const std::complex<double> rp = (-N*cos1 + nFrom*cos2) / (N*cos1 + nFrom*cos2);
    const double R = 0.5 * (std::norm(rs) + std::norm(rp));
    // Limit roundoff at the probability endpoints, without concealing NaN.
    return std::min(std::max(R, 0.0), 1.0);
}

double AMaterial::getAbsorptionCoefficient(int iWave) const
{
    if (Dielectric)
    {
        //qDebug() << iWave << absWaveBinned.size();
        if (iWave == -1 || _AbsCoeff_WaveBinned.empty()) return AbsCoeff;
        return _AbsCoeff_WaveBinned[iWave];
    }
    else
    {
        return 1e50;
        //if (iWave == -1 || Abs_FromComplex_WaveBinned.empty()) return Abs_FromComplex;
        //return Abs_FromComplex_WaveBinned[iWave];
    }
}

double AMaterial::getReemissionProbability(int iWave) const
{
    //qDebug() << "reemis->" << iWave << ( reemissionProbBinned.size() > 0 ? reemissionProbBinned.at(iWave) : reemissionProb );
    if (iWave == -1 || _ReemissionProb_WaveBinned.empty()) return ReemissionProb;
    return _ReemissionProb_WaveBinned[iWave];
}

bool AMaterial::generateReemissionWaveIndex(int & waveIndex, ARandomHub & Random) const
{
    // Preserve wavelength-unresolved re-emission and the diffuse-medium mode.
    if (waveIndex == -1 || !_PrimarySpectrumHist)
    {
        waveIndex = -1;
        return true;
    }

    return SpectralReemission::sampleWaveIndex(_PrimarySpectrumCumulativeReverse, waveIndex,
                                               IgnoreEnergyConservationInReemission, Random);
}

double AMaterial::getSpeedOfLight(int iWave) const
{
    double refIndexReal;
    if (Dielectric) refIndexReal = getRefractiveIndex(iWave);
    else
    {
        if (iWave == -1 || _RefIndex_Comlex_WaveBinned.empty()) refIndexReal = RefIndexComplex.real();
        else refIndexReal = _RefIndex_Comlex_WaveBinned[iWave].real();
    }

    return c_in_vac / refIndexReal;
}

void AMaterial::generateTGeoMat(const QString & geoMatName)
{
    _GeoMat = Composition.constructGeoMaterial(geoMatName);
}

double AMaterial::FT(double td, double tr, double t) const
{
    return 1.0 - ((tr + td) / td) * exp(- t / td) + (tr / td) * exp(- t * (1.0 / tr + 1.0 / td));
}

double single_exp(double t, double tau2)
{
    return exp(-1.0*t/tau2)/tau2;
}
double bi_exp(double t, double tau1,double tau2)
{
    return exp(-1.0*t/tau2)*(1.0-exp(-1.0*t/tau1))/tau2/tau2*(tau1+tau2);
}

double AMaterial::generatePrimScintTime(ARandomHub & Random) const
{
    double DecayTime = 0;
    if (PriScint_Decay.size() == 1) DecayTime = PriScint_Decay.front().first;
    else
    {
        //selecting decay time component
        const double generatedStatWeight = _PrimScintSumStatWeight_Decay * Random.uniform();
        double cumulativeStatWeight = 0;
        for (size_t i = 0; i < PriScint_Decay.size(); i++)
        {
            cumulativeStatWeight += PriScint_Decay[i].second;
            if (generatedStatWeight < cumulativeStatWeight)
            {
                DecayTime = PriScint_Decay[i].first;
                break;
            }
        }
    }

    if (DecayTime == 0)
        return 0; // decay time is 0 -> rise time is ignored

    double RiseTime = 0;
    if (PriScint_Raise.size() == 1) RiseTime = PriScint_Raise.front().first;
    else
    {
        //selecting raise time component
        const double generatedStatWeight = _PrimScintSumStatWeight__Raise * Random.uniform();
        double cumulativeStatWeight = 0;
        for (size_t i = 0; i < PriScint_Raise.size(); i++)
        {
            cumulativeStatWeight += PriScint_Raise[i].second;
            if (generatedStatWeight < cumulativeStatWeight)
            {
                RiseTime = PriScint_Raise[i].first;
                break;
            }
        }
    }

    if (RiseTime == 0)
        return Random.exp(DecayTime);

    double EmissionTime = 0;
    // From G4Scintillation of Geant4
    double d = (RiseTime + DecayTime) / DecayTime;
    while (true)
    {
        double ran1 = Random.uniform();
        double ran2 = Random.uniform();
        EmissionTime = -1.0 * DecayTime * log(1.0 - ran1);
        double gg = d * single_exp(EmissionTime, DecayTime);
        if (ran2 <= bi_exp(EmissionTime, RiseTime, DecayTime) / gg)
            break;
    }

    return EmissionTime;
}

#include "aphotonsimhub.h"
void AMaterial::updateRuntimeOpticalProperties()
{
    // Normalize before interpolation, including material values assigned directly in C++.
    if (!Dielectric)
    {
        RefIndexComplex.imag(std::abs(RefIndexComplex.imag()));
        for (auto & rec : RefIndexComplex_Wave)
            rec.second.imag(std::abs(rec.second.imag()));
    }

    const AWaveResSettings & WaveSet = APhotonSimHub::getInstance().Settings.WaveSet;
    const int WaveNodes = WaveSet.countNodes();
    _RefIndex_WaveBinned.clear();
    _AbsCoeff_WaveBinned.clear();
    _RefIndex_Comlex_WaveBinned.clear();
    _Rayleigh_WaveBinned.clear();
    _ReemissionProb_WaveBinned.clear();
    clearDynamicProperties();

    if (WaveSet.Enabled)
    {
        if (Dielectric)
        {
            if (!RefIndex_Wave.empty())
            {
                WaveSet.toStandardBins(RefIndex_Wave, _RefIndex_WaveBinned, AWaveResSettings::ExpandWithLastValues);
                for (double d : _RefIndex_WaveBinned) _RefIndex_Comlex_WaveBinned.push_back({d, 0}); // !!!*** still need?
            }
            if (!AbsCoeff_Wave.empty()) WaveSet.toStandardBins(AbsCoeff_Wave, _AbsCoeff_WaveBinned, AWaveResSettings::ExpandWithLastValues);
        }
        else
        {
            if (!RefIndexComplex_Wave.empty())
            {
                WaveSet.toStandardBins(RefIndexComplex_Wave, _RefIndex_Comlex_WaveBinned, AWaveResSettings::ExpandWithLastValues);
            }
        }

        if (!ReemissionProb_Wave.empty())
            WaveSet.toStandardBins(ReemissionProb_Wave, _ReemissionProb_WaveBinned, AWaveResSettings::ExpandWithZero);

        if (RayleighMFP != 0)
        {
            double baseWave4 = RayleighWave * RayleighWave * RayleighWave * RayleighWave;
            double base = RayleighMFP / baseWave4;
            for (int i = 0; i < WaveNodes; i++)
            {
                double wave  = WaveSet.From + WaveSet.Step * i;
                double wave4 = wave * wave * wave * wave;
                _Rayleigh_WaveBinned.push_back(base * wave4);
            }
        }

        const double histFrom = WaveSet.From - 0.5 * WaveSet.Step;
        const double histTo   = histFrom + WaveNodes * WaveSet.Step;

        if (!PrimarySpectrum.empty())
        {
            delete _PrimarySpectrumHist;
            //_PrimarySpectrumHist = new TH1D("", "Primary scintillation", WaveNodes, WaveSet.From, WaveSet.To + WaveSet.Step);
            _PrimarySpectrumHist = new TH1D("", "Primary scintillation", WaveNodes, histFrom, histTo);

            std::vector<double> y;
            WaveSet.toStandardBins(PrimarySpectrum, y, AWaveResSettings::ExpandWithZero);
            for (int j = 1; j < WaveNodes + 1; j++)  _PrimarySpectrumHist->SetBinContent(j, y[j-1]);
            _PrimarySpectrumHist->GetIntegral(); //to make thread safe

            SpectralReemission::buildReverseCumulative(y, _PrimarySpectrumCumulativeReverse);
        }

        if (!SecondarySpectrum.empty())
        {
            delete _SecondarySpectrumHist;
            //_SecondarySpectrumHist = new TH1D("","Secondary scintillation", WaveNodes, WaveSet.From, WaveSet.To + WaveSet.Step);
            _SecondarySpectrumHist = new TH1D("", "Secondary scintillation", WaveNodes, histFrom, histTo);

            std::vector<double> y;
            WaveSet.toStandardBins(SecondarySpectrum, y, AWaveResSettings::ExpandWithZero);
            for (int j = 1; j<WaveNodes+1; j++)  _SecondarySpectrumHist->SetBinContent(j, y[j-1]);
            _SecondarySpectrumHist->GetIntegral(); //to make thread safe
        }
    }

    //updating sum stat weights for primary scintillation time generator
    _PrimScintSumStatWeight_Decay = 0;
    _PrimScintSumStatWeight__Raise = 0;
    for (const auto & pair : PriScint_Decay) _PrimScintSumStatWeight_Decay += pair.second;
    for (const auto & pair : PriScint_Raise) _PrimScintSumStatWeight__Raise += pair.second;
}

void AMaterial::clear()
{
    Name = "Undefined";

    CompositionType = Direct;
    G4MaterialName.clear();
    NCrystalMaterialName.clear();

    RefIndex = 1.0;
    AbsCoeff = RayleighMFP = ReemissionProb = 0;
    IgnoreEnergyConservationInReemission = false;
    ElDriftVelocity = DefaultDriftVelocity;
    SecScintYieldPerMillimeter = false;
    W = SecScintPhotonYield = SecScintDecayTime = ElDiffusionL = ElDiffusionT = 0;
    RayleighWave = 500.0;
    CustomScatterMFP = 0;
    Comments = "";
    Tags.clear();

    Dielectric = true;
    RefIndexComplex = {1.0, 0};
    RefIndexComplex_Wave.clear();
    _RefIndex_Comlex_WaveBinned.clear();

    PriScint_Decay.clear();
    PriScint_Decay.push_back( {0, 1.0} );
    PriScint_Raise.clear();
    PriScint_Raise.push_back( {0, 1.0} );

    _Rayleigh_WaveBinned.clear();

    RefIndex_Wave.clear();
    _RefIndex_WaveBinned.clear();

    AbsCoeff_Wave.clear();
    _AbsCoeff_WaveBinned.clear();

    ReemissionProb_Wave.clear();
    _ReemissionProb_WaveBinned.clear();

    PrimarySpectrum.clear();

    SecondarySpectrum.clear();

    PhotonYield = 0;
    FanoS1 = 1.0;

    _GeoMat = nullptr; //if created, will be deleted by TGeoManager
    _GeoMed = nullptr; //if created, will be deleted by TGeoManager

    clearDynamicProperties();
}

void AMaterial::clearDynamicProperties()
{
    delete _PrimarySpectrumHist;   _PrimarySpectrumHist   = nullptr;
    delete _SecondarySpectrumHist; _SecondarySpectrumHist = nullptr;
    _PrimarySpectrumCumulativeReverse.clear();
}

QString AMaterial::convertPressureToDensity()
{
    return Composition.convertPressureToDensity();
}

void AMaterial::writeToJson(QJsonObject & json) const
{
    json["*Name"] = Name;

    QJsonObject jsComp;
        Composition.writeToJson(jsComp);
        QString typeStr;
        switch (CompositionType)
        {
        case Direct           : typeStr = "Direct";   break;
        case Geant4Material   : typeStr = "Geant4";   break;
        case NCrystalMaterial : typeStr = "NCrystal"; break;
        }
        jsComp["CompositionType"] = typeStr;
        jsComp["Geant4Material"] = G4MaterialName;
        jsComp["NCrystalMaterialName"] = NCrystalMaterialName;
    json["Composition"] = jsComp;

    json["RefIndex"] = RefIndex;
    json["AbsCoeff"] = AbsCoeff;
    json["RayleighMFP"] = RayleighMFP;
    json["RayleighWave"] = RayleighWave;
    json["CustomScatterMFP"] = CustomScatterMFP;

    json["ReemissionProb"] = ReemissionProb;
    json["IgnoreEnergyConservationInReemission"] = IgnoreEnergyConservationInReemission;

    json["Dielectric"] = Dielectric;
    {
        QJsonArray ar;
        ar << RefIndexComplex.real() << std::abs(RefIndexComplex.imag());
        json["RefIndexComplex"] = ar;
    }
    {
        QJsonArray ar;
        for (const auto & rec : RefIndexComplex_Wave)
        {
            QJsonArray el;
            el << rec.first << rec.second.real() << std::abs(rec.second.imag());
            ar.push_back(el);
        }
        json["RefIndexComplex_Wave"] = ar;
    }

    json["RefIndexImporter"] = RefIndexImporter;

    json["PhotonYield"] = PhotonYield;
    json["FanoS1"] = FanoS1;

    {
        QJsonArray ar;
        for (const auto & pair : PriScint_Decay)
        {
            QJsonArray el;
            el << pair.first << pair.second;
            ar.push_back(el);
        }
        json["PrimScintDecay"] = ar;
    }

    {
        QJsonArray ar;
        for (const auto & pair : PriScint_Raise)
        {
            QJsonArray el;
            el << pair.first << pair.second;
            ar.push_back(el);
        }
        json["PrimScintRaise"] = ar;
    }

    json["W"] = W;
    json["SecScint_YieldMode"] = SecScintYieldPerMillimeter ? "PerMillimeter" : "PerElectron";
    json["SecScint_PhYield"] = SecScintPhotonYield;
    json["SecScint_Tau"] = SecScintDecayTime;
    json["ElDriftVelo"] = ElDriftVelocity;
    json["ElDiffusionL"] = ElDiffusionL;
    json["ElDiffusionT"] = ElDiffusionT;

    json["Comments"] = Comments;

    {
        QJsonArray ar;
        jstools::writeDPairVectorToArray(RefIndex_Wave, ar);
        json["RefIndexWave"] = ar;
    }

    {
        QJsonArray ar;
        jstools::writeDPairVectorToArray(AbsCoeff_Wave, ar);
        json["BulkAbsorptionWave"] = ar;
    }

    {
        QJsonArray ar;
        jstools::writeDPairVectorToArray(ReemissionProb_Wave, ar);
        json["ReemissionProbabilityWave"] = ar;
    }

    {
        QJsonArray ar;
        jstools::writeDPairVectorToArray(PrimarySpectrum, ar);
        json["PrimScintSpectrum"] = ar;
    }

    {
        QJsonArray ar;
        jstools::writeDPairVectorToArray(SecondarySpectrum, ar);
        json["SecScintSpectrum"] = ar;
    }

    {
        QJsonArray ar;
        for (const QString & s : Tags) ar.append(s);
        json["Tags"] = ar;
    }
}

namespace
{
    QString checkMetalOpticalJson(const QJsonObject & json)
    {
        // Missing Dielectric retains the legacy default (true).
        if (!json.contains("Dielectric") || json.value("Dielectric").toBool()) return "";
        if (!json.value("Dielectric").isBool()) return "Dielectric must be a boolean";

        const QJsonArray scalar = json.value("RefIndexComplex").toArray();
        if (scalar.size() != 2 || !scalar[0].isDouble() || !scalar[1].isDouble())
            return "RefIndexComplex must contain exactly two numbers [n, k]";
        if (!AMaterial::isValidMetalIndex(scalar[0].toDouble(), scalar[1].toDouble()))
            return "RefIndexComplex requires finite n > 0 and finite extinction coefficient k";

        if (!json.contains("RefIndexComplex_Wave")) return ""; // optional table
        const QJsonValue value = json.value("RefIndexComplex_Wave");
        if (!value.isArray()) return "RefIndexComplex_Wave must be an array";
        std::vector<std::pair<double, std::complex<double>>> table;
        const QJsonArray rows = value.toArray();
        for (const QJsonValue & row : rows)
        {
            const QJsonArray ar = row.toArray();
            if (ar.size() != 3 || !ar[0].isDouble() || !ar[1].isDouble() || !ar[2].isDouble())
                return "RefIndexComplex_Wave records must contain exactly three numbers [wavelength, n, k]";
            table.push_back({ar[0].toDouble(), {ar[1].toDouble(), ar[2].toDouble()}});
        }
        return AMaterial::checkMetalIndexTable(table);
    }
}

bool AMaterial::readFromJson(const QJsonObject & json)
{
    const QString metalError = checkMetalOpticalJson(json);
    if (!metalError.isEmpty())
    {
        AErrorHub::addQError(json.value("*Name").toString() + ": " + metalError);
        return false;
    }

    clear();

    jstools::parseJson(json, "*Name", Name);

    QJsonObject jsComp;
    jstools::parseJson(json, "Composition", jsComp);
        Composition.readFromJson(jsComp);
        // Compatibility!
        bool oldGeant4Mat = false;
        if (jstools::parseJson(jsComp, "UseGeant4Material", oldGeant4Mat))
        {
            if (oldGeant4Mat) CompositionType = Geant4Material;
            else              CompositionType = Direct;
        }
        else
        {
            QString typeStr;
            jstools::parseJson(jsComp, "CompositionType", typeStr);
            if      (typeStr == "Direct")   CompositionType = Direct;
            else if (typeStr == "Geant4")   CompositionType = Geant4Material;
            else if (typeStr == "NCrystal") CompositionType = NCrystalMaterial;
            else
            {
                CompositionType = Direct;
                AErrorHub::addQError("Unknown CompositionType for material " + Name);
                qWarning() << "Unknown CompositionType for material " + Name + ", setting to Direct";
            }
        }
        jstools::parseJson(jsComp, "Geant4Material",    G4MaterialName);
        jstools::parseJson(jsComp, "NCrystalMaterialName", NCrystalMaterialName);

    jstools::parseJson(json, "RefIndex", RefIndex);
    jstools::parseJson(json, "AbsCoeff", AbsCoeff);
    jstools::parseJson(json, "RayleighMFP", RayleighMFP);
    jstools::parseJson(json, "RayleighWave", RayleighWave);
    jstools::parseJson(json, "CustomScatterMFP", CustomScatterMFP);
    jstools::parseJson(json, "ReemissionProb", ReemissionProb);
    jstools::parseJson(json, "IgnoreEnergyConservationInReemission", IgnoreEnergyConservationInReemission);

    for (const QString & key : {QString("PhotonYield"), QString("FanoS1")})
    {
        if (!json.contains(key)) continue; // retain defaults for older material files
        const QJsonValue value = json.value(key);
        if (!value.isDouble() || !std::isfinite(value.toDouble()) || value.toDouble() < 0)
        {
            AErrorHub::addQError(Name + ": " + key + " must be finite and non-negative");
            return false;
        }
    }
    jstools::parseJson(json, "PhotonYield", PhotonYield);
    jstools::parseJson(json, "FanoS1", FanoS1);

    jstools::parseJson(json, "RefIndexImporter", RefIndexImporter);

    jstools::parseJson(json, "Dielectric", Dielectric);
    {
        QJsonArray ar;
        jstools::parseJson(json, "RefIndexComplex", ar);
        if (ar.size() != 2) AErrorHub::addError("Bad size of complex refractive index record");
        else
        {
            const double real = ar[0].toDouble(-1e99);
            const double imag = ar[1].toDouble(-1e99);
            RefIndexComplex = {real, std::abs(imag)};
        }
    }
    {
        QJsonArray ar;
        jstools::parseJson(json, "RefIndexComplex_Wave", ar);
        for (int i = 0; i < ar.size(); i++)
        {
            QJsonArray el = ar[i].toArray();
            if (el.size() < 3)
            {
                AErrorHub::addError("Bad size for a record of complex N");
                continue;
            }
            const double wave = el[0].toDouble(-1e99);
            const double real = el[1].toDouble(-1e99);
            const double imag = el[2].toDouble(-1e99);
            if (Dielectric && (wave == -1e99 || real == -1e99 || imag == -1e99))
            {
                AErrorHub::addError("Convertion to double error for a record of complex N");
                continue;
            }
            RefIndexComplex_Wave.push_back( {wave, {real, std::abs(imag)}} );
        }
    }

    {
        PriScint_Decay.clear();
        QJsonArray ar = json["PrimScintDecay"].toArray();
        for (int i = 0; i < ar.size(); i++)
        {
            QJsonArray el = ar[i].toArray();
            if (el.size() == 2) PriScint_Decay.push_back( {el[0].toDouble(), el[1].toDouble()} );
            else
                qWarning() << "Bad size of decay time pair, skipping!";
        }
        if (PriScint_Decay.empty()) PriScint_Decay.push_back({0,1.0});
    }

    {
        PriScint_Raise.clear();
        QJsonArray ar = json["PrimScintRaise"].toArray();
        for (int i = 0; i < ar.size(); i++)
        {
            QJsonArray el = ar[i].toArray();
            if (el.size() == 2) PriScint_Raise.push_back( {el[0].toDouble(), el[1].toDouble()} );
            else
                qWarning() << "Bad size of raise time pair, skipping!";
        }
        if (PriScint_Raise.empty()) PriScint_Raise.push_back({0,1.0});
    }

    const bool legacy = !json.contains("SecScint_YieldMode");
    if (!legacy)
    {
        const QString mode = json.value("SecScint_YieldMode").toString();
        if (mode != "PerElectron" && mode != "PerMillimeter")
        {
            AErrorHub::addQError(Name + ": SecScint_YieldMode must be PerElectron or PerMillimeter");
            return false;
        }
        SecScintYieldPerMillimeter = (mode == "PerMillimeter");
    }

    // Missing values retain clear() defaults. Reject malformed values through the same bounds check.
    const auto readNumber = [&json](const QString & key, double & value)
    {
        if (json.contains(key)) value = json.value(key).toDouble(-1);
    };
    readNumber("W", W);
    readNumber("SecScint_PhYield", SecScintPhotonYield);
    readNumber("SecScint_Tau", SecScintDecayTime);
    readNumber("ElDriftVelo", ElDriftVelocity);
    readNumber("ElDiffusionL", ElDiffusionL);
    readNumber("ElDiffusionT", ElDiffusionT);
    const QString s2Error = checkSecondaryScintillation();
    if (!s2Error.isEmpty())
    {
        AErrorHub::addQError(s2Error);
        return false;
    }
    if (legacy && ElDriftVelocity == 0) ElDriftVelocity = DefaultDriftVelocity;

    jstools::parseJson(json, "Comments",         Comments);

    {
        QJsonArray ar = json["RefIndexWave"].toArray();
        jstools::readDPairVectorFromArray(ar, RefIndex_Wave);
    }

    {
        QJsonArray ar = json["BulkAbsorptionWave"].toArray();
        jstools::readDPairVectorFromArray(ar, AbsCoeff_Wave);
    }

    {
        QJsonArray ar = json["ReemissionProbabilityWave"].toArray();
        jstools::readDPairVectorFromArray(ar, ReemissionProb_Wave);
    }

    {
        QJsonArray ar = json["PrimScintSpectrum"].toArray();
        jstools::readDPairVectorFromArray(ar, PrimarySpectrum);
    }

    {
        QJsonArray ar = json["SecScintSpectrum"].toArray();
        jstools::readDPairVectorFromArray(ar, SecondarySpectrum);
    }

    QJsonArray ar = json["Tags"].toArray();
    for (int i = 0; i < ar.size(); i++) Tags.push_back(ar[i].toString());

    return true;
}

QString AMaterial::checkSecondaryScintillation() const
{
    const auto invalid = [](double value) { return !std::isfinite(value) || value < 0; };
    QString field;
    if      (invalid(W))                   field = "W";
    else if (invalid(ElDriftVelocity))     field = "ElDriftVelo";
    else if (invalid(ElDiffusionL))        field = "ElDiffusionL";
    else if (invalid(ElDiffusionT))        field = "ElDiffusionT";
    else if (invalid(SecScintPhotonYield)) field = "SecScint_PhYield";
    else if (invalid(SecScintDecayTime))   field = "SecScint_Tau";
    else return {};
    return Name + ": " + field + " must be finite and non-negative";
}

QString AMaterial::checkMaterial() const
{
    if (Name.isEmpty()) return "Empty material name!";
    const QString s2Error = checkSecondaryScintillation();
    if (!s2Error.isEmpty()) return s2Error;
    if (!std::isfinite(PhotonYield) || PhotonYield < 0) return Name + ": PhotonYield must be finite and non-negative";
    if (!std::isfinite(FanoS1) || FanoS1 < 0) return Name + ": FanoS1 must be finite and non-negative";

    if (!Dielectric)
    {
        if (!isValidMetalIndex(RefIndexComplex.real(), RefIndexComplex.imag()))
            return Name + ": Metal refractive index requires finite n > 0 and finite extinction coefficient k";
        const QString err = checkMetalIndexTable(RefIndexComplex_Wave);
        if (!err.isEmpty()) return Name + ": " + err;
    }

    if (CompositionType == Geant4Material)
    {
        if (G4MaterialName.isEmpty()) return Name + ": Geant4 material name is empty";
    }
    else if (CompositionType == NCrystalMaterial)
    {
        if (NCrystalMaterialName.isEmpty()) return Name + ": NCrystal material name is empty";
    }
    else
    {
        if (!Composition.ErrorString.isEmpty()) return Name + ": " + Composition.ErrorString;
        if (Composition.Density <= 0) return Name + ": Non-positive density";
        if (Composition.Temperature <= 0) return Name + ": Non-positive temperature";
    }

    return "";
}

void AMaterial::importComposition(TGeoMaterial * mat)
{
    bool ok = Composition.importComposition(mat);
    if (!ok)
    {
        // !!!*** error handling
        Composition.makeItVacuum();
    }
}
