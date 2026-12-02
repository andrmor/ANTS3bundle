#include "asensormodel.h"
#include "aphotonsimhub.h"
#include "arandomhub.h"
#include "ajsontools.h"

#include <tuple>
#include <cmath>
#include <limits>

#include "TH1D.h"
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

    AngularFactors.clear();
    AngularBinned.clear();
    Angular_Wavelength = 600.0;

    AreaFactors.clear();
    StepX = 1.0;
    StepY = 1.0;

    DarkCountRate = 0;
    IntegrationTime = 1e-6;
    ElectronicNoiseSigma = 0;
    //ElectronicGainFactor = 1.0;

    delete _PHS; _PHS = nullptr;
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
                if (js.contains(key) && (!js[key].isDouble() || js[key].toInt(0) <= 0))
                    return "Sensor model " + Name + " : " + key + " must be a positive integer";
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
    const QString geometryError = checkSiPMGeometry();
    if (!geometryError.isEmpty()) return errStub + geometryError;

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
            QString err = checkPDE_spectral();
            if (!err.isEmpty()) return errStub + err;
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
            QString err = checkCustomPHS(); // incomplete inactive/active data may be edited; simulation checks readiness
            if (!err.isEmpty()) return errStub + err;
            err = checkResponseScalars();
            if (!err.isEmpty()) return errStub + err;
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

QString ASensorModel::checkResponseScalars() const
{
    if (!std::isfinite(DarkCountRate) || DarkCountRate < 0) return "Dark count rate must be finite and nonnegative";
    if (!std::isfinite(IntegrationTime) || IntegrationTime < 0) return "Integration time must be finite and nonnegative";
    if (!std::isfinite(DarkCountRate * IntegrationTime)) return "Mean number of dark counts is outside the representable range";
    if (!std::isfinite(ElectronicNoiseSigma) || ElectronicNoiseSigma < 0) return "Electronic noise sigma must be finite and nonnegative";
    if (!std::isfinite(AverageSignalPerPhEl)) return "Average signal per hit must be finite";
    if (!std::isfinite(NormalSigma) || NormalSigma < 0) return "Normal single-hit sigma must be finite and nonnegative";
    if (!std::isfinite(GammaShape) || GammaShape <= 0) return "Gamma shape must be finite and positive";
    return "";
}

QString ASensorModel::checkCustomPHS(bool requireData) const
{
    if (SinglePhElPHS.empty() && !requireData) return "";
    if (SinglePhElPHS.size() < 2) return "Custom pulse height distribution must contain at least two data points";
    double area = 0;
    for (size_t i = 0; i < SinglePhElPHS.size(); ++i)
    {
        const auto & p = SinglePhElPHS[i];
        if (!std::isfinite(p.first) || !std::isfinite(p.second) || p.second < 0)
            return "Custom pulse height amplitudes must be finite and densities finite and nonnegative";
        if (i == 0) continue;
        const auto & prev = SinglePhElPHS[i-1];
        if (p.first <= prev.first) return "Custom pulse height amplitudes must be strictly increasing";
        const double width = p.first - prev.first;
        if (!std::isfinite(width)) return "Custom pulse height interval is outside the representable range";
        area += width * (0.5 * prev.second + 0.5 * p.second);
    }
    const double span = SinglePhElPHS.back().first - SinglePhElPHS.front().first;
    if (!std::isfinite(span) || span / 1000 <= 0 || !std::isfinite(area) || area <= 0)
        return "Custom pulse height distribution must have finite positive area and representable range";
    return "";
}

