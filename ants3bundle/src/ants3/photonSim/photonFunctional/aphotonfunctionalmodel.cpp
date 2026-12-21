#include "aphotonfunctionalmodel.h"
#include "ajsontools.h"
#include "arandomhub.h"
#include "aphotonsimhub.h"
#include "avector.h"
#include "ageometryhub.h"
#include "aerrorhub.h"

#include "TGeoNode.h"

#include <QJsonArray>
#include <QStringList>
#include <algorithm>
#include <cmath>

// synchronize with APhotonFunctionalModel::factory !!!
QStringList APhotonFunctionalModel::getKnownModels()
{
    return {"Dummy", "ThinLens", "OpticalFiber", "Filter"};
}

// synchronize with APhotonFunctionalModel::getKnownModels !!!
APhotonFunctionalModel * APhotonFunctionalModel::factory(const QString & type)
{
    if (type == "Dummy")        return new APFM_Dummy();
    if (type == "ThinLens")     return new APFM_ThinLens();
    if (type == "OpticalFiber") return new APFM_OpticalFiber();
    if (type == "Filter")       return new APFM_Filter();

    AErrorHub::addQError("Unknown photon functional model type: " + type);
    qWarning() << "Photon functional model type (" << type << ") is unknown, returning Dummy model";
    return new APFM_Dummy();
}

QString APhotonFunctionalModel::validateJson(const QJsonObject & json)
{
    const QString type = json.value("Type").toString();
    if (json.contains("Type") && !json.value("Type").isString()) return "Photon functional model field \"Type\" must be a string.";
    if (type.isEmpty()) return "Photon functional model type is not specified.";
    if (!getKnownModels().contains(type)) return QString("Unknown photon functional model \"%1\".").arg(type);
    if (!json.contains("Settings")) return QString("Photon functional model %1 has no \"Settings\" field.").arg(type);
    if (!json.value("Settings").isObject()) return QString("Photon functional model %1: \"Settings\" must be a JSON object.").arg(type);

    const QJsonObject settings = json.value("Settings").toObject();
    for (auto it = settings.constBegin(); it != settings.constEnd(); ++it)
    {
        const QString key = it.key();
        const QJsonValue value = it.value();
        const QString field = QString("%1 setting \"%2\"").arg(type, key);
        if (key == "Gray" && !value.isBool()) return field + " must be a Boolean (true or false).";
        if (key == "Length_mm" || key == "CutOffAngle_deg" || key == "FocalLength_mm" || key == "GrayTransmission")
        {
            if (!value.isDouble() || !std::isfinite(value.toDouble())) return field + " must be a finite number.";
        }
        if (key == "CutOffAngleSpectrum_deg" || key == "FocalLengthSpectrum_mm" || key == "TransmissionSpectrum")
        {
            if (!value.isArray()) return field + " must be an array.";
            const QJsonArray spectrum = value.toArray();
            for (int i = 0; i < spectrum.size(); ++i)
            {
                const QJsonValue entry = spectrum.at(i);
                const QJsonArray pair = entry.toArray();
                if (pair.size() != 2 || !pair.at(0).isDouble() || !pair.at(1).isDouble() ||
                    !std::isfinite(pair.at(0).toDouble()) || !std::isfinite(pair.at(1).toDouble()))
                {
                    const QString quantity = key == "TransmissionSpectrum" ? "transmission" :
                                             key == "FocalLengthSpectrum_mm" ? "focal length in mm" : "cut-off angle in degrees";
                    return QString("%1: entry %2 of \"%3\" must contain two finite numbers [wavelength in nm, %4].")
                            .arg(type).arg(i).arg(key, quantity);
                }
            }
        }
    }
    return "";
}

APhotonFunctionalModel * APhotonFunctionalModel::factory(QJsonObject & json)
{
    QString type;
    jstools::parseJson(json, "Type", type);
    APhotonFunctionalModel * model = APhotonFunctionalModel::factory(type);
    model->readFromJson(json);
    return model;
}

APhotonFunctionalModel * APhotonFunctionalModel::clone(const APhotonFunctionalModel * other)
{
    if (!other) return nullptr;

    QJsonObject js;
    other->writeToJson(js);
    return APhotonFunctionalModel::factory(js);
}

