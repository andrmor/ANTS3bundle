#include "asensormodel.h"
#include "aphotonsimhub.h"
#include "arandomhub.h"
#include "ajsontools.h"
#include "aerrorhub.h"

#include <tuple>
#include <algorithm>
#include <cmath>
#include <complex>
#include <limits>
#include <cstdint>

#include "TMath.h"

void ASensorModel::clear()
{
    Name = "_Undefined_";

    SiPM = false;
    PixelsX = 50;
    PixelsY = 50;
    PixelSizeX = 3.0;
    PixelSizeY = 3.0;
    PixelSpacingX = 0;
    PixelSpacingY = 0;

    PDE_model = 0;
    PDE_effective = 1.0;
    PDE_spectral.clear();
    PDEbinned.clear();
    _InterfaceAwarePDE.clear();
    _MaxQE_effective = _MaxQE_withSpectral = 1.0;

    AngularFactors.clear();
    AngularBinned.clear();
    Angular_Wavelength = 600.0;

    AreaFactors.clear();
    StepX = 1.0;
    StepY = 1.0;

    DarkCountRate = 0;
    IntegrationTime = 1e-6;
    PromptCrosstalkModel = ECrosstalk::None;
    LinearProbability = BorelProbability = FourNeighboursProbability = 0;
    CustomMultiplicity.clear();
    _CrosstalkCDF.clear();
    ElectronicNoiseSigma = 0;
    //ElectronicGainFactor = 1.0;

    PhElToSignalModel = Constant;
    AverageSignalPerPhEl = 1.0;
    NormalSigma = 0;
    GammaShape = 2.0;
    SinglePhElPHS.clear();
    _PHS.clear();
    _AverageDarkCounts = 0;
    _MeanDarkAttemptsPerPixel = 0;
    _PixelDarkFiringProbability = 0;
}

void ASensorModel::writeToJson(QJsonObject & json) const
{
    json["Name"] = Name;

    {
        QJsonObject js;
            js["isSiPM"]        = SiPM;
            js["PixelsX"]       = PixelsX;
            js["PixelsY"]       = PixelsY;
            js["PixelSizeX"]    = PixelSizeX;
            js["PixelSizeY"]    = PixelSizeY;
            js["PixelSpacingX"] = PixelSpacingX;
            js["PixelSpacingY"] = PixelSpacingY;
        json["SiPM"] = js;
    }

    {
        QJsonObject js;
            js["PDE_model"] = PDE_model;
            js["Effective"] = PDE_effective;
            QJsonArray ar;
                jstools::writeDPairVectorToArray(PDE_spectral, ar);
            js["Spectral"] = ar;
        json["PDE"] = js;
    }

    {
        QJsonObject js;
            QJsonArray ar;
                jstools::writeDPairVectorToArray(AngularFactors, ar);
            js["Data"] = ar;
            js["Angular_Wavelength"] = Angular_Wavelength;
        json["AngularResponse"] = js;
    }

    {
        QJsonObject js;
            js["StepX"] = StepX;
            js["StepY"] = StepY;
            QJsonArray ar;
                jstools::writeDVectorOfVectorsToArray(AreaFactors, ar);
            js["Data"] = ar;
        json["AreaResponse"] = js;
    }

    json["DarkCountRate"] = DarkCountRate;
    json["IntegrationTime"] = IntegrationTime;

    {
        QJsonObject js;
            switch (PromptCrosstalkModel)
            {
            case ECrosstalk::None:           js["Model"] = "None"; break;
            case ECrosstalk::Linear:         js["Model"] = "Linear"; break;
            case ECrosstalk::Borel:          js["Model"] = "Borel"; break;
            case ECrosstalk::FourNeighbours: js["Model"] = "FourNeighbours"; break;
            case ECrosstalk::Custom:         js["Model"] = "Custom"; break;
            }
            js["LinearProbability"] = LinearProbability;
            js["BorelProbability"] = BorelProbability;
            js["FourNeighboursProbability"] = FourNeighboursProbability;
            QJsonArray ar;
                jstools::writeDPairVectorToArray(CustomMultiplicity, ar);
            js["CustomMultiplicity"] = ar;
        json["PromptCrosstalk"] = js;
    }

    json["PreampSigma"] = ElectronicNoiseSigma;

    {
        QJsonObject js;
            //js["ElectronicGainFactor"] = ElectronicGainFactor;
            QString str;
                switch (PhElToSignalModel)
                {
                default       : qWarning() << "Not implemented json write for selected PhElToSignal model"; // fall-through!
                case Constant : str = "Constant"; break;
                case Normal   : str = "Normal";   break;
                case Gamma    : str = "Gamma";    break;
                case Custom   : str = "Custom";   break;
                }
            js["Model"] = str;
            js["AverageSignalPerPhEl"] = AverageSignalPerPhEl;
            js["NormalSigma"] = NormalSigma;
            js["GammaShape"] = GammaShape;
            QJsonArray ar;
                jstools::writeDPairVectorToArray(SinglePhElPHS, ar);
            js["SinglePhElPHS"] = ar;
        json["PhElToSignals"] = js;
    }
}

// Do not allow the generic numeric readers to turn non-numeric entries into zero.
static bool isNumericSensorTable(const QJsonArray & table, int columns = -1)
{
    for (const QJsonValue row : table)
    {
        if (!row.isArray()) return false;
        const QJsonArray values = row.toArray();
        if (columns >= 0 && values.size() != columns) return false;
        for (const QJsonValue value : values)
            if (!value.isDouble() || !std::isfinite(value.toDouble())) return false;
    }
    return true;
}

