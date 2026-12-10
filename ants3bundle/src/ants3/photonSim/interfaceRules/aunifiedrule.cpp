#include "aunifiedrule.h"
#include "aphoton.h"
#include "amaterial.h"
#include "amaterialhub.h"
#include "arandomhub.h"
#include "aerrorhub.h"

#include <QJsonObject>

#include <algorithm>
#include <cmath>

namespace
{
    constexpr double ProbabilityTolerance = 1.0e-9;

    bool validProbability(double value)
    {
        return std::isfinite(value) && value >= 0.0 && value <= 1.0;
    }

    double dot(const double * a, const double * b)
    {
        return a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
    }

    void specularReflection(APhoton * photon, const double * normal)
    {
        const double twiceNK = 2.0 * dot(photon->v, normal);
        for (int i = 0; i < 3; ++i) photon->v[i] -= twiceNK * normal[i];
    }
}

AUnifiedRule::AUnifiedRule(int MatFrom, int MatTo) : AInterfaceRule(MatFrom, MatTo)
{
    SurfaceSettings.Model = ASurfaceSettings::Unified;
}

AInterfaceRule::EInterfaceRuleResult AUnifiedRule::calculate(APhoton * photon, const double * globalNormal)
{
    if (OpaqueReflector)
    {
        // Macroscopic reflectivity: one survival trial for the entire encounter.
        if (RandomHub.uniform() >= Reflectivity)
        {
            Status = Absorption;
            return Absorbed;
        }
        return reflect(photon, globalNormal);
    }

    calculateLocalNormal(globalNormal, photon->v);
    const double cos1 = std::clamp(dot(photon->v, LocalNormal), 0.0, 1.0);
    const AMaterialHub & matHub = AMaterialHub::getConstInstance();
    const double nFrom = matHub[MatFrom]->getRefractiveIndex(photon->waveIndex);
    if (!matHub[MatTo]->Dielectric)
    {
        const double probability = AMaterial::calculateMetalReflectivity(cos1, nFrom,
                                      matHub[MatTo]->getComplexRefractiveIndex(photon->waveIndex));
        if (RandomHub.uniform() < probability) return reflect(photon, globalNormal);
        Status = Absorption;
        return Absorbed;
    }

    const double nTo = matHub[MatTo]->getRefractiveIndex(photon->waveIndex);
    // Identical indices: no reflection or direction change, including at grazing incidence.
    if (nFrom == nTo)
    {
        Status = Transmission;
        return Forward;
    }

    const double ratio = nFrom / nTo;
    const double sin2 = ratio * std::sqrt((1.0 - cos1) * (1.0 + cos1));
    // Use the very same local normal and transmitted cosine for Fresnel and Snell.
    if (sin2 >= 1.0) return reflect(photon, globalNormal);
    const double cos2 = std::sqrt((1.0 - sin2) * (1.0 + sin2));
    const double rs = (nFrom*cos1 - nTo*cos2) / (nFrom*cos1 + nTo*cos2);
    const double rp = (nFrom*cos2 - nTo*cos1) / (nFrom*cos2 + nTo*cos1);
    const double probability = std::clamp(0.5 * (rs*rs + rp*rp), 0.0, 1.0);
    if (RandomHub.uniform() < probability) return reflect(photon, globalNormal);

    const double tmp = ratio * cos1 - cos2;
    for (int i = 0; i < 3; ++i) photon->v[i] = ratio * photon->v[i] - tmp * LocalNormal[i];
    Status = Transmission;
    return Forward;
}