void APhotonFunctionalModel::writeToJson(QJsonObject & json) const
{
    json["Type"] = getType();

    QJsonObject js;
    writeSettingsToJson(js);
    json["Settings"] = js;
}

void APhotonFunctionalModel::readFromJson(const QJsonObject & json)
{
    // Type is external as it will be used to construct the model
    QJsonObject js;
    jstools::parseJson(json, "Settings", js);
    readSettingsFromJson(js);
}

// ---

QString APFM_OpticalFiber::checkModel(bool /*checkReadyForRun*/) const
{
    if (Length_mm < 0) return QString("Fiber length cannot be negative. Received %1 mm.").arg(Length_mm);

    if (CutOffAngle_deg < 0) return QString("Cut-off angle cannot be negative. Received %1 degrees.").arg(CutOffAngle_deg);

    for (const auto & p : CutOffAngleSpectrum_deg)
        if (p.second < 0) return QString("Cut-off angle at %1 nm cannot be negative. Received %2 degrees.").arg(p.first).arg(p.second);

    return "";
}

void APFM_OpticalFiber::writeSettingsToJson(QJsonObject & json) const
{
    json["Length_mm"] = Length_mm;
    json["CutOffAngle_deg"] = CutOffAngle_deg;

    {
        QJsonArray ar;
        jstools::writeDPairVectorToArray(CutOffAngleSpectrum_deg, ar);
        json["CutOffAngleSpectrum_deg"] = ar;
    }
}

void APFM_OpticalFiber::readSettingsFromJson(const QJsonObject & json)
{
    CutOffAngle_deg = 80.0;
    jstools::parseJson(json, "Length_mm", Length_mm);
    jstools::parseJson(json, "CutOffAngle_deg", CutOffAngle_deg);
    //jstools::parseJson(json, "AbsCoeff", AbsCoeff);

    {
        CutOffAngleSpectrum_deg.clear();
        QJsonArray ar;
        jstools::parseJson(json, "CutOffAngleSpectrum_deg", ar);
        jstools::readDPairVectorFromArray(ar, CutOffAngleSpectrum_deg);
    }
}

QString APFM_OpticalFiber::printSettingsToString() const
{
    QString txt = QString("L = %0 mm; ").arg(Length_mm);

    if (CutOffAngleSpectrum_deg.empty())
        txt += QString("CutOffAngle = %1 deg").arg(CutOffAngle_deg);
    else
        txt += QString("CutOffAngle(%0): %1 points; for not wavelength-resolved sim: %2 deg").arg(QChar(0x3bb)).arg(CutOffAngleSpectrum_deg.size()).arg(CutOffAngle_deg);

    return txt;
}

#include "ageoobject.h"
#include "ageoshape.h"
#include "amaterialhub.h"
static QString checkFiberShape(const AGeoObject * obj)
{
    if (!obj->Shape) return "The geometry object has no shape.";
    const auto * tube = dynamic_cast<const AGeoTube*>(obj->Shape);
    if (!tube) return "The geometry object must be a solid cylinder.";
    if (tube->rmin != 0)
        return QString("The cylinder must have zero inner radius. Received %1 mm.").arg(tube->rmin);
    return "";
}

QString APFM_OpticalFiber::updateRuntimeProperties(int iModel)
{
    QString err = APFM_OpticalFiber::checkModel(true);
    if (!err.isEmpty()) return err;

    const AWaveResSettings & WaveSet = APhotonSimHub::getInstance().Settings.WaveSet;
    _cutOffAngleSpectrumBinned.clear();
    if (WaveSet.Enabled)
    {
        if (CutOffAngleSpectrum_deg.empty())
            _cutOffAngleSpectrumBinned = std::vector<double>(WaveSet.countNodes(), CutOffAngle_deg);
        else
            WaveSet.toStandardBins(CutOffAngleSpectrum_deg, _cutOffAngleSpectrumBinned, AWaveResSettings::ExpandWithLastValues);
    }

    if (iModel != -1)
    {
        const AGeometryHub & GeoHub = AGeometryHub::getConstInstance();
        const AGeoObject * obj = std::get<0>(GeoHub.PhotonFunctionals[iModel]);
        err = checkFiberShape(obj);
        if (!err.isEmpty()) return err;
        const auto * tube = static_cast<const AGeoTube*>(obj->Shape);
        _radius = tube->rmax;
        _halfLength = tube->dz;

        const int iMat = obj->Material;
        _material = AMaterialHub::getConstInstance()[iMat];
    }

    return "";
}

