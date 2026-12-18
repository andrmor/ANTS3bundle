#ifndef ASENSORMODEL_H
#define ASENSORMODEL_H

#include <QString>
#include <vector>
#include "apiecewiselinearsampler.h"

class QJsonObject;

class AInterfaceAwareRuntimeProps
{
public:
    double              EffectivePDE = 1.0;
    std::vector<double> PDEbinned;
    std::vector<double> AngularBinned;

    std::vector<std::pair<double,double>> AngularCorrected; // used only for visualisation
};

class ASensorModel
{
public:
    ASensorModel(const QString & Name = "NoName") : Name(Name) {}

    QString Name;

    bool    SiPM = false;
    int     PixelsX = 50;
    int     PixelsY = 50;
    double  PixelSizeX = 3.0;
    double  PixelSizeY = 3.0;
    double  PixelSpacingX = 0;
    double  PixelSpacingY = 0;
    bool    getPixelHit(double x, double y, size_t & binX, size_t & binY) const; // returns false if none was hit
    int     getPixelIndex(int binX, int binY) const {return PixelsX * binY + binX;}

    int     PDE_model = 0; // 0 - simplistic, 1 - interface-aware
    double  PDE_effective = 1.0;
    std::vector<std::pair<double,double>> PDE_spectral;
    double  getPDE(int iWave, int iSensMat) const;

    std::vector<std::pair<double,double>> AngularFactors;  // should be defined from 0 to 90.0 incidence angle
    double  getAngularFactor(double angle, int iSensorMat) const;  // incidence angle is [-90.0, 90.0]
    double  Angular_Wavelength = 600.0;

    std::vector<std::vector<double>> AreaFactors;
    double  StepX = 1.0;       // in mm
    double  StepY = 1.0;       // in mm
    bool    isAreaSensitive() const {return !AreaFactors.empty();}
    double  getAreaFactor(double x, double y) const;

    double  getMaxQE(bool bWaveRes) const;

    double  DarkCountRate = 0;      // counts per second
    double  IntegrationTime = 1e-6; // in seconds

    enum class ECrosstalk {None, Linear, Borel, FourNeighbours, Custom};
    ECrosstalk PromptCrosstalkModel = ECrosstalk::None;
    double LinearProbability = 0;
    double BorelProbability = 0;
    double FourNeighboursProbability = 0;
    std::vector<std::pair<double,double>> CustomMultiplicity; // integer multiplicity, relative weight

    static QString checkCrosstalkProbability(ECrosstalk model, double probability);
    QString checkCustomMultiplicity(bool requireData = true) const;
    QString checkPromptCrosstalk() const;
    QString updatePromptCrosstalkRuntimeProperties();
    // Statistical models only. Includes the primaries; does not modify occupancy.
    bool applyStatisticalCrosstalk(double & hits) const; // updates hits on success, reports failure to AErrorHub

    double  ElectronicNoiseSigma = 0;

    enum    EPhElToSignal {Constant, Normal, Gamma, Custom};
    EPhElToSignal PhElToSignalModel = Constant;
    //double  ElectronicGainFactor = 1.0;  // no more a part of sensor model --> standalone in SensorHub
    double  AverageSignalPerPhEl = 1.0;
    double  NormalSigma = 0;
    double  GammaShape  = 2.0;
    std::vector<std::pair<double,double>> SinglePhElPHS;
    double  convertHitsToSignal(double phel, double gain = 1.0) const;
    //double  simulateDigitalization(double signal) const;  // not implemented

    QString updateRuntimeProperties(const std::vector<int> & seenSensorMats);
    QString updateDetectionResponseRuntimeProperties(const std::vector<int> & seenSensorMats);
    QString updateSignalConversionRuntimeProperties();

    void    clear();

    void    writeToJson(QJsonObject & json) const;
    QString readFromJson(const QJsonObject & json);

    static QString checkEffectivePDE(double pde);
    QString checkPDE_spectral() const;
    QString checkAngularFactors() const;
    QString checkAreaFactors() const;
    QString checkSiPMGeometry() const;
    QString updatePixelGeometry();
    QString checkDarkCountParameters() const;
    void updateDarkCountRuntimeProperties(); // after dark-count and, for SiPM, geometry validation
    QString checkCustomPHS(bool requireData = false) const;
    QString checkPhElToSignals() const;

    // --- runtime ---

    double _HalfSensitiveSizeX;
    double _HalfSensitiveSizeY;
    double _PixelPitchX;
    double _PixelPitchY;
    std::vector<double> PDEbinned;
    std::vector<double> AngularBinned; // binned from 0 to 90.0 degrees (inclusive!), with number of bins given by _NumAngularBins
    APiecewiseLinearSampler _PHS;

    double _AverageDarkCounts;
    double _MeanDarkAttemptsPerPixel = 0;
    double _PixelDarkFiringProbability;

    std::vector<std::pair<int, AInterfaceAwareRuntimeProps>> _InterfaceAwarePDE; // {iMatSensor, data} --> cannot limit to one sensor material in the model: this is a property of each individual sensor

    int    _NumAngularBins = 1000;

private:
    std::vector<std::pair<int,double>> _CrosstalkCDF; // positive weights only, cumulative weights
    double _MaxQE_effective = 1.0;
    double _MaxQE_withSpectral = 1.0;

    QString updateInterfaceAwareRuntimeProps(const std::vector<int> & seenSensorMats);
};

#endif // ASENSORMODEL_H