QString ASensorModel::readFromJson(const QJsonObject & json)
{
    clear();

    if (!json.contains("Name") || !json.contains("SiPM")) return "Bad json for a sensor model"; // simple check of format

    jstools::parseJson(json, "Name", Name);

    {
        if (!json["SiPM"].isObject()) return "Sensor model " + Name + " : SiPM must be an object";
        QJsonObject js = json["SiPM"].toObject();
            if (js.contains("isSiPM") && !js["isSiPM"].isBool()) return "Sensor model " + Name + " : isSiPM must be boolean";
            for (const QString & key : {QString("PixelsX"), QString("PixelsY")})
                if (js.contains(key) && (!js[key].isDouble() || js[key].toDouble() != double(js[key].toInt())))
                    return "Sensor model " + Name + " : " + key + " must be a representable integer";
            for (const QString & key : {QString("PixelSizeX"), QString("PixelSizeY"), QString("PixelSpacingX"), QString("PixelSpacingY")})
                if (js.contains(key) && !js[key].isDouble()) return "Sensor model " + Name + " : " + key + " must be numeric";
            jstools::parseJson(js, "isSiPM",        SiPM);
            jstools::parseJson(js, "PixelsX",       PixelsX);
            jstools::parseJson(js, "PixelsY",       PixelsY);
            jstools::parseJson(js, "PixelSizeX",    PixelSizeX);
            jstools::parseJson(js, "PixelSizeY",    PixelSizeY);
            jstools::parseJson(js, "PixelSpacingX", PixelSpacingX);
            jstools::parseJson(js, "PixelSpacingY", PixelSpacingY);
    }

    QString errStub = "Sensor model " + Name + " : ";

    {
        QJsonObject js = json["PDE"].toObject();
            if (json.contains("PDE") && !json["PDE"].isObject()) return errStub + "PDE must be an object";
            if (js.contains("PDE_model")) PDE_model = js["PDE_model"].toInt(-1);
            if (PDE_model != 0 && PDE_model != 1) return errStub + "Unknown PDE model";
            if (js.contains("Effective") && !js["Effective"].isDouble()) return errStub + "Effective PDE must be numeric";
            jstools::parseJson(js, "Effective", PDE_effective);
            const QString pdeError = checkEffectivePDE(PDE_effective);
            if (!pdeError.isEmpty()) return errStub + pdeError;
            if (js.contains("Spectral") && !js["Spectral"].isArray()) return errStub + "Spectral PDE must be an array";
            QJsonArray ar;
            jstools::parseJson(js, "Spectral", ar);
            bool ok = isNumericSensorTable(ar, 2) && jstools::readDPairVectorFromArray(ar, PDE_spectral);
            if (!ok) return errStub + "Failed to read the array with PDE data for a sensor model";
            // Physical spectral validation needs the loaded wavelength-resolution mode.
            // ASensorHub::validateConfiguration() checks it after configuration loading.
    }

    {
        QJsonObject js = json["AngularResponse"].toObject();
            if (json.contains("AngularResponse") && !json["AngularResponse"].isObject()) return errStub + "AngularResponse must be an object";
            if (js.contains("Data") && !js["Data"].isArray()) return errStub + "Angular response must be an array";
            QJsonArray ar;
            jstools::parseJson(js, "Data", ar);
            bool ok = isNumericSensorTable(ar, 2) && jstools::readDPairVectorFromArray(ar, AngularFactors);
            if (!ok) return errStub + "Failed to read the array with angular response";
            QString err = checkAngularFactors();
            if (!err.isEmpty()) return errStub + err;

            jstools::parseJson(js, "Angular_Wavelength", Angular_Wavelength);
    }

    {
        QJsonObject js = json["AreaResponse"].toObject();
            if (json.contains("AreaResponse") && !json["AreaResponse"].isObject()) return errStub + "AreaResponse must be an object";
            if ((js.contains("StepX") && !js["StepX"].isDouble()) ||
                (js.contains("StepY") && !js["StepY"].isDouble())) return errStub + "Area response steps must be numeric";
            jstools::parseJson(js, "StepX", StepX);
            jstools::parseJson(js, "StepY", StepY);
            if (js.contains("Data") && !js["Data"].isArray()) return errStub + "Area response must be an array";
            QJsonArray ar;
            jstools::parseJson(js, "Data", ar);
            bool ok = isNumericSensorTable(ar) && jstools::readDVectorOfVectorsFromArray(ar, AreaFactors);
            if (!ok) return errStub + "Failed to read the file with area response factors";
            QString err = checkAreaFactors();
            if (!err.isEmpty()) return errStub + err;
    }

    for (const QString & key : {QString("DarkCountRate"), QString("IntegrationTime"), QString("PreampSigma")})
        if (json.contains(key) && !json[key].isDouble()) return errStub + key + " must be numeric";
    jstools::parseJson(json, "DarkCountRate", DarkCountRate);
    jstools::parseJson(json, "IntegrationTime", IntegrationTime);

    // Legacy configurations have no section; clear() has already selected None.
    if (json.contains("PromptCrosstalk"))
    {
        if (!json["PromptCrosstalk"].isObject()) return errStub + "PromptCrosstalk must be an object";
        const QJsonObject js = json["PromptCrosstalk"].toObject();
        const QString mode = js.value("Model").toString();
        if (mode == "None") PromptCrosstalkModel = ECrosstalk::None;
        else if (mode == "Linear") PromptCrosstalkModel = ECrosstalk::Linear;
        else if (mode == "Borel") PromptCrosstalkModel = ECrosstalk::Borel;
        else if (mode == "FourNeighbours") PromptCrosstalkModel = ECrosstalk::FourNeighbours;
        else if (mode == "Custom") PromptCrosstalkModel = ECrosstalk::Custom;
        else return errStub + "Unknown or missing PromptCrosstalk model";

        const auto readProbability = [&](const QString & key, double & value, ECrosstalk model) -> QString
        {
            const bool active = SiPM && PromptCrosstalkModel == model;
            if (!js.contains(key)) return active ? errStub + "Missing PromptCrosstalk " + key : QString();
            if (!js[key].isDouble() || !std::isfinite(js[key].toDouble()))
            {
                const QString msg = errStub + "PromptCrosstalk " + key + " must be finite and numeric";
                if (active) return msg;
                AErrorHub::addQWarning(msg + "; inactive value reset to zero.");
                return "";
            }
            value = js[key].toDouble();
            const QString err = checkCrosstalkProbability(model, value);
            if (err.isEmpty()) return "";
            if (active) return errStub + err;
            AErrorHub::addQWarning(errStub + err + "; inactive value retained.");
            return "";
        };
        QString err = readProbability("LinearProbability", LinearProbability, ECrosstalk::Linear);
        if (err.isEmpty()) err = readProbability("BorelProbability", BorelProbability, ECrosstalk::Borel);
        if (err.isEmpty()) err = readProbability("FourNeighboursProbability", FourNeighboursProbability, ECrosstalk::FourNeighbours);
        if (!err.isEmpty()) return err;

        const bool activeCustom = SiPM && PromptCrosstalkModel == ECrosstalk::Custom;
        if (js.contains("CustomMultiplicity"))
        {
            const QJsonArray ar = js["CustomMultiplicity"].toArray();
            if (!js["CustomMultiplicity"].isArray() || !isNumericSensorTable(ar, 2) ||
                !jstools::readDPairVectorFromArray(ar, CustomMultiplicity))
            {
                const QString msg = errStub + "PromptCrosstalk CustomMultiplicity must contain numeric pairs";
                if (activeCustom) return msg;
                CustomMultiplicity.clear();
                AErrorHub::addQWarning(msg + "; inactive array cleared.");
            }
        }
        err = checkCustomMultiplicity(false);
        if (!err.isEmpty())
        {
            if (activeCustom) return errStub + err;
            AErrorHub::addQWarning(errStub + err + "; inactive data retained.");
        }
        if (activeCustom && CustomMultiplicity.empty())
            AErrorHub::addQWarning(errStub + "Custom crosstalk distribution is empty; provide data before sensor-signal simulation.");
    }

    jstools::parseJson(json, "PreampSigma", ElectronicNoiseSigma);

    {
        QJsonObject js = json["PhElToSignals"].toObject();
            QString str;
            jstools::parseJson(js, "Model", str);
            if      (str == "Constant") PhElToSignalModel = Constant;
            else if (str == "Normal")   PhElToSignalModel = Normal;
            else if (str == "Gamma")    PhElToSignalModel = Gamma;
            else if (str == "Custom")   PhElToSignalModel = Custom;
            else return errStub + "Unknown model of PhEl to signal convertion: " + str;
            for (const QString & key : {QString("AverageSignalPerPhEl"), QString("NormalSigma"), QString("GammaShape")})
                if (js.contains(key) && !js[key].isDouble()) return errStub + key + " must be numeric";
            jstools::parseJson(js, "AverageSignalPerPhEl", AverageSignalPerPhEl);
            jstools::parseJson(js, "NormalSigma", NormalSigma);
            jstools::parseJson(js, "GammaShape", GammaShape);
            if (js.contains("SinglePhElPHS") && !js["SinglePhElPHS"].isArray())
                return errStub + "SinglePhElPHS must be an array";
            QJsonArray ar;
            jstools::parseJson(js, "SinglePhElPHS", ar);
            bool ok = isNumericSensorTable(ar, 2) && jstools::readDPairVectorFromArray(ar, SinglePhElPHS);
            if (!ok) return errStub + "Failed to read the array with SinglePhElPHS";
            // Physical consistency is checked when the selected model is used.
    }

    return "";
}

