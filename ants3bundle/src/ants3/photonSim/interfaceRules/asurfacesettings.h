#ifndef ASURFACESETTINGS_H
#define ASURFACESETTINGS_H

#include "acustomnormalsampler.h"

#include <QString>

class QJsonObject;

class ASurfaceSettings
{
public:
    enum EModel {Polished, Glisur, Unified, CustomNormal};

    bool isPolished() const {return Model == Polished;}
    bool isRough() const {return Model != Polished;}

    QString validate() const; // active surface settings only
    QString checkRuntimeData(); // validate and prepare the sampler

    QString getDescription() const;

    EModel Model = Glisur;

    // Glisur model settings
    double Polish = 0.85;

    // Unified model settings (radians)
    double SigmaAlpha = 0.1;

    // CustomNormal settings: angle in radians, relative polar-angle density
    std::vector<std::pair<double,double>> NormalDeviation;

    // General settings
    bool OrientationProbabilityCorrection = true;
    bool KillPhotonsRefractedBackward = false; // affects only rough surface. There is a possibility for a photon to refract through a microfacet in the backward direction

    void writeToJson(QJsonObject & json) const;
    bool readFromJson(const QJsonObject & json);

    bool isCustomNormalReady() const {return NormalSampler.isReady();}
    double sampleCustomNormal(double u) const {return NormalSampler.sample(u);}

private:
    ACustomNormalSampler NormalSampler;
};

#endif // ASURFACESETTINGS_H
