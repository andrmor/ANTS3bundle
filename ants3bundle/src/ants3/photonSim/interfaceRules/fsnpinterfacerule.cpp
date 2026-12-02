#include "fsnpinterfacerule.h"
#include "aphoton.h"
#include "amaterial.h"
#include "amaterialhub.h"
#include "aphotonstatistics.h"
#include "arandomhub.h"

#include <QJsonObject>

#include <cmath>

#include "TMath.h"
//#include "TRandom2.h"

AInterfaceRule::EInterfaceRuleResult FsnpInterfaceRule::calculate(APhoton * Photon, const double * NormalVector)
{
  // Angular reflectance: fraction of light reflected at the interface bewteen
  // medium 1 and medium 2 assuming non-polarized incident light:
  // ==> Incident light goes from medium 1 (n1) into medium 2 (n2).
  // ==> cos(0): perpendicular to the surface.
  // ==> cos(Pi/2): grazing/parallel to the surface.
  // NOTE that even if the incident light is not polarized (equal amounts of s-
  // and p-), the reflected light may be polarized because different percentages
  // of s-(perpendicular) and p-(parallel) polarized waves are/may be reflected.

  //refractive indexes of materials before and after the interface
  const AMaterialHub & MatHub = AMaterialHub::getConstInstance();
  double n1 = MatHub[MatFrom]->getRefractiveIndex(Photon->waveIndex);
  double n2 = MatHub[MatTo]->getRefractiveIndex(Photon->waveIndex);

  //angle of incidence
  double cos1 = 0;
  for (int i=0; i<3; i++)
     cos1 += NormalVector[i]*Photon->v[i];

  //Calculating reflection probability
  double fresnelUnpolarR;
  double sin1sqr = 1.0 - cos1*cos1;
  double nsqr = n2/n1; nsqr *= nsqr;
  if (n1 == n2) // no Fresnel reflection, including at grazing incidence
    fresnelUnpolarR = 0.0;
  else if (sin1sqr > nsqr)
    fresnelUnpolarR = 1.0;
  else
    {
      double f1 = nsqr * cos1;
      double f2 = TMath::Sqrt( nsqr - sin1sqr );
      // p-polarized
      double Rp12 = (f1-f2) / (f1+f2); Rp12 *= Rp12;
      // s-polarized
      double Rs12 = (cos1-f2) / (cos1+f2); Rs12 *= Rs12;

      fresnelUnpolarR = 0.5 * (Rp12+Rs12);
    }

//  if random[0,1]<fresnelUnpolarR do specular reflection
  if (RandomHub.uniform() < fresnelUnpolarR)
    {
      //qDebug()<<"Override: specular reflection";
        //rotating the vector: K = K - 2*(NK)*N
      Photon->v[0] -= 2.0*cos1*NormalVector[0]; Photon->v[1] -= 2.0*cos1*NormalVector[1]; Photon->v[2] -= 2.0*cos1*NormalVector[2];
      Status = SpikeReflection;
      return Back;
    }

// if random[0,1]>albedo kill photon else do diffuse reflection
  if (RandomHub.uniform() > Albedo)
    {
      //qDebug()<<"Override: absorption";
      Status = Absorption;
      return Absorbed;
    }

  //qDebug() << "Override: Lambertian scattering";
  double norm2;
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

QString FsnpInterfaceRule::getReportLine() const
{
    return QString("Albedo %1").arg(Albedo);
}

QString FsnpInterfaceRule::getLongReportLine() const
{
    QString s = "--> FSNP <--\n";
    s += QString("Albedo: %1").arg(Albedo);
    return s;
}

QString FsnpInterfaceRule::getDescription() const
{
    QString txt = "The probability of specular reflection is calculated using the Fresnel equations for unpolarized light.\n"
                  "Photons that are not specularly reflected are either scattered backward (Lambertian distribution)\n"
                  "with probability Albedo or absorbed with probability 1 - Albedo.\n"
                  "No photons are transmitted through the interface.\n"
                  "\n"
                  "This interface rule cannot be configured with rough surface.";
    return txt;
}

void FsnpInterfaceRule::doWriteToJson(QJsonObject & json) const
{
    json["Albedo"] = Albedo;
}

bool FsnpInterfaceRule::doReadFromJson(const QJsonObject & json)
{
    const QJsonValue value = json.value("Albedo");
    if (!value.isDouble()) return false;
    Albedo = value.toDouble();
    return true;
}

QString FsnpInterfaceRule::doCheckOverrideData()
{
    if (!std::isfinite(Albedo) || Albedo < 0 || Albedo > 1.0) return "Albedo should be finite and within [0, 1.0]";
    return "";
}