QString ASensorModel::checkEffectivePDE(double pde)
{
    if (!std::isfinite(pde) || pde < 0.0 || pde > 1.0)
        return "PDE must be finite and in the range from 0 to 1";
    return "";
}

QString ASensorModel::checkPDE_spectral() const
{
    if (PDE_spectral.empty()) return "";

    if (PDE_spectral.size() < 2) return "Data should contain at least two wavelengths";

    double prevWave = -1e10;
    for (const auto & p : PDE_spectral)
    {
        const double & wave = p.first;
        const double & pde  = p.second;
        if (!std::isfinite(wave) || wave <= 0.0) return "Wavelengths must be finite and positive";
        if (wave <= prevWave) return "Wavelengths should be provided as increasing numbers";
        prevWave = wave;
        const QString err = checkEffectivePDE(pde);
        if (!err.isEmpty()) return err;
    }
    return "";
}

QString ASensorModel::checkAngularFactors() const
{
    if (AngularFactors.empty()) return "";

    if (AngularFactors.size() < 2) return "Data should contain at least two angles: 0 and 90 degrees";
    if (AngularFactors.front().first != 0.0) return "Data should start from 0 degrees";
    if (AngularFactors.back().first != 90.0) return "Data should end with 90 degrees";

    double prevAngle = -1e10;
    for (const auto & p : AngularFactors)
    {
        const double & angle  = p.first;
        const double & factor = p.second;
        if (!std::isfinite(angle) || angle <= prevAngle) return "Angles should be provided as increasing numbers";
        prevAngle = angle;
        if (!std::isfinite(factor) || factor < 0) return "Angular factors must be finite and nonnegative";
    }
    return "";
}

QString ASensorModel::checkAreaFactors() const
{
    if (!std::isfinite(StepX) || !std::isfinite(StepY)) return "Area response steps must be finite";
    if (AreaFactors.empty()) return "";

    if (AreaFactors.size() < 2) return "Data should be at least a 2x2 matrix";
    const size_t numX = AreaFactors.front().size();
    if (numX < 2) return "Data should be at least a 2x2 matrix";

    for (const auto & vec : AreaFactors)
    {
        if (vec.size() != numX) return "Wrong size of a row of the matrix";
        for (const double & val : vec)
            if (!std::isfinite(val) || val < 0) return "Area factors must be finite and nonnegative";
    }

    if (!std::isfinite(StepX) || StepX <= 0.0) return "StepX should be a positive number";
    if (!std::isfinite(StepY) || StepY <= 0.0) return "StepY should be a positive number";

    return "";
}