QString APFM_OpticalFiber::checkLinkingConsistency(size_t iModelFrom, size_t iModelTo)
{
    const AGeometryHub & GeoHub = AGeometryHub::getConstInstance();

    const AGeoObject * objFrom = std::get<0>(GeoHub.PhotonFunctionals[iModelFrom]);
    const AGeoObject * objTo   = std::get<0>(GeoHub.PhotonFunctionals[iModelTo]);
    QString error = checkFiberShape(objFrom);
    if (!error.isEmpty()) return QString("Photon functional %1 (OpticalFiber): %2").arg(iModelFrom).arg(error);
    error = checkFiberShape(objTo);
    if (!error.isEmpty()) return QString("Photon functional %1 (OpticalFiber): %2").arg(iModelTo).arg(error);

    const double rFrom = static_cast<const AGeoTube*>(objFrom->Shape)->rmax;
    const double rTo   = static_cast<const AGeoTube*>(objTo->Shape)->rmax;
    if (rFrom != rTo)
        return QString("OpticalFiber connection %1 → %2: incompatible cylinder radii (%3 mm and %4 mm). Both endpoints must have the same radius.")
                .arg(iModelFrom).arg(iModelTo).arg(rFrom, 0, 'g', 17).arg(rTo, 0, 'g', 17);

    if (objFrom->Material != objTo->Material)
    {
        const QStringList names = AMaterialHub::getConstInstance().getListOfMaterialNames();
        return QString("OpticalFiber connection %1 → %2: incompatible materials (\"%3\" and \"%4\"). Both endpoints must have the same material.")
                .arg(iModelFrom).arg(iModelTo).arg(names.value(objFrom->Material), names.value(objTo->Material));
    }

    return "";
}

double computeAngleOfIncidence(double R, double x0, double y0, double dx, double dy, double dz, bool & bFail)
{
    bFail = false;
    dz = fabs(dz);
    const double z0 = 0;
    const double L = 1e10;
    const double R2 = R * R;
    const double r02 = x0 * x0 + y0 * y0;

    if (r02 >= R2)
    {
        bFail = true; // outside input radius
        return 0; // STOP
    }

    // Solve |p0 + t d| at XYplane = R^2  =>  (x0 + t dx)^2 + (y0 + t dy)^2 = R^2
    // a t^2 + b t + c = 0
    const double a = dx * dx + dy * dy;
    const double b = 2.0 * (x0 * dx + y0 * dy);
    const double c = r02 - R2;

    if (std::abs(a) < 1e-12)
    {
        // never reaches side wall, assuming its along the axis
        return 90.0; // PASS
    }

    const double disc = b * b - 4.0 * a * c;
    if (disc < 0.0)
    {
        // no real intersection
        bFail = true;
        return 90; // PASS
    }

    const double sqrtDisc = std::sqrt(disc);
    const double t1 = (-b - sqrtDisc) / (2.0 * a);
    const double t2 = (-b + sqrtDisc) / (2.0 * a);

    // We want the positive t (forward direction)
    double t = -1.0;
    if      (t1 > 1e-12) t = t1;
    else if (t2 > 1e-12) t = t2;
    else
    {
        // intersection is behind or at the start
        bFail = true;
        return 0; // STOP
    }

    // Compute hit point
    const double xh = x0 + t * dx;
    const double yh = y0 + t * dy;
    const double zh = z0 + t * dz;

    // Check that hit is within the cylinder length
    if (zh < 0.0 || zh > L)
    {
        // hits side wall outside the physical cylinder
        bFail = true;
        return 90; // PASS
    }

    // Outward normal at hit point (on side wall)
    const double nx = xh / R;
    const double ny = yh / R;
    const double nz = 0.0;

    // Direction magnitude
    const double dMag = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (dMag < 1e-12)
    {
        bFail = true;
        return 0; // STOP
    }

    // Cosine of angle between direction and outward normal
    const double dot = dx * nx + dy * ny + dz * nz;
    double cosTheta = std::abs(dot) / dMag;
    if (cosTheta > 1.0) cosTheta = 1.0;
    if (cosTheta < -1.0) cosTheta = -1.0;

    const double theta = std::acos(cosTheta) * 180.0 / 3.1415926535; // in degrees [0, 90]
    return theta;
}