QString ASensorModel::checkPhElToSignals() const
{
    const QString err = checkResponseScalars();
    if (!err.isEmpty()) return err;
    if (PhElToSignalModel == Gamma)
    {
        const double scale = AverageSignalPerPhEl / GammaShape;
        if (AverageSignalPerPhEl <= 0 || !std::isfinite(scale) || scale <= 0)
            return "Gamma single-hit mean and scale must be finite and positive";
    }
    return checkCustomPHS(PhElToSignalModel == Custom);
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

double ASensorModel::getPDE(int iWave, int iSensorMat) const
{
    if (PDE_model == 0)
    {
        if (iWave == -1 || PDEbinned.empty()) return PDE_effective;
        return PDEbinned[iWave];
    }

    int iRecord = -1;
    for (size_t i = 0; i < _InterfaceAwarePDE.size(); i++)
    {
        if (_InterfaceAwarePDE[i].first == iSensorMat)
        {
            iRecord = i;
            break;
        }
    }

    if (iRecord != -1)
    {
        const AInterfaceAwareRuntimeProps & props = _InterfaceAwarePDE[iRecord].second;
        if (iWave == -1 || props.PdeBinnedFactor.empty()) return PDE_effective * props.EffectivePdeFactor;
        return PDEbinned[iWave] * props.PdeBinnedFactor[iWave];
    }
    else
    {
        // !!!*** report error
        qCritical() << "_InterfaceAware PDE data for sensor material " <<  iSensorMat << "not found!";
        exit(666);
    }
}

double ASensorModel::getAngularFactor(double angle, int iSensorMat) const
{
    if (PDE_model == 0)
    {
        if (AngularBinned.empty()) return 1.0;

        int bin = fabs(angle) * (_NumAngularBins - 1) / 90.0;
        if (bin >= _NumAngularBins) return 0;
        return AngularBinned[bin];
    }

    int iRecord = -1;
    for (size_t i = 0; i < _InterfaceAwarePDE.size(); i++)
    {
        if (_InterfaceAwarePDE[i].first == iSensorMat)
        {
            iRecord = i;
            break;
        }
    }

    if (iRecord != -1)
    {
        const AInterfaceAwareRuntimeProps & props = _InterfaceAwarePDE[iRecord].second;
        if (props.AngularBinned.empty()) return 1.0;

        int bin = fabs(angle) * (_NumAngularBins - 1) / 90.0;
        if (bin >= _NumAngularBins) return 0;
        return props.AngularBinned[bin];
    }
    else
    {
        // !!!*** report error
        qCritical() << "_InterfaceAware PDE data for sensor material " <<  iSensorMat << "not found!";
        exit(666);
    }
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
    // Undefined wavelength and absent spectral response both use effective PDE.
    // Use a global bound: the photon wavelength may change during tracing.
    double maxPde = (PDE_model == 0 ? PDE_effective : _MaxPDE_effective);
    if (bWaveRes && !PDEbinned.empty())
        maxPde = std::max(maxPde, _MaxPDE_spectral);
    return maxPde * _MaxAngularFactor * _MaxAreaFactor;
}

QString ASensorModel::updateRuntimeProperties(const std::vector<int> & seenSensorMats)
{
    if (PDE_model != 0 && PDE_model != 1) return "Unknown PDE model";
    const QString pdeError = checkEffectivePDE(PDE_effective);
    if (!pdeError.isEmpty()) return pdeError;

    const QString geometryError = updatePixelGeometry();
    if (!geometryError.isEmpty()) return geometryError;
    const QString signalError = checkPhElToSignals();
    if (!signalError.isEmpty()) return signalError;

    _AverageDarkCounts = DarkCountRate * IntegrationTime;
    _MeanDarkAttemptsPerPixel = SiPM ? _AverageDarkCounts / (PixelsX * PixelsY) : 0;
    _PixelDarkFiringProbability = -std::expm1(-_MeanDarkAttemptsPerPixel);

    PDEbinned.clear();
    AngularBinned.clear();

    const APhotonSimSettings & SimSet = APhotonSimHub::getConstInstance().Settings;

    _MaxPDE_spectral = 1.0;
    if (!PDE_spectral.empty())
    {
        QString err = checkPDE_spectral();
        if (!err.isEmpty()) return err;

        SimSet.WaveSet.toStandardBins(PDE_spectral, PDEbinned, AWaveResSettings::ExpandWithZero);
        if (!PDEbinned.empty()) _MaxPDE_spectral = *std::max_element(PDEbinned.begin(), PDEbinned.end());
    }

    if (AngularFactors.empty()) _MaxAngularFactor = 1.0;
    else
    {
        QString err = checkAngularFactors();
        if (!err.isEmpty()) return err;

        _MaxAngularFactor = 0;
        AngularBinned.resize(_NumAngularBins);
        for (int i = 0; i < _NumAngularBins; i++)
        {
            const double angle = 90.0 * i / (_NumAngularBins - 1);
            const double sens = AWaveResSettings::getInterpolatedValue(angle, AngularFactors);
            AngularBinned[i] = sens;
            if (sens > _MaxAngularFactor) _MaxAngularFactor = sens;
        }

        if (SimSet.WaveSet.Enabled)
            if (Angular_Wavelength < SimSet.WaveSet.From || Angular_Wavelength > SimSet.WaveSet.To)
                return "Wavelength at which the angular distribution was measured: cannot be outside of the defined wavelength range";
    }

    if (AreaFactors.empty()) _MaxAreaFactor = 1.0;
    else
    {
        QString err = checkAreaFactors();
        if (!err.isEmpty()) return err;

        _MaxAreaFactor = 0;
        for (const std::vector<double> & vec : AreaFactors)
            for (double val : vec)
                if (val > _MaxAreaFactor) _MaxAreaFactor = val;
    }

    // Use the same conservative bound for validation and preliminary rejection.
    if (PDE_model == 0)
    {
        const double maxProbability = getMaxQE(SimSet.WaveSet.Enabled);
        if (!std::isfinite(maxProbability) || maxProbability > 1.0 + 1e-12)
            return QString("Maximum combined detection probability exceeds unity (angular=%1, area=%2, product=%3)")
                    .arg(_MaxAngularFactor, 0, 'g', 12).arg(_MaxAreaFactor, 0, 'g', 12)
                    .arg(maxProbability, 0, 'g', 12);
    }

    delete _PHS; _PHS = nullptr;
    if (PhElToSignalModel == Custom)
    {
        QString err = checkPhElToSignals();
        if (!err.isEmpty()) return err;

        const int bins = 1000;
        const double start = SinglePhElPHS.front().first;
        const double stop  = SinglePhElPHS.back().first;
        const double delta = (stop - start) / bins;
        _PHS = new TH1D("", "", 1000, start, stop);
        for (int j = 1; j < bins+1; j++)
        {
            const double pos = start + delta * (j - 0.5);
            const double binVal = AWaveResSettings::getInterpolatedValue(pos, SinglePhElPHS);
            _PHS->SetBinContent(j, binVal);
        }

        const double weight = _PHS->Integral();
        if (!std::isfinite(weight) || weight <= 0)
        {
            delete _PHS; _PHS = nullptr;
            return "Custom pulse height distribution has no finite positive weight on the runtime sampling grid";
        }
        _PHS->GetIntegral();
    }

    _InterfaceAwarePDE.clear();
    if (PDE_model == 1) updateInterfaceAwareRuntimeProps(seenSensorMats);

    return "";
}

#include "amaterialhub.h"
void ASensorModel::updateInterfaceAwareRuntimeProps(const std::vector<int> & seenSensorMats)
{
    _InterfaceAwarePDE.resize(seenSensorMats.size());
    const APhotonSimSettings & SimSet = APhotonSimHub::getConstInstance().Settings;

    const AMaterialHub & MatHub = AMaterialHub::getConstInstance();

    _MaxPDE_effective = 0;
    _MaxPDE_spectral  = 0;
    _MaxAngularFactor = AngularBinned.empty() ? 1.0 : 0.0;

    for (size_t index = 0; index < seenSensorMats.size(); index++)
    {
        int iMat = seenSensorMats[index];
        _InterfaceAwarePDE[index].first = iMat;

        AInterfaceAwareRuntimeProps & props = _InterfaceAwarePDE[index].second;

        // normal incidence, -1 waveindex:  R = ((n1 - n2) / (n1 + n2))^2
        // n1 = 1 (air)
        double n2 = MatHub[iMat]->RefIndex;
        double R = (1.0 - n2) / (1.0 + n2); R *= R;
        props.EffectivePdeFactor = 1.0 / (1.0 - R);
        double factorAtNormal = props.EffectivePdeFactor;
        //qDebug() << "Factor for EffectivePDE = " << props.EffectivePdeFactor;

        double effVal = props.EffectivePdeFactor * PDE_effective;
        if (effVal > _MaxPDE_effective) _MaxPDE_effective = effVal;

        bool havePdeSpectrum = !PDEbinned.empty();
        bool haveRefIndexSpectrum = !MatHub[iMat]->_RefIndex_WaveBinned.empty();
        int iWave = SimSet.WaveSet.toIndex(Angular_Wavelength);
        if (havePdeSpectrum)
        {
            props.PdeBinnedFactor.resize(PDEbinned.size());
            for (size_t i = 0; i < PDEbinned.size(); i++)
            {
                if (haveRefIndexSpectrum) n2 = MatHub[iMat]->_RefIndex_WaveBinned[i]; // else effective value
                double R = (1.0 - n2) / (1.0 + n2); R *= R;
                props.PdeBinnedFactor[i] = 1.0 / (1.0 - R);

                double val = props.PdeBinnedFactor[i] * PDEbinned[i];
                if (val > _MaxPDE_spectral) _MaxPDE_spectral = val;
            }
            if (iWave != -1) factorAtNormal = props.PdeBinnedFactor[iWave];
        }
        //qDebug() << "Factor for PDEbinned: " << props.PdeBinnedFactor;
        //qDebug() << "Normal incidence factor = " << factorAtNormal;

        bool haveAngular = !AngularBinned.empty();
        if (haveAngular)
        {
            // have to redo angular completely
            double nSensor; // need use the value at the wavelength of th emeasurement
            if (SimSet.WaveSet.Enabled) nSensor = MatHub[iMat]->getRefractiveIndex(iWave);
            else                        nSensor = MatHub[iMat]->RefIndex;

            // for GUI and to get the last non-zero value
            double maxRefractedAngle = 0;
            double maxValue = 0;
            props.AngularRefracted.resize(AngularFactors.size());
            for (size_t i = 0; i < AngularFactors.size(); i++)
            {
                double insAngle = AngularFactors[i].first;
                double sinI = sin(insAngle * 3.1415926535/180.0);
                double sinR = 1.0 * sinI / nSensor;
                props.AngularRefracted[i].first = asin(sinR) * 180.0/3.1415926535; // refracted angle

                double cosI = sqrt(1.0 - sinI * sinI);
                double cosR = sqrt(1.0 - sinR * sinR);
                double Rs = (1.0*cosI - nSensor*cosR) / (1.0*cosI + nSensor*cosR); Rs *= Rs;
                double Rp = (1.0*cosR - nSensor*cosI) / (1.0*cosR + nSensor*cosI); Rp *= Rp;
                double R = 0.5 * (Rs + Rp);
                double factor;
                if (R < 1.0) factor = 1.0 / (1.0 - R) / factorAtNormal;
                else         factor = 0;
                props.AngularRefracted[i].second = AngularFactors[i].second * factor;

                if (props.AngularRefracted[i].second > 0)
                {
                    maxRefractedAngle = props.AngularRefracted[i].first;
                    maxValue = props.AngularRefracted[i].second;
                }
            }

            std::vector<std::pair<double,double>> dataAngular(_NumAngularBins);
            for (int i = 0; i < _NumAngularBins; i++)
            {
                double insAngle = 90.0 * i / (_NumAngularBins - 1);
                // Snell: n1*sinI = n2*sinR
                // n1 = 1.0; n2 = nSensor
                double sinI = sin(insAngle * 3.1415926535/180.0);
                double sinR = 1.0 * sinI / nSensor;
                dataAngular[i].first = asin(sinR) * 180.0/3.1415926535; // refracted angle
                //qDebug() << insAngle << "-->" << dataAngular[i].first;

                if (dataAngular[i].first > maxRefractedAngle)
                {
                    dataAngular[i].second = maxValue;
                }
                else
                {
                    // Fresnel:
                    // Rs = ((n1*cosI - n2*cosR)/(n1*cosI + n2*cosR))^2
                    // Rp = ((n1*cosR - n2*cosI)/(n1*cosR + n2*cosI))^2
                    // R = 0.5*(Rs+Rp)
                    double cosI = sqrt(1.0 - sinI * sinI);
                    double cosR = sqrt(1.0 - sinR * sinR);
                    double Rs = (1.0*cosI - nSensor*cosR) / (1.0*cosI + nSensor*cosR); Rs *= Rs;
                    double Rp = (1.0*cosR - nSensor*cosI) / (1.0*cosR + nSensor*cosI); Rp *= Rp;
                    double R = 0.5 * (Rs + Rp);
                    double factor;
                    if (R < 1.0) factor = 1.0 / (1.0 - R) / factorAtNormal;
                    else         factor = 0;
                    //qDebug() << insAngle << cosI << cosR << "R" << R << "factor:" << factor;
                    dataAngular[i].second = AngularBinned[i] * factor;
                }
            }

            //qDebug() << "Angular for" << MatHub.getMaterialName(iMat) << dataAngular;

            props.AngularBinned.resize(_NumAngularBins);
            double lastNonZero = 0;
            for (int i = 0; i < _NumAngularBins; i++)
            {
                const double angle = 90.0 * i / (_NumAngularBins - 1);
                double sens = AWaveResSettings::getInterpolatedValue(angle, dataAngular);
                if (sens > 0) lastNonZero = sens;
                else          sens = lastNonZero;
                props.AngularBinned[i] = sens;

                if (sens > _MaxAngularFactor) _MaxAngularFactor = sens; // over all sensor material options
            }
            //qDebug() << "AngularBinned: " << props.AngularBinned;


        }
    }

    // Zero is a valid maximum, not a missing-data marker. getMaxQE() uses
    // the effective maximum whenever the spectral response is absent.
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
            if (_PHS)
            {
                const int num = (int)phel;
                for (int j = 0; j < num; j++)
                    signal += _PHS->GetRandom();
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
