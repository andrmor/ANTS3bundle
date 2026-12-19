#include "as1generator.h"
#include "aphotonsimhub.h"
#include "aphotonsimsettings.h"
#include "ageometryhub.h"
#include "aphotontracer.h"
#include "aphoton.h"
#include "aphotongenerator.h"
#include "amaterialhub.h"
#include "adeporecord.h"
#include "alightsensorevent.h"

#include <QDebug>

#include "TGeoManager.h"
#include "TGeoNavigator.h"
#include "TGeoVolume.h"
#include "TGeoMaterial.h"

AS1Generator::AS1Generator(APhotonGenerator & photonGenerator, APhotonTracer & photonTracer, ALightSensorEvent & event) :
    PhotonGenerator(photonGenerator),
    PhotonTracer(photonTracer),
    SimSet(APhotonSimHub::getConstInstance().Settings),
    MatHub(AMaterialHub::getConstInstance()),
    Event(event) {}

bool AS1Generator::generateFromDeposition(ADepoRecord & rec)
{
    const double photonYield = MatHub.getS1PhotonYield(rec.MatIndex, rec.Particle);
    const double fanoS1      = MatHub.getS1FanoFactor(rec.MatIndex);

    double meanPhotons = rec.Energy * photonYield;
    int numPhotons;
    if (!PhotonGenerator.sampleFromMean(meanPhotons, fanoS1, numPhotons,
                                        APhotonGenerator::Multiplicity::PrimaryPhotons, rec.MatIndex)) return false;

    if (SimSet.OptSet.TracingMode == APhotOptSettings::LRF)
    {
        Event.generateHitsForLrfMode(numPhotons, rec.Pos.data());
        return true;
    }

    generatePhotons(rec.Pos.data(), rec.Time, numPhotons, rec.MatIndex);
    return true;
}

void AS1Generator::generateFromBomb(const double * position, double time, int photons)
{
    if (SimSet.OptSet.TracingMode == APhotOptSettings::LRF)
    {
        Event.generateHitsForLrfMode(photons, position);
        return;
    }

    AGeometryHub & geometry = AGeometryHub::getInstance();
    TGeoNavigator * navigator = geometry.GeoManager->GetCurrentNavigator();
    TGeoNode * node = navigator->FindNode(position[0], position[1], position[2]);
    int material;
    if (node) material = node->GetVolume()->GetMaterial()->GetIndex();
    else
    {
        material = geometry.Top->GetMaterial()->GetIndex();
        qWarning() << "Node not found when generating photons, using material of the world";
    }

    generatePhotons(position, time, photons, material);
}

void AS1Generator::generatePhotons(const double * position, double time, int photons, int material)
{
    APhoton photon;
    for (int i = 0; i < 3; i++) photon.r[i] = position[i];

    for (int i = 0; i < photons; ++i)
    {
        PhotonGenerator.generateDirection(photon);
        PhotonGenerator.generateWave(photon, material);
        photon.time = time;
        PhotonGenerator.generateTime(photon, material);

        PhotonTracer.tracePhoton(photon);
    }
}