// Transverse transport through a straight cylindrical core of radius R and length L with ideal specular reflection at the wall.
// Reflection at the wall keeps the axial direction component, so the projection of the path on the XY plane is a billiard in a circle:
// the photon moves along chords at a fixed distance (impact) from the axis, each next chord being the previous one rotated about the axis.
// pos and dir are in the local frame of the fiber (Z along the axis); on input, pos[0..1] is the entry point on the input face.
// On return, pos[0..1] is the exit point on the output face and dir[0..1] is rotated accordingly; Z components are not modified.
// Returns false if the entry point is not strictly inside the core.
// For skew rays nearly perpendicular to the axis the number of reflections is very large and the precision of the exit azimuth decreases;
// the exit point still stays on the correct chord family inside the core.
static bool transportThroughStraightFiber(double R, double L, double * pos, double * dir)
{
    const double x = pos[0];
    const double y = pos[1];

    const double dPerp = std::hypot(dir[0], dir[1]);
    if (dPerp < 1e-12) return true; // along the axis: no transverse motion

    const double ux = dir[0] / dPerp; // transverse unit vector
    const double uy = dir[1] / dPerp;

    const double impact = x * uy - y * ux; // signed distance from the axis to the chord
    const double h2 = R * R - impact * impact;
    if (h2 <= 0) return false;
    const double h = std::sqrt(h2); // half-length of the chord

    const double along = x * ux + y * uy;  // coordinate of the entry point along the chord, measured from the chord middle
    const double footX = x - along * ux;   // closest to the axis point of the chord
    const double footY = y - along * uy;

    const double transversePath = L * dPerp / std::fabs(dir[2]);

    // position along the unfolded chain of chords, measured from the start of the first chord
    double s = std::min(std::max(along + h, 0.0), 2.0 * h);
    s += transversePath;

    const double numChords = std::floor(s / (2.0 * h));
    const double sLocal = s - numChords * 2.0 * h - h; // within the last chord, measured from its middle

    // rotation angle between consecutive chords (from start point to end point of a chord); = pi for meridional rays
    const double chordRotation = std::atan2(2.0 * h * impact, impact * impact - h2);
    const double angle = numChords * chordRotation;
    const double cosA = std::cos(angle);
    const double sinA = std::sin(angle);

    const double qx = footX + sLocal * ux;
    const double qy = footY + sLocal * uy;
    pos[0] = cosA * qx - sinA * qy;
    pos[1] = sinA * qx + cosA * qy;

    dir[0] = dPerp * (cosA * ux - sinA * uy);
    dir[1] = dPerp * (sinA * ux + cosA * uy);
    return true;
}