AInterfaceRule::EInterfaceRuleResult AUnifiedRule::reflect(APhoton * photon, const double * globalNormal)
{
    // Normalize the accepted near-unit sum. Order the cumulative thresholds so
    // zero-weight trailing components cannot acquire a rounding-error interval.
    const double spikeEnd = Cspec;
    const double backEnd = spikeEnd + Cback;
    const double diffuseEnd = backEnd + Cdiflobe;
    const double sum = diffuseEnd + Cspeclobe;
    const double choice = RandomHub.uniform();
    if (choice < spikeEnd / sum)
    {
        specularReflection(photon, globalNormal);
        Status = SpikeReflection;
    }
    else if (choice < backEnd / sum)
    {
        for (int i = 0; i < 3; ++i) photon->v[i] = -photon->v[i];
        Status = BackscatterSpikeReflection;
    }
    else if (choice < diffuseEnd / sum)
    {
        double norm2;
        do
        {
            photon->generateRandomDir();
            for (int i = 0; i < 3; ++i) photon->v[i] -= globalNormal[i];
            norm2 = dot(photon->v, photon->v);
        }
        while (norm2 < 0.000001);
        const double inverseNorm = 1.0 / std::sqrt(norm2);
        for (int i = 0; i < 3; ++i) photon->v[i] *= inverseNorm;
        Status = LambertianReflection;
    }
    else
    {
        // Fresnel mode already sampled the normal used in the reflection decision.
        if (OpaqueReflector) calculateLocalNormal(globalNormal, photon->v);
        specularReflection(photon, LocalNormal);
        Status = LobeReflection;
        if (OpaqueReflector)
        {
            // Retain the selected lobe and do not repeat the survival trial.
            // Fresnel mode instead delegates retries to the common photon tracer.
            while (dot(photon->v, globalNormal) > 0.0)
            {
                calculateLocalNormal(globalNormal, photon->v);
                specularReflection(photon, LocalNormal);
            }
        }
    }
    return Back;
}

QString AUnifiedRule::getReportLine() const
{
    return "Unified";
}

QString AUnifiedRule::getLongReportLine() const
{
    QString str = QString("Unified model\n") +
                  "Reflection fractions:\n" +
                  "  specular spike:    " + QString::number(Cspec) + "\n" +
                  "  specular lobe:     " + QString::number(Cspeclobe) + "\n" +
                  "  diffuse lobe:      " + QString::number(Cdiflobe) + "\n" +
                  "  backscatter spike: " + QString::number(Cback);

    if (OpaqueReflector)
        str += "\n\nOpaque reflector: reflectivity " + QString::number(Reflectivity);
    else
        str += "\n\nFresnel reflection probability";
    return str;
}

QString AUnifiedRule::getDescription() const
{
    return "Fresnel mode: the reflection probability is calculated using the local surface normal. "
           "The same normal is used for specular lobe reflection or Snell refraction. "
           "Total internal reflection is treated as reflection; nonreflected photons at a metallic destination are absorbed.\n\n"
           "On reflection, one of four mechanisms is selected using the relative coefficients (sum = 1):\n"
           "Specular spike: mirror reflection on the global surface.\n"
           "Specular lobe: mirror reflection on a sampled microfacet.\n"
           "Diffuse lobe: Lambertian reflection relative to the global normal.\n"
           "Backscatter spike: reversal of the incident direction.\n\n"
           "Opaque reflector mode: reflectivity is the probability of reflection at the entire interface encounter, "
           "independent of refractive indices, incidence angle and wavelength. The remaining photons are absorbed; "
           "there is no transmission. If a specular lobe reflection needs further microfacet interactions, "
           "neither the survival trial nor the reflection component is selected again.";
}

void AUnifiedRule::doWriteToJson(QJsonObject &json) const
{
    json["Cspec"]     = Cspec;
    json["Cspeclobe"] = Cspeclobe;
    json["Cdiflobe"]  = Cdiflobe;
    json["Cback"]     = Cback;

    QJsonObject js;
    js["Enabled"] = OpaqueReflector;
    js["Reflectivity"] = Reflectivity;
    json["OpaqueReflector"] = js;
}