QString ASensorModel::checkSiPMGeometry() const
{
    if (PixelsX <= 0 || PixelsY <= 0) return "SiPM pixel counts must be positive";
    if (PixelsX > std::numeric_limits<int>::max() / PixelsY)
        return "Total SiPM pixel count exceeds the supported integer indexing range";
    if (!std::isfinite(PixelSizeX) || !std::isfinite(PixelSizeY) || PixelSizeX <= 0 || PixelSizeY <= 0)
        return "SiPM active pixel dimensions must be finite and positive";
    if (!std::isfinite(PixelSpacingX) || !std::isfinite(PixelSpacingY) || PixelSpacingX < 0 || PixelSpacingY < 0)
        return "SiPM pixel spacing must be finite and nonnegative";
    const double pitchX = PixelSizeX + PixelSpacingX;
    const double pitchY = PixelSizeY + PixelSpacingY;
    const double fullX = PixelSizeX * PixelsX + PixelSpacingX * (PixelsX - 1);
    const double fullY = PixelSizeY * PixelsY + PixelSpacingY * (PixelsY - 1);
    if (!std::isfinite(pitchX) || !std::isfinite(pitchY) || !std::isfinite(fullX) || !std::isfinite(fullY)
        || 0.5 * fullX <= 0 || 0.5 * fullY <= 0)
        return "SiPM pitch or sensitive matrix dimensions are outside the representable range";
    return "";
}

QString ASensorModel::updatePixelGeometry()
{
    const QString err = checkSiPMGeometry();
    if (!err.isEmpty()) return err;
    _PixelPitchX = PixelSizeX + PixelSpacingX;
    _PixelPitchY = PixelSizeY + PixelSpacingY;
    _HalfSensitiveSizeX = 0.5 * (PixelSizeX * PixelsX + PixelSpacingX * (PixelsX - 1));
    _HalfSensitiveSizeY = 0.5 * (PixelSizeY * PixelsY + PixelSpacingY * (PixelsY - 1));
    return "";
}

QString ASensorModel::checkDarkCountParameters() const
{
    if (!std::isfinite(DarkCountRate) || DarkCountRate < 0) return "Dark count rate must be finite and nonnegative";
    if (!std::isfinite(IntegrationTime) || IntegrationTime < 0) return "Integration time must be finite and nonnegative";
    if (!std::isfinite(DarkCountRate * IntegrationTime)) return "Mean number of dark counts is outside the representable range";
    return "";
}

QString ASensorModel::checkCustomPHS(bool requireData) const
{
    if (SinglePhElPHS.empty() && !requireData) return "";
    if (const char * err = APiecewiseLinearSampler::validate(SinglePhElPHS))
        return QString("Custom pulse height distribution: ") + QString::fromLatin1(err);
    return "";
}

QString ASensorModel::checkCrosstalkProbability(ECrosstalk model, double probability)
{
    const bool nonnegative = std::isfinite(probability) && probability >= 0;
    switch (model)
    {
    case ECrosstalk::Linear:
        if (!nonnegative || probability >= 1) return "Linear crosstalk probability must be in [0, 1)";
        break;
    case ECrosstalk::Borel:
        if (!nonnegative || probability >= -std::expm1(-1.0) || -std::log1p(-probability) >= 1)
            return "Borel crosstalk probability must be non-negative and less than 0.6321205588... (1-exp(-1)).";
        break;
    case ECrosstalk::FourNeighbours:
        if (!nonnegative || probability > 1) return "Four-neighbour crosstalk probability must be in [0, 1]";
        break;
    default: break;
    }
    return "";
}

QString ASensorModel::checkCustomMultiplicity(bool requireData) const
{
    if (CustomMultiplicity.empty()) return requireData ? "Custom crosstalk distribution is empty" : "";
    double previous = 0, total = 0;
    for (const auto & entry : CustomMultiplicity)
    {
        const double k = entry.first, weight = entry.second;
        if (!std::isfinite(k) || k < 1 || k > std::numeric_limits<int>::max() || std::floor(k) != k || k <= previous)
            return "Custom crosstalk multiplicities must be strictly increasing positive integers in the supported int range";
        if (!std::isfinite(weight) || weight < 0) return "Custom crosstalk weights must be finite and nonnegative";
        previous = k;
        total += weight;
    }
    if (!std::isfinite(total) || total <= 0) return "Custom crosstalk weights must have a finite positive sum";
    return "";
}

QString ASensorModel::checkPromptCrosstalk() const
{
    if (!SiPM) return "";
    switch (PromptCrosstalkModel)
    {
    case ECrosstalk::None: return "";
    case ECrosstalk::Linear: return checkCrosstalkProbability(PromptCrosstalkModel, LinearProbability);
    case ECrosstalk::Borel: return checkCrosstalkProbability(PromptCrosstalkModel, BorelProbability);
    case ECrosstalk::FourNeighbours: return checkCrosstalkProbability(PromptCrosstalkModel, FourNeighboursProbability);
    case ECrosstalk::Custom: return checkCustomMultiplicity();
    }
    return "Unknown prompt crosstalk model";
}

QString ASensorModel::updatePromptCrosstalkRuntimeProperties()
{
    _CrosstalkCDF.clear();
    const QString err = checkPromptCrosstalk();
    if (!err.isEmpty()) return err;
    if (SiPM && PromptCrosstalkModel == ECrosstalk::Custom)
    {
        for (const auto & entry : CustomMultiplicity)
            if (entry.second > 0) _CrosstalkCDF.emplace_back(static_cast<int>(entry.first), entry.second);
        // Accumulate small weights first so rare tails are not lost when added
        // to the much more probable single-avalanche outcome.
        std::sort(_CrosstalkCDF.begin(), _CrosstalkCDF.end(),
                  [](const auto & a, const auto & b) {return a.second < b.second;});
        const double scale = _CrosstalkCDF.back().second;
        double total = 0;
        for (auto & entry : _CrosstalkCDF)
        {
            total += entry.second / scale;
            entry.second = total;
        }
    }
    return "";
}