#include "ageoobject.h"
#include "amaterialhub.h"
bool APFM_OpticalFiber::applyModel(APhotonExchangeData & photonData, int index, int /*linkedToIndex*/)
{
    if (photonData.LocalDirection[2] == 0) return false;

    // the photon has to enter the core strictly inside its radius and through an end face of the trigger object:
    // the crossed surface is the closest one to the entry point, so a side-wall entry is closer to the wall than to the end faces
    const double entryRadius = std::hypot(photonData.LocalPosition[0], photonData.LocalPosition[1]);
    if (entryRadius >= _radius) return false;
    if (_halfLength - std::fabs(photonData.LocalPosition[2]) > _radius - entryRadius) return false;

    //qDebug() << photonData.LocalPosition[0] << photonData.LocalPosition[1] << photonData.LocalPosition[2] ;
    //qDebug() << photonData.LocalDirection[0] << photonData.LocalDirection[1] << photonData.LocalDirection[2] ;

    // check the insidence angle is within the cut-off
    bool bFail = false;
    double angleIncidence = computeAngleOfIncidence(_radius, photonData.LocalPosition[0], photonData.LocalPosition[1],
                                                    photonData.LocalDirection[0], photonData.LocalDirection[1], photonData.LocalDirection[2],
                                                    bFail);
    //qDebug() << bFail << angleIncidence;
    const AWaveResSettings & WaveSet = APhotonSimHub::getInstance().Settings.WaveSet;
    double cutOff;
    if (photonData.WaveIndex == -1 || !WaveSet.Enabled)
        cutOff = CutOffAngle_deg;
    else
        cutOff = _cutOffAngleSpectrumBinned[photonData.WaveIndex];
    if (angleIncidence < cutOff) return false;

    const double tanAngle = sqrt(photonData.LocalDirection[0]*photonData.LocalDirection[0] + photonData.LocalDirection[1]*photonData.LocalDirection[1]) / fabs(photonData.LocalDirection[2]);
    const double inverseCosine = sqrt(1.0 + tanAngle * tanAngle);

    // check absorption
    //const int iMat = obj->Material;
    //const AMaterial * mat = AMaterialHub::getConstInstance()[iMat];
    const double absCoeff = _material->getAbsorptionCoefficient(photonData.WaveIndex); // mm-1
    //const double absCoeff = (photonData.WaveIndex == -1 ? AbsCoeff : _absCoeffSpectrumBinned[photonData.WaveIndex]); // mm-1
    const double photonPath = Length_mm * inverseCosine;
    const double absProb = 1.0 - exp( - absCoeff * photonPath);
    //qDebug() << "abs prob:" << absProb;
    if (ARandomHub::getInstance().uniform() < absProb) return false;

    // exit point and direction on the output face
    if (!transportThroughStraightFiber(_radius, Length_mm, photonData.LocalPosition, photonData.LocalDirection)) return false;
    {
        // safety to be inside: the exit point can be exactly on the core wall (chord end)
        const double safeRadius = _radius - 1e-9;
        const double exitRadius = std::hypot(photonData.LocalPosition[0], photonData.LocalPosition[1]);
        if (exitRadius > safeRadius && exitRadius > 0)
        {
            const double factor = safeRadius / exitRadius;
            photonData.LocalPosition[0] *= factor;
            photonData.LocalPosition[1] *= factor;
        }
    }

    // teleporting
    //qDebug() << photonData.LocalPosition[2];
    const double sign = photonData.LocalPosition[2] / fabs(photonData.LocalPosition[2]);
    photonData.LocalPosition[2] -= sign * 1e-9; // safity to be inside
    photonData.LocalPosition[2] = - photonData.LocalPosition[2]; // on the other side
    //qDebug() << photonData.LocalPosition[2];

    // time increase
    const double speed = _material->getSpeedOfLight(photonData.WaveIndex); // mm/ns
    const double deltaT = Length_mm * inverseCosine / speed;
    //qDebug() << "t0" << photonData.Time << "speed" << speed << "deltaT" << deltaT;
    photonData.Time += deltaT;

    //qDebug() << "->" << atan(photonData.LocalDirection[2] / sqrt(photonData.LocalDirection[0]*photonData.LocalDirection[0])+photonData.LocalDirection[1]*photonData.LocalDirection[1])*180.0/3.1415926;

    return true;
}

// ---

QString APFM_ThinLens::checkModel(bool checkReadyForRun) const
{
    // The scalar is also used for photons with undefined wavelength.
    if (!std::isfinite(FocalLength_mm) || FocalLength_mm == 0)
        return QString("FocalLength_mm must be finite and nonzero. Received %1 mm.").arg(FocalLength_mm);
    if (checkReadyForRun && APhotonSimHub::getInstance().Settings.WaveSet.Enabled)
        return checkSpectrum(FocalLengthSpectrum_mm);
    return "";
}

QString APFM_ThinLens::checkSpectrum(const std::vector<std::pair<double,double>> & spectrum)
{
    for (size_t i = 0; i < spectrum.size(); ++i)
    {
        const auto & p = spectrum[i];
        if (!std::isfinite(p.first))
            return QString("FocalLengthSpectrum_mm entry %1 requires a finite wavelength in nm.").arg(i + 1);
        if (i > 0 && p.first <= spectrum[i-1].first)
            return QString("FocalLengthSpectrum_mm wavelengths must increase strictly. Entry %1 (%2 nm) follows entry %3 (%4 nm).")
                    .arg(i + 1).arg(p.first, 0, 'g', 17).arg(i).arg(spectrum[i-1].first, 0, 'g', 17);
        if (!std::isfinite(p.second) || p.second == 0)
            return QString("FocalLengthSpectrum_mm entry %1 at %2 nm requires a finite nonzero focal length. Received %3 mm.")
                    .arg(i + 1).arg(p.first).arg(p.second);
        if ((p.second > 0) != (spectrum.front().second > 0))
            return QString("FocalLengthSpectrum_mm changes sign between %1 mm at %2 nm and %3 mm at %4 nm. "
                           "Use one sign throughout to avoid interpolating through zero.")
                    .arg(spectrum[i-1].second).arg(spectrum[i-1].first).arg(p.second).arg(p.first);
    }
    return "";
}