bool AUnifiedRule::doReadFromJson(const QJsonObject & json)
{
    auto fail = [](const QString & message)
    {
        AErrorHub::addQError("Unified: " + message);
        return false;
    };
    auto readDouble = [&](const QJsonObject & object, const char * key, double & value, bool active)
    {
        if (!object.contains(key)) return true;
        const QJsonValue v = object.value(key);
        if (!v.isDouble() || !std::isfinite(v.toDouble()))
        {
            if (active) return fail(QString(key) + " must be a finite number");
            AErrorHub::addQWarning("Unified: " + QString(key) + " is invalid and inactive; reset to default.");
            return true;
        }
        value = v.toDouble();
        return true;
    };

    Cspec = 0.0;
    Cspeclobe = 1.0;
    Cdiflobe = Cback = 0.0;
    OpaqueReflector = false;
    Reflectivity = 0.5;
    if (!readDouble(json, "Cspec", Cspec, true) || !readDouble(json, "Cspeclobe", Cspeclobe, true) ||
        !readDouble(json, "Cdiflobe", Cdiflobe, true) || !readDouble(json, "Cback", Cback, true)) return false;

    if (json.contains("OpaqueReflector"))
    {
        if (json.contains("OverrideFresnel")) return fail("Both OpaqueReflector and legacy OverrideFresnel are present");
        const QJsonValue value = json.value("OpaqueReflector");
        if (!value.isObject()) return fail("OpaqueReflector must be an object");
        const QJsonObject js = value.toObject();
        if (!js.value("Enabled").isBool()) return fail("OpaqueReflector.Enabled must be a Boolean");
        OpaqueReflector = js.value("Enabled").toBool();
        if (OpaqueReflector && !js.contains("Reflectivity")) return fail("OpaqueReflector.Reflectivity is missing");
        if (!readDouble(js, "Reflectivity", Reflectivity, OpaqueReflector)) return false;
    }
    else if (json.contains("OverrideFresnel"))
    {
        const QJsonValue value = json.value("OverrideFresnel");
        if (!value.isObject()) return fail("Legacy OverrideFresnel must be an object");
        const QJsonObject js = value.toObject();
        if (js.contains("Enabled") && !js.value("Enabled").isBool()) return fail("Legacy OverrideFresnel.Enabled must be a Boolean");
        OpaqueReflector = js.value("Enabled").toBool(false);
        if (!readDouble(js, "ReflectionOverride", Reflectivity, OpaqueReflector)) return false;
        if (OpaqueReflector)
        {
            double absorption = 0.05; // historical default
            if (!readDouble(js, "AbsorptionOverride", absorption, true)) return false;
            if (!validProbability(absorption) || !validProbability(Reflectivity))
                return fail("Legacy absorption and reflection probabilities must be within [0, 1]");
            if (std::abs(absorption + Reflectivity - 1.0) > ProbabilityTolerance)
                return fail("Legacy OverrideFresnel requires absorption plus reflection equal to 1; partially transmitting overrides are no longer supported. Choose Fresnel or an opaque reflector explicitly.");
            if (isRoughSurface() && Cspeclobe > 0.0 && Reflectivity > 0.0)
                AErrorHub::addQWarning("Unified: migrated legacy rough opaque override. Reflectivity is now a macroscopic probability; "
                                       "microfacet retries no longer repeat the absorption or reflection-component selection. Revalidate calibrated results.");
        }
    }

    const QString error = doCheckOverrideData();
    if (!error.isEmpty()) return fail(error);
    if (!OpaqueReflector && !validProbability(Reflectivity))
        AErrorHub::addQWarning("Unified: inactive reflectivity is outside [0, 1]; value retained.");
    return true;
}

QString AUnifiedRule::doCheckOverrideData()
{
    if (!validProbability(Cspec) || !validProbability(Cspeclobe) ||
        !validProbability(Cdiflobe) || !validProbability(Cback))
        return "Each reflection component must be finite and within [0, 1]";
    if (std::abs(Cspec + Cspeclobe + Cdiflobe + Cback - 1.0) > ProbabilityTolerance)
        return "Sum of reflection components must be unity";
    if (OpaqueReflector && !validProbability(Reflectivity))
        return "Opaque reflector reflectivity must be finite and within [0, 1]";
    return "";
}