bool ASensorModel::applyStatisticalCrosstalk(double & hits) const
{
    if (!SiPM || hits == 0 || PromptCrosstalkModel == ECrosstalk::None ||
        PromptCrosstalkModel == ECrosstalk::FourNeighbours ||
        (PromptCrosstalkModel == ECrosstalk::Linear && LinearProbability == 0) ||
        (PromptCrosstalkModel == ECrosstalk::Borel && BorelProbability == 0)) return true;
    if (PromptCrosstalkModel == ECrosstalk::Custom && _CrosstalkCDF.size() == 1 && _CrosstalkCDF.front().first == 1)
        return true;

    constexpr int maxCount = std::numeric_limits<int>::max();
    if (!(hits >= 0 && hits <= maxCount))
    {
        AErrorHub::addError("Primary avalanche count is outside the supported range. Check the sensor and simulation settings.");
        return false;
    }
    const int initial = static_cast<int>(hits);
    int total = initial;
    ARandomHub & random = ARandomHub::getInstance();
    switch (PromptCrosstalkModel)
    {
    case ECrosstalk::Linear:
        {
            // Negative binomial (Gamma-Poisson mixture).
            const double mean = random.gamma(initial, LinearProbability / (1 - LinearProbability));
            int extra;
            const char * error = random.trySamplePoissonMultiplicity(mean, maxCount - total, extra);
            if (error)
            {
                if (!std::isfinite(mean) || mean < 0)
                    AErrorHub::addError("Prompt crosstalk could not generate a valid avalanche count. Check the crosstalk settings.");
                else
                    AErrorHub::addError("Prompt crosstalk generated too many avalanches. Check the crosstalk settings.");
                return false;
            }
            total += extra;
            break;
        }
    case ECrosstalk::Borel:
        {
            const double b = -std::log1p(-BorelProbability);
            int generation = initial;
            while (generation != 0)
            {
                const char * error = random.trySamplePoissonMultiplicity(b * generation, maxCount - total, generation);
                if (error)
                {
                    AErrorHub::addError("Prompt crosstalk generated too many avalanches. Check the crosstalk settings.");
                    return false;
                }
                total += generation;
            }
            break;
        }
    case ECrosstalk::Custom:
        {
            // Each primary and each sampled multiplicity fits in int, so their
            // sum/product fits in int64_t. Check the supported count only once.
            std::int64_t count = 0;
            if (_CrosstalkCDF.size() == 1)
                count = std::int64_t(initial) * _CrosstalkCDF.front().first;
            else
            {
                for (int i = 0; i < initial; ++i)
                {
                    const double target = random.uniformPrecise() * _CrosstalkCDF.back().second;
                    const auto it = std::upper_bound(_CrosstalkCDF.begin(), _CrosstalkCDF.end(), target,
                        [](double value, const auto & entry) {return value < entry.second;});
                    count += (it == _CrosstalkCDF.end() ? _CrosstalkCDF.back().first : it->first);
                }
            }
            if (count > maxCount)
            {
                AErrorHub::addError("Prompt crosstalk generated too many avalanches. Check the crosstalk settings.");
                return false;
            }
            total = static_cast<int>(count);
            break;
        }
    default: break;
    }
    hits = total;
    return true;
}

QString ASensorModel::checkPhElToSignals() const
{
    if (!std::isfinite(ElectronicNoiseSigma) || ElectronicNoiseSigma < 0) return "Electronic noise sigma must be finite and nonnegative";
    if (PhElToSignalModel != Custom && !std::isfinite(AverageSignalPerPhEl)) return "Average signal per hit must be finite";
    if (PhElToSignalModel == Normal && (!std::isfinite(NormalSigma) || NormalSigma < 0)) return "Normal single-hit sigma must be finite and nonnegative";
    if (PhElToSignalModel == Gamma)
    {
        if (!std::isfinite(GammaShape) || GammaShape <= 0) return "Gamma shape must be finite and positive";
        const double scale = AverageSignalPerPhEl / GammaShape;
        if (AverageSignalPerPhEl <= 0 || !std::isfinite(scale) || scale <= 0)
            return "Gamma single-hit mean and scale must be finite and positive";
    }
    return PhElToSignalModel == Custom ? checkCustomPHS(true) : QString();
}

QString ASensorModel::updateSignalConversionRuntimeProperties()
{
    _PHS.clear();
    const QString err = checkPhElToSignals();
    if (!err.isEmpty()) return err;
    if (PhElToSignalModel == Custom)
        if (const char * samplerError = _PHS.configure(SinglePhElPHS))
            return QString("Custom pulse height distribution: ") + QString::fromLatin1(samplerError);
    return "";
}

bool ASensorModel::getPixelHit(double x, double y, size_t & binX, size_t & binY) const
{
    if (SiPM)
    {
        //qDebug() << "Checking hit for local x,y:" << x << y << ", showing nothing if there were no pixel hit";
        if (x <= - _HalfSensitiveSizeX || x >= _HalfSensitiveSizeX) return false;
        if (y <= - _HalfSensitiveSizeY || y >= _HalfSensitiveSizeY) return false;

        x += _HalfSensitiveSizeX;  // [0, FullSizeX]
        y += _HalfSensitiveSizeY;  // [0, FullSizeY]
        //qDebug() << "  shifted x,y:" << x << y;

        if (std::fmod(x, _PixelPitchX) >= PixelSizeX) return false;
        if (std::fmod(y, _PixelPitchY) >= PixelSizeY) return false;

        binX = x / _PixelPitchX;
        binY = y / _PixelPitchY;
        // Guard rounding at the upper boundary before indexing the occupancy array.
        return binX < static_cast<size_t>(PixelsX) && binY < static_cast<size_t>(PixelsY);
    }
    else return false;
}