void APFM_ThinLens::writeSettingsToJson(QJsonObject & json) const
{
    json["FocalLength_mm"] = FocalLength_mm;

    QJsonArray ar;
    jstools::writeDPairVectorToArray(FocalLengthSpectrum_mm, ar);
    json["FocalLengthSpectrum_mm"] = ar;
}

void APFM_ThinLens::readSettingsFromJson(const QJsonObject & json)
{
    jstools::parseJson(json, "FocalLength_mm", FocalLength_mm);

    FocalLengthSpectrum_mm.clear();
    QJsonArray ar;
    jstools::parseJson(json, "FocalLengthSpectrum_mm", ar);
    jstools::readDPairVectorFromArray(ar, FocalLengthSpectrum_mm);
}

QString APFM_ThinLens::printSettingsToString() const
{
    if (FocalLengthSpectrum_mm.empty())
        return QString("F = %0 mm").arg(FocalLength_mm);

    return QString("FocalLength(%0): %1 points, scalar fallback: %2 mm").arg(QChar(0x3bb)).arg(FocalLengthSpectrum_mm.size()).arg(FocalLength_mm);
}

QString APFM_ThinLens::updateRuntimeProperties(int)
{
    _FocalLengthBinned.clear();
    const QString err = checkModel(true);
    if (!err.isEmpty()) return err;

    const AWaveResSettings & WaveSet = APhotonSimHub::getInstance().Settings.WaveSet;
    if (!WaveSet.Enabled || FocalLengthSpectrum_mm.empty()) return "";

    WaveSet.toStandardBins(FocalLengthSpectrum_mm, _FocalLengthBinned, AWaveResSettings::ExpandWithLastValues);
    for (size_t i = 0; i < _FocalLengthBinned.size(); ++i)
    {
        const double f = _FocalLengthBinned[i];
        if (!std::isfinite(f) || f == 0 || (f > 0) != (FocalLengthSpectrum_mm.front().second > 0))
            return QString("Cannot represent the interpolated focal length at %1 nm. Check FocalLengthSpectrum_mm.")
                    .arg(WaveSet.toWavelength(int(i)));
    }
    return "";
}

bool APFM_ThinLens::applyModel(APhotonExchangeData & photonData, int index, int /*linkedToIndex*/)
{
    double * pos = photonData.LocalPosition;
    double * dir = photonData.LocalDirection;
    if (dir[2] == 0) return false;

    // Require a forward crossing of the central plane, including for lateral entry.
    const double distance = -pos[2] / dir[2];
    if (distance <= 0 || !std::isfinite(distance)) return false;

    const auto & lens = AGeometryHub::getConstInstance().PhotonFunctionals[index];
    const TGeoNode * node = std::get<1>(lens);
    const double x = pos[0] + distance * dir[0];
    const double y = pos[1] + distance * dir[1];
    const double point[3] = {x, y, 0};
    if (!node || !node->GetVolume()->GetShape()->Contains(point)) return false;

    // Normal transport resumes at the plane. Account for the incoming path exactly once.
    const AMaterial * material = AMaterialHub::getConstInstance()[std::get<0>(lens)->Material];
    photonData.Time += distance / material->getSpeedOfLight(photonData.WaveIndex);
    pos[0] = x;
    pos[1] = y;
    pos[2] = 0;
    if (x == 0 && y == 0) return true;

    const double f = (photonData.WaveIndex == -1 || _FocalLengthBinned.empty()) ?
                     FocalLength_mm : _FocalLengthBinned[photonData.WaveIndex];

    // Subtract (x/f, y/f) from the slopes relative to the direction of travel.
    // Scale by |f| before normalization to avoid division by a very small focal length.
    const double axial = std::copysign(std::abs(dir[2]), f);
    const double vx = std::abs(f) * dir[0] - axial * x;
    const double vy = std::abs(f) * dir[1] - axial * y;
    const double vz = std::abs(f) * dir[2];
    const double norm = std::hypot(vx, vy, vz);
    if (!std::isfinite(norm) || norm == 0) return false;

    dir[0] = vx / norm;
    dir[1] = vy / norm;
    dir[2] = vz / norm;
    return true;
}

