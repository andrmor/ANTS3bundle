#include "ametalinterfacerule.h"
#include "amaterialhub.h"
#include "amaterial.h"
#include "aphoton.h"
#include "aphotonstatistics.h"
#include "arandomhub.h"

#include <QDebug>
#include <QJsonObject>

#include <cmath>

AMetalInterfaceRule::AMetalInterfaceRule(int MatFrom, int MatTo)
    : AInterfaceRule(MatFrom, MatTo)
{
    SurfaceSettings.Model = ASurfaceSettings::Polished;
}

QString AMetalInterfaceRule::getReportLine() const
{
    QString s;
    s += "n = " + QString::number(RealN) + "  ";
    s += "k = " + QString::number(std::abs(ImaginaryN));
    return s;
}

QString AMetalInterfaceRule::getLongReportLine() const
{
    QString s = "--> Dielectric to metal <--\n";
    s += "Refractive index of metal:\n";
    s += QString("  real: %1\n").arg(RealN);
    s += QString("  extinction coefficient k: %1").arg(std::abs(ImaginaryN));
    return s;
}

QString AMetalInterfaceRule::getDescription() const
{
    QString txt = "Reflection from an opaque metallic surface is calculated using the Fresnel equations for unpolarized light.\n"
                  "The supplied metal refractive index is n + i*k, with n > 0. Either sign of k is accepted; its absolute value is used.\n"
                  "The supplied n and k are independent of wavelength; the incident material's refractive index may depend on wavelength.\n"
                  "Photons that are not reflected are absorbed at the interface.\n"
                  "A rough surface can be configured.";
    return txt;
}

void AMetalInterfaceRule::doWriteToJson(QJsonObject & json) const
{
    json["RealN"]  = RealN;
    json["ImaginaryN"]  = std::abs(ImaginaryN);
}

bool AMetalInterfaceRule::doReadFromJson(const QJsonObject & json)
{
    const QJsonValue n = json.value("RealN");
    const QJsonValue k = json.value("ImaginaryN");
    if (!n.isDouble() || !k.isDouble()) return false;
    RealN = n.toDouble();
    ImaginaryN = std::abs(k.toDouble());
    return true;
}

QString AMetalInterfaceRule::doCheckOverrideData()
{
    if (!AMaterial::isValidMetalIndex(RealN, ImaginaryN))
        return "Metal refractive index requires finite n > 0 and finite extinction coefficient k";
    ImaginaryN = std::abs(ImaginaryN);
    return "";
}

AInterfaceRule::EInterfaceRuleResult AMetalInterfaceRule::calculate(APhoton * photon, const double * globalNormal)
{
tryAgainLabel:
    double cosTheta = 0;
    if (SurfaceSettings.isPolished())
        for (int i = 0; i < 3; i++) cosTheta += photon->v[i] * globalNormal[i];
    else
    {
        calculateLocalNormal(globalNormal, photon->v);
        for (int i = 0; i < 3; i++) cosTheta += photon->v[i] * LocalNormal[i];
    }
    const double reflCoeff = calculateReflectivity(cosTheta, RealN, ImaginaryN, photon->waveIndex);

    if (!(RandomHub.uniform() < reflCoeff))
    {
        //Absorption
        //qDebug() << "Override: Loss on metal";
        Status = Absorption;
        return Absorbed;
    }

    //else specular reflection --> rotating the vector: K = K - 2*(NK)*N
    double NK = 0;
    if (SurfaceSettings.isPolished())
    {
        for (int i = 0; i < 3; i++) NK += photon->v[i] * globalNormal[i];
        for (int i = 0; i < 3; i++) photon->v[i] -= 2.0 * NK * globalNormal[i];
        Status = SpikeReflection;
    }
    else
    {
        for (int i = 0; i < 3; i++) NK += photon->v[i] * LocalNormal[i];
        for (int i = 0; i < 3; i++) photon->v[i] -= 2.0 * NK * LocalNormal[i];

        double GNK = 0;
        for (int i = 0; i < 3; i++) GNK += photon->v[i] * globalNormal[i];
        if (GNK > 0) //back only in respect to the local normal but actually forward considering global one
        {
            //qDebug() << "Rule result is 'Back', but direction is actually 'Forward' --> re-running the rule";
            goto tryAgainLabel;
        }

        Status = LobeReflection;
    }

    return Back;
}

double AMetalInterfaceRule::calculateReflectivity(double CosTheta, double RealN, double ImaginaryN, int waveIndex)
{
    const AMaterialHub & MatHub = AMaterialHub::getConstInstance();
    const double nFrom = MatHub[MatFrom]->getRefractiveIndex(waveIndex);
    return AMaterial::calculateMetalReflectivity(CosTheta, nFrom, {RealN, ImaginaryN});
}