namespace
{
    const AInterfaceAwareRuntimeProps & responseForMaterial(
        const std::vector<std::pair<int, AInterfaceAwareRuntimeProps>> & records, int iSensorMat)
    {
        for (const auto & record : records)
            if (record.first == iSensorMat) return record.second;

        // The assigned materials are checked and prepared before tracing.
        qCritical() << "_InterfaceAware PDE data for sensor material " << iSensorMat << "not found!";
        exit(666);
    }

    double selectPDE(double effective, const std::vector<double> & binned, int iWave)
    {
        return (iWave == -1 || binned.empty()) ? effective : binned[iWave];
    }
}

double ASensorModel::getPDE(int iWave, int iSensorMat) const
{
    if (PDE_model == 0) return selectPDE(PDE_effective, PDEbinned, iWave);
    const auto & props = responseForMaterial(_InterfaceAwarePDE, iSensorMat);
    return selectPDE(props.EffectivePDE, props.PDEbinned, iWave);
}

double ASensorModel::getAngularFactor(double angle, int iSensorMat) const
{
    const auto & binned = (PDE_model == 0 ? AngularBinned :
                           responseForMaterial(_InterfaceAwarePDE, iSensorMat).AngularBinned);
    if (binned.empty()) return 1.0;
    const double absAngle = std::abs(angle);
    if (!std::isfinite(absAngle) || absAngle > 180.0) return 0;
    const size_t bin = absAngle * (binned.size() - 1) / 90.0;
    return bin < binned.size() ? binned[bin] : 0.0;
}

double ASensorModel::getAreaFactor(double x, double y) const
{
    if (AreaFactors.empty()) return 1.0;

    const size_t numX = AreaFactors.front().size();
    const size_t numY = AreaFactors.size();

    const int xBin = std::floor( (x + 0.5*numX*StepX) / StepX );
    //qDebug() << x << xBin << StepX;
    if (xBin < 0 || xBin >= numX) return 0;

    int yBin = std::floor( (y + 0.5*numY*StepY) / StepY );
    if (yBin < 0 || yBin >= numY) return 0;
    yBin = numY-1 - yBin; // inverting Y as the matrix holds "top" Y row in the index 0
    return AreaFactors[yBin][xBin];
}

double ASensorModel::getMaxQE(bool bWaveRes) const
{
    // The same prepared bounds are used for validation and preliminary rejection.
    return bWaveRes ? _MaxQE_withSpectral : _MaxQE_effective;
}

#include "amaterialhub.h"

namespace
{
    // Both models interpolate the angular response in its final angle coordinates.
    QString binAngularResponse(const std::vector<std::pair<double,double>> & points, int numBins, std::vector<double> & binned)
    {
        binned.clear();
        if (points.empty()) return "";
        binned.resize(numBins);
        for (int i = 0; i < numBins; ++i)
        {
            const double factor = AWaveResSettings::getInterpolatedValue(90.0 * i / (numBins - 1), points);
            if (!std::isfinite(factor) || factor < 0.0) return "Invalid interpolated angular response";
            binned[i] = factor;
        }
        return "";
    }

    double maxFactor(const std::vector<double> & factors)
    {
        return factors.empty() ? 1.0 : *std::max_element(factors.begin(), factors.end());
    }

    bool validIndex(const std::complex<double> & index)
    {
        return AMaterial::isValidMetalIndex(index.real(), index.imag());
    }

    std::complex<double> sensorIndex(const AMaterial & mat, int iWave)
    {
        if (mat.Dielectric) return {mat.getRefractiveIndex(iWave), 0.0};
        return mat.getComplexRefractiveIndex(iWave);
    }

    // Interpolate the original material table, not a simulation wavelength bin.
    // The endpoint convention is the same as for binned material optical data.
    template<typename T>
    QString interpolateReferenceIndex(const std::vector<std::pair<double,T>> & table,
                                      double wavelength, std::complex<double> & index)
    {
        if (!std::isfinite(wavelength) || wavelength <= 0.0)
            return "Angular measurement wavelength must be finite and positive";
        double previous = 0.0;
        for (const auto & point : table)
        {
            if (!std::isfinite(point.first) || point.first <= previous || !validIndex(point.second))
                return "Invalid material refractive-index table for angular response correction";
            previous = point.first;
        }
        auto upper = std::lower_bound(table.begin(), table.end(), wavelength,
                                     [](const auto & point, double wave) {return point.first < wave;});
        if (upper == table.begin()) index = upper->second;
        else if (upper == table.end()) index = table.back().second;
        else
        {
            const auto & lower = *(upper - 1);
            const double fraction = (wavelength - lower.first) / (upper->first - lower.first);
            index = (1.0 - fraction) * lower.second + fraction * upper->second;
        }
        return "";
    }

    QString angularReferenceIndex(const AMaterial & mat, bool waveResolved, double wavelength, std::complex<double> & index)
    {
        index = sensorIndex(mat, -1);
        if (!waveResolved) return "";
        if (mat.Dielectric && !mat.RefIndex_Wave.empty())
            return interpolateReferenceIndex(mat.RefIndex_Wave, wavelength, index);
        if (!mat.Dielectric && !mat.RefIndexComplex_Wave.empty())
            return interpolateReferenceIndex(mat.RefIndexComplex_Wave, wavelength, index);
        return "";
    }

    // The existing unpolarized complex-index Fresnel formula also covers real
    // positive indices (lossless dielectric limit). No ray remapping for metals.
    double airTransmission(const std::complex<double> & index, double cosAngle)
    {
        return 1.0 - AMaterial::calculateMetalReflectivity(cosAngle, 1.0, index);
    }

    QString correctPDE(double supplied, const std::complex<double> & index, double & corrected)
    {
        if (!validIndex(index)) return "Invalid sensor refractive index for PDE correction";
        const double transmission = airTransmission(index, 1.0);
        if (!std::isfinite(transmission) || transmission <= 0.0)
            return "Cannot reconstruct conditional PDE: zero or invalid normal-incidence transmission from air";
        corrected = supplied / transmission;
        if (!std::isfinite(corrected) || corrected < 0.0) return "Invalid corrected PDE";
        return "";
    }