/* Historical ThinLens implementation using auxiliary line intersections.
// !!!*** == 0 to double safe version
bool APFM_ThinLens::applyModel(APhotonExchangeData & photonData, int index, int linkedToIndex)
{
    if (photonData.LocalDirection[2] == 0) return false;

    // transport to central plane
    const double ZatContact = photonData.LocalPosition[2]; // never = 0
    const double travelFactor = fabs( photonData.LocalDirection[2] / ZatContact ); // = 1 over Number of Z-projections of direction unit vector to get to center plane
    const double XatZ0 = photonData.LocalPosition[0] + photonData.LocalDirection[0] / travelFactor;
    const double YatZ0 = photonData.LocalPosition[1] + photonData.LocalDirection[1] / travelFactor;

    photonData.LocalPosition[0] = XatZ0;
    photonData.LocalPosition[1] = YatZ0;
    photonData.LocalPosition[2] = 0;

    TGeoNode * node = std::get<1>(AGeometryHub::getConstInstance().PhotonFunctionals[index]);
    if (node)
    {
        // check is this point inside the lens "aperture"
        bool bInside = node->GetVolume()->GetShape()->Contains(photonData.LocalPosition);
        if (!bInside) return false;
    }

    if (XatZ0 == 0 && YatZ0 == 0) return true; // no direction change in this case

    // get focal length
    double focalLength;
    const AWaveResSettings & WaveSet = APhotonSimHub::getInstance().Settings.WaveSet;
    if (photonData.WaveIndex == -1 || !WaveSet.Enabled) focalLength = FocalLength_mm;
    else focalLength = _FocalLengthBinned[photonData.WaveIndex];

    const double signFocalLength = ( (focalLength > 0) ? 1.0 : -1.0);
    const double signDirection = ( (photonData.LocalDirection[2] > 0) ? 1.0 : -1.0);

    const double travelFactor2f = 0.5 * fabs(photonData.LocalDirection[2]) / focalLength;
    const double XatMinus2f = XatZ0 - photonData.LocalDirection[0] / travelFactor2f;
    const double YatMinus2f = YatZ0 - photonData.LocalDirection[1] / travelFactor2f;

    // first line contains (XatMinus2f, YatMinus2f, 2f) and (0,0,0) points
    // second line contains (XatMinus2f, YatMinus2f, 0) and (0,0,-f) points

    // too many zeros in coefficents, need 2D case
    //ALine3D first({XatMinus2f, YatMinus2f, 2.0*focalLength}, {0,0,0});
    //ALine3D second({XatMinus2f, YatMinus2f, 0}, {0,0,-focalLength});
    //AVector3 crossing;
    //bool ok = first.getIntersect(second, crossing);
    //qDebug() << "ok?" << ok << "crossing" << crossing[0] << crossing[1] << crossing[2];

    // looking for crossing in the plane containing Z axis and vecor (XatMinus2f, YatMinus2f,0)
    const double R = sqrt(XatMinus2f * XatMinus2f + YatMinus2f * YatMinus2f);
    if (R == 0)
    {
        photonData.LocalDirection[0] = -photonData.LocalDirection[0];
        photonData.LocalDirection[1] = -photonData.LocalDirection[1];
        return true;
    }

    ALine2D first({R, -2.0*signDirection*focalLength}, {0,0});
    ALine2D second({R, 0}, {0,signDirection*focalLength});
    AVector2 crossing2D;
    bool ok = first.getIntersect(second, crossing2D);
    //qDebug() << "ok?" << ok << "crossing2D" << crossing2D[0] << crossing2D[1];
        // todo: process not ok case!!!***  seems it cannot appear for allowed conditions
    if (!ok) exit(888);
    AVector3 crossing{crossing2D[0]*XatMinus2f/R, crossing2D[0]*YatMinus2f/R, crossing2D[1]};

    AVector3 newDir = crossing - AVector3{XatZ0, YatZ0, 0};
    newDir.toUnitVector();

    photonData.LocalDirection[0] = signFocalLength * newDir[0];
    photonData.LocalDirection[1] = signFocalLength * newDir[1];
    photonData.LocalDirection[2] = signFocalLength * newDir[2];

    return true;
}
*/

