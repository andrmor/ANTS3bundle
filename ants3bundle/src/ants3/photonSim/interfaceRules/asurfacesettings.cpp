#include "asurfacesettings.h"
#include "ajsontools.h"
#include "aerrorhub.h"

#include <QJsonObject>
#include <QJsonArray>
#include <cmath>

QString ASurfaceSettings::validate() const
{
    switch (Model)
    {
    case Polished: break;
    case Glisur:
        if (!std::isfinite(Polish) || Polish < 0.0 || Polish > 1.0)
            return "Polish must be finite and within [0, 1]";
        break;
    case Unified:
        if (!std::isfinite(SigmaAlpha) || SigmaAlpha < 0.0)
            return "SigmaAlpha must be finite and nonnegative (radians)";
        break;
    case CustomNormal:
        if (const char * err = ACustomNormalSampler::validate(NormalDeviation)) return QString::fromLatin1(err);
        break;
    default: return "Unknown optical surface model";
    }
    return "";
}

QString ASurfaceSettings::checkRuntimeData()
{
    NormalSampler.clear();
    const QString err = validate();
    if (!err.isEmpty()) return err;
    if (Model == CustomNormal)
        if (const char * error = NormalSampler.configure(NormalDeviation)) return QString::fromLatin1(error);
    return "";
}

QString ASurfaceSettings::getDescription() const
{
    QString txt;
    switch (Model)
    {
    case Polished:
        txt = "Polished surface:\nThe global surface normal is used for photon tracing.";
        break;
    case Glisur:
        txt = "Glisur (Geant4):\n"
              "Polish ranges from 0 (maximum roughness) to 1 (perfectly polished).\n"
              "A random vector sampled uniformly inside a sphere of radius (1 - polish) "
              "is added to the global normal and the resulting vector is normalized.";
        break;
    case Unified:
        txt = "Unified surface-normal model (Geant4):\n"
              "Microfacet normals have a Gaussian angular dependence weighted by the solid-angle factor sin(alpha).\n"
              "Alpha is the angle between the microfacet and global normals, from 0 to pi/2.\n"
              "Sigma alpha, in radians, is the standard deviation of the underlying Gaussian. "
              "Zero gives the polished limit. This surface model is distinct from the Unified interface rule.";
        break;
    case CustomNormal:
        txt = "Custom normal:\n"
              "Load a two-column text file: angle between normals and relative probability density.\n"
              "Select degrees or radians before loading. Angles must be strictly increasing within 0 to 90 degrees (pi/2 radians).\n"
              "Densities must be nonnegative and have a positive integral. The density is linearly interpolated "
              "between points and zero outside the supplied range. Normalization is automatic.\n"
              "The supplied polar-angle density must already account for the solid-angle dependence.";
        break;
    }
    if (Model == Unified || Model == CustomNormal)
        txt += "\n\nVisible-area correction (recommended):\n"
               "The probability of selecting a microfacet is weighted by its projected area perpendicular to the photon direction. "
               "This does not model masking or shadowing. See arXiv:2503.11567.";
    if (isRough())
        txt += "\n\nPhotons refracted towards the interface relative to the global normal can be absorbed "
               "using the corresponding checkbox. Otherwise dielectric transmission continues, and the photon "
               "may encounter the interface from the opposite side. The standalone tester uses the same rule settings "
               "with exchanged materials for such reverse interactions; native tracing uses the actual reverse rule.";
    return txt;
}

void ASurfaceSettings::writeToJson(QJsonObject & json) const
{
    json["KillPhotonsRefractedBackward"] = KillPhotonsRefractedBackward;
    json["OrientationProbabilityCorrection"] = OrientationProbabilityCorrection;
    // Preserve inexpensive inactive settings so users can switch models.
    json["Polish"] = Polish;
    json["SigmaAlpha"] = SigmaAlpha;
    QJsonArray ar;
    jstools::writeDPairVectorToArray(NormalDeviation, ar);
    json["NormalDeviation"] = ar;

    QString str;
    switch (Model)
    {
    default:
    case Polished: str = "Polished"; break;
    case Glisur: str = "Glisur"; break;
    case Unified: str = "Unified"; break;
    case CustomNormal: str = "CustomNormal"; break;
    }
    json["Model"] = str;
}

bool ASurfaceSettings::readFromJson(const QJsonObject & json)
{
    // Transactional read: preserve typed inactive values; validate only active settings.
    ASurfaceSettings loaded = *this;
    loaded.NormalSampler.clear();
    auto fail = [](const QString & msg) { AErrorHub::addQError("SurfaceProperties: " + msg); return false; };
    if (json.contains("Model"))
    {
        const QString str = json.value("Model").toString();
        if      (str == "Polished") loaded.Model = Polished;
        else if (str == "Glisur") loaded.Model = Glisur;
        else if (str == "Unified") loaded.Model = Unified;
        else if (str == "CustomNormal") loaded.Model = CustomNormal;
        else return fail("Unknown optical surface model (expected a recognized string)");
    }
    auto readDouble = [&](const char * key, double & value, bool active)
    {
        if (!json.contains(key)) return true;
        const QJsonValue v = json.value(key);
        if (!v.isDouble()) return active ? fail(QString(key) + " must be a number") : true;
        value = v.toDouble();
        return true;
    };
    auto readBool = [&](const char * key, bool & value, bool active)
    {
        if (!json.contains(key)) return true;
        const QJsonValue v = json.value(key);
        if (!v.isBool()) return active ? fail(QString(key) + " must be a boolean") : true;
        value = v.toBool();
        return true;
    };
    if (!readDouble("Polish", loaded.Polish, loaded.Model == Glisur)) return false;
    if (!readDouble("SigmaAlpha", loaded.SigmaAlpha, loaded.Model == Unified)) return false;
    if (!readBool("OrientationProbabilityCorrection", loaded.OrientationProbabilityCorrection,
                  loaded.Model == Unified || loaded.Model == CustomNormal)) return false;
    if (!readBool("KillPhotonsRefractedBackward", loaded.KillPhotonsRefractedBackward, loaded.isRough())) return false;
    if (json.contains("NormalDeviation"))
    {
        const QJsonValue v = json.value("NormalDeviation");
        bool validType = v.isArray();
        std::vector<std::pair<double,double>> data;
        if (validType)
        {
            const QJsonArray rows = v.toArray();
            for (const QJsonValue row : rows)
            {
                const QJsonArray pair = row.toArray();
                if (pair.size() != 2 || !pair[0].isDouble() || !pair[1].isDouble())
                {
                    validType = false;
                    break;
                }
                data.push_back({pair[0].toDouble(), pair[1].toDouble()});
            }
        }
        if (validType) loaded.NormalDeviation.swap(data);
        else if (loaded.Model == CustomNormal) return fail("NormalDeviation must contain pairs of numbers [angle, density]");
    }
    const QString err = loaded.validate();
    if (!err.isEmpty()) return fail(err);
    *this = std::move(loaded);
    return true;
}