    QString correctAngularResponse(const std::vector<std::pair<double,double>> & points,
                                   const std::complex<double> & index, bool dielectric,
                                   const QString & modelName, const QString & materialName,
                                   std::vector<std::pair<double,double>> & corrected)
    {
        corrected.clear();
        if (points.empty()) return "";
        if (!validIndex(index)) return "Invalid sensor refractive index for angular correction";
        if (index.real() == 1.0 && index.imag() == 0.0)
        {
            corrected = points; // matched indices, including 90 degrees
            return "";
        }
        const double normalTransmission = airTransmission(index, 1.0);
        if (!std::isfinite(normalTransmission) || normalTransmission <= 0.0)
            return "Cannot reconstruct angular response: zero or invalid normal-incidence transmission from air";

        constexpr double degrees = 180.0 / 3.14159265358979323846;
        bool incompatiblePoint = false;
        for (const auto & point : points)
        {
            // The unmatched reference interface has zero transmission at grazing.
            // Ignore the 90-degree value; keep the original input table unchanged.
            if (point.first == 90.0) continue;
            const double radians = point.first / degrees;
            const double cosAngle = std::cos(radians);
            const double transmission = airTransmission(index, cosAngle);
            if (!std::isfinite(transmission) || transmission < 0.0)
                return "Invalid Fresnel transmission in angular response correction";
            double angle = point.first;
            if (dielectric)
            {
                const double sinRefracted = std::sin(radians) / index.real();
                if (sinRefracted >= 1.0)
                {
                    if (point.second > 0.0) incompatiblePoint = true;
                    continue; // critical angle or total internal reflection
                }
                angle = std::asin(sinRefracted) * degrees;
            }
            if (transmission == 0.0)
            {
                if (point.second > 0.0) incompatiblePoint = true;
                continue; // no information on conditional sensitivity
            }
            const double factor = point.second == 0.0 ? 0.0 : point.second * (normalTransmission / transmission);
            if (!std::isfinite(angle) || !std::isfinite(factor) || factor < 0.0)
                return "Invalid corrected angular response";
            if (!corrected.empty() && angle <= corrected.back().first)
                return "Corrected angular response angles are not strictly increasing";
            corrected.emplace_back(angle, factor); // zero is a valid measurement
        }
        if (incompatiblePoint)
            qWarning() << "Sensor model" << modelName << "material" << materialName
                       << ": positive angular response ignored at zero reference transmission";
        if (corrected.empty()) return "No recoverable angular response points";
        // getInterpolatedValue extends the final recoverable value (including zero).
        return "";
    }

    // Shared for Simplistic and every material-specific Interface-aware response.
    // Include the effective fallback even when wavelength resolution is enabled.
    QString calculateDetectionBounds(double effective, const std::vector<double> & spectral,
                                     const std::vector<double> & angular, double areaMax,
                                     bool waveResolved, double & effectiveBound, double & spectralBound)
    {
        const double angularMax = maxFactor(angular);
        const double pdeMax = spectral.empty() ? effective :
                std::max(effective, *std::max_element(spectral.begin(), spectral.end()));
        effectiveBound = effective * angularMax * areaMax;
        spectralBound = pdeMax * angularMax * areaMax;
        const double activeBound = waveResolved ? spectralBound : effectiveBound;
        if (!std::isfinite(activeBound) || activeBound < 0.0)
            return "Maximum combined detection probability is not finite or is negative";
        if (activeBound > 1.0 + 1e-12)
            return QString("Maximum combined detection probability exceeds unity (angular=%1, area=%2, product=%3)")
                    .arg(angularMax, 0, 'g', 12).arg(areaMax, 0, 'g', 12)
                    .arg(activeBound, 0, 'g', 12);
        return "";
    }
}

QString ASensorModel::updateRuntimeProperties(const std::vector<int> & seenSensorMats)
{
    if (SiPM)
    {
        const QString geometryError = updatePixelGeometry();
        if (!geometryError.isEmpty()) return geometryError;
    }
    const QString darkError = checkDarkCountParameters();
    if (!darkError.isEmpty()) return darkError;
    const auto & settings = APhotonSimHub::getConstInstance().Settings;
    _CrosstalkCDF.clear();
    if (settings.RunSet.SaveSensorSignals)
    {
        const QString ctError = updatePromptCrosstalkRuntimeProperties();
        if (!ctError.isEmpty()) return ctError;
        if (SiPM && PromptCrosstalkModel == ECrosstalk::FourNeighbours && FourNeighboursProbability != 0 &&
            settings.OptSet.TracingMode == APhotOptSettings::LRF)
            return "Four-neighbour prompt crosstalk requires the SiPM pixel map and is incompatible with LRF mode";
    }
    const QString signalError = updateSignalConversionRuntimeProperties();
    if (!signalError.isEmpty()) return signalError;

    _AverageDarkCounts = DarkCountRate * IntegrationTime;
    _MeanDarkAttemptsPerPixel = SiPM ? _AverageDarkCounts / (PixelsX * PixelsY) : 0;
    _PixelDarkFiringProbability = -std::expm1(-_MeanDarkAttemptsPerPixel);

    return updateDetectionResponseRuntimeProperties(seenSensorMats);
}