// ---

QString APFM_Filter::checkModel(bool checkReadyForRun) const
{
    // Undefined wavelengths can use the scalar even in spectral mode.
    if (!std::isfinite(GrayTransmission) || GrayTransmission < 0 || GrayTransmission > 1.0)
        return QString("GrayTransmission must be between 0 and 1. Received %1.").arg(GrayTransmission, 0, 'g', 16);
    if (!checkReadyForRun || Gray || !APhotonSimHub::getInstance().Settings.WaveSet.Enabled) return "";

    if (TransmissionSpectrum.empty())
        return "TransmissionSpectrum is empty. Load a transmission spectrum or select Gray filter for wavelength-resolved simulation.";

    return checkSpectrum(TransmissionSpectrum);
}

QString APFM_Filter::checkSpectrum(const std::vector<std::pair<double,double>> & spectrum)
{
    for (size_t i = 0; i < spectrum.size(); ++i)
    {
        const auto & p = spectrum[i];
        if (!std::isfinite(p.first))
            return QString("TransmissionSpectrum entry %1 requires a finite wavelength in nm.").arg(i + 1);
        if (i > 0 && p.first <= spectrum[i-1].first)
            return QString("TransmissionSpectrum wavelengths must increase strictly. Entry %1 (%2 nm) follows entry %3 (%4 nm).")
                    .arg(i + 1).arg(p.first, 0, 'g', 17).arg(i).arg(spectrum[i-1].first, 0, 'g', 17);
        if (!std::isfinite(p.second) || p.second < 0 || p.second > 1.0)
            return QString("TransmissionSpectrum entry %1 at %2 nm has transmission %3, outside the allowed range [0, 1].")
                    .arg(i + 1).arg(p.first).arg(p.second, 0, 'g', 16);
    }
    return "";
}

void APFM_Filter::writeSettingsToJson(QJsonObject & json) const
{
    json["Gray"] = Gray;
    json["GrayTransmission"] = GrayTransmission;

    QJsonArray ar;
    jstools::writeDPairVectorToArray(TransmissionSpectrum, ar);
    json["TransmissionSpectrum"] = ar;
}

void APFM_Filter::readSettingsFromJson(const QJsonObject & json)
{
    jstools::parseJson(json, "Gray", Gray);
    jstools::parseJson(json, "GrayTransmission", GrayTransmission);

    TransmissionSpectrum.clear();
    QJsonArray ar;
    jstools::parseJson(json, "TransmissionSpectrum", ar);
    jstools::readDPairVectorFromArray(ar, TransmissionSpectrum);
}

QString APFM_Filter::printSettingsToString() const
{
    if (Gray)
        return QString("Gray filter with T = %0").arg(GrayTransmission);

    return QString("Transmission(%0): %1 points, scalar fallback: %2").arg(QChar(0x3bb)).arg(TransmissionSpectrum.size()).arg(GrayTransmission);
}

QString APFM_Filter::updateRuntimeProperties(int)
{
    _TransmissionBinned.clear();
    const QString err = checkModel(true);
    if (!err.isEmpty()) return err;

    const AWaveResSettings & WaveSet = APhotonSimHub::getInstance().Settings.WaveSet;
    if (Gray || !WaveSet.Enabled) return "";

    WaveSet.toStandardBins(TransmissionSpectrum, _TransmissionBinned, AWaveResSettings::ExpandWithZero);
    return "";
}

bool APFM_Filter::applyModel(APhotonExchangeData & photonData, int , int)
{
    double Trans;
    if (Gray || photonData.WaveIndex == -1) Trans = GrayTransmission;
    else Trans = _TransmissionBinned[photonData.WaveIndex];

    return (ARandomHub::getInstance().uniform() < Trans);
}

// ---