QString ASensorModel::updateDetectionResponseRuntimeProperties(const std::vector<int> & seenSensorMats)
{
    PDEbinned.clear();
    AngularBinned.clear();
    _InterfaceAwarePDE.clear();
    _MaxQE_effective = _MaxQE_withSpectral = 0.0;

    if (PDE_model != 0 && PDE_model != 1) return "Unknown PDE model";
    QString err = checkEffectivePDE(PDE_effective);
    if (!err.isEmpty()) return err;
    const auto & waveSet = APhotonSimHub::getConstInstance().Settings.WaveSet;
    if (waveSet.Enabled)
    {
        err = checkPDE_spectral();
        if (!err.isEmpty()) return err;
        if (!PDE_spectral.empty())
            waveSet.toStandardBins(PDE_spectral, PDEbinned, AWaveResSettings::ExpandWithZero);
    }
    err = checkAngularFactors();
    if (!err.isEmpty()) return err;
    if (!AreaFactors.empty())
    {
        err = checkAreaFactors();
        if (!err.isEmpty()) return err;
    }

    // Keep the existing raw angular binning for Simplistic mode, visualization
    // and the tracer's angular-response presence check. Corrected points are
    // binned independently, without using this interpolated table as input.
    err = binAngularResponse(AngularFactors, _NumAngularBins, AngularBinned);
    if (!err.isEmpty()) return err;
    for (double pde : PDEbinned)
        if (!std::isfinite(pde) || pde < 0.0) return "Invalid interpolated spectral PDE";

    double areaMax = AreaFactors.empty() ? 1.0 : 0.0;
    for (const auto & row : AreaFactors)
        areaMax = std::max(areaMax, *std::max_element(row.begin(), row.end()));

    if (PDE_model == 0)
        return calculateDetectionBounds(PDE_effective, PDEbinned, AngularBinned, areaMax,
                                        waveSet.Enabled, _MaxQE_effective, _MaxQE_withSpectral);

    err = updateInterfaceAwareRuntimeProps(seenSensorMats);
    if (!err.isEmpty()) return err;
    const auto & matHub = AMaterialHub::getConstInstance();
    for (const auto & record : _InterfaceAwarePDE)
    {
        const auto & props = record.second;
        double effectiveBound, spectralBound;
        err = calculateDetectionBounds(props.EffectivePDE, props.PDEbinned, props.AngularBinned,
                                       areaMax, waveSet.Enabled, effectiveBound, spectralBound);
        if (!err.isEmpty()) return QString("Sensor material '%1': %2").arg(matHub.getMaterialName(record.first)).arg(err);
        _MaxQE_effective = std::max(_MaxQE_effective, effectiveBound);
        _MaxQE_withSpectral = std::max(_MaxQE_withSpectral, spectralBound);
    }
    return "";
}

QString ASensorModel::updateInterfaceAwareRuntimeProps(const std::vector<int> & seenSensorMats)
{
    const auto & waveSet = APhotonSimHub::getConstInstance().Settings.WaveSet;
    const auto & matHub = AMaterialHub::getConstInstance();
    for (int iMat : seenSensorMats)
    {
        const AMaterial & mat = *matHub[iMat];
        const QString prefix = QString("Sensor material '%1': ").arg(matHub.getMaterialName(iMat));
        _InterfaceAwarePDE.emplace_back(iMat, AInterfaceAwareRuntimeProps());
        auto & props = _InterfaceAwarePDE.back().second;
        QString err = correctPDE(PDE_effective, sensorIndex(mat, -1), props.EffectivePDE);
        if (!err.isEmpty()) return prefix + err;

        props.PDEbinned.resize(PDEbinned.size());
        for (size_t i = 0; i < PDEbinned.size(); ++i)
        {
            const int iWave = waveSet.Enabled ? static_cast<int>(i) : -1;
            err = correctPDE(PDEbinned[i], sensorIndex(mat, iWave), props.PDEbinned[i]);
            if (!err.isEmpty()) return prefix + QString("At wavelength %1 nm: ").arg(waveSet.toWavelength(i)) + err;
        }

        if (!AngularFactors.empty())
        {
            std::complex<double> index;
            err = angularReferenceIndex(mat, waveSet.Enabled, Angular_Wavelength, index);
            if (!err.isEmpty()) return prefix + err;
            err = correctAngularResponse(AngularFactors, index, mat.Dielectric,
                                         Name, mat.Name, props.AngularCorrected);
            if (!err.isEmpty()) return prefix + err;
            err = binAngularResponse(props.AngularCorrected, _NumAngularBins, props.AngularBinned);
            if (!err.isEmpty()) return prefix + err;
        }
    }
    return "";
}

double ASensorModel::convertHitsToSignal(double phel, double gain) const
{
    ARandomHub & RandomHub = ARandomHub::getInstance();

    double signal = 0;
    if (phel != 0) switch (PhElToSignalModel)
    {
    case ASensorModel::Constant :
        signal = phel * AverageSignalPerPhEl;
        break;
    case ASensorModel::Normal :
        {
            const double mean  = AverageSignalPerPhEl * phel;
            const double sigma = NormalSigma          * TMath::Sqrt( phel );
            signal = RandomHub.gauss(mean, sigma);
            break;
        }
    case ASensorModel::Gamma :
        {
            double k = GammaShape;
            const double theta = AverageSignalPerPhEl / k;
            k *= phel; //for sum distribution
            signal = RandomHub.gamma(k, theta);
            break;
        }
    case ASensorModel::Custom :
        {
            signal = 0;
            if (_PHS.isReady())
            {
                const int num = static_cast<int>(phel);
                for (int j = 0; j < num; j++)
                    signal += _PHS.sample(RandomHub.uniform());
            }
            break;
        }
    }

    // Individual gain scales the hit-generated signal, not the output-referred noise.
    signal *= gain;
    if (ElectronicNoiseSigma != 0) signal += RandomHub.gauss(0, ElectronicNoiseSigma);

    return signal;
}

/*
double ASensorModel::simulateDigitalization(double signal) const
{
    // ADC simulation
    if (PMs->isDoADC())
    {
        if (pmSignals[ipm] < 0) pmSignals[ipm] = 0;
        else
        {
            if (pmSignals[ipm] > pm.ADCmax) pmSignals[ipm] = pm.ADClevels;
            else pmSignals[ipm] = static_cast<int>( pmSignals.at(ipm) / PMs->at(ipm).ADCstep );
        }
    }
}
*/
