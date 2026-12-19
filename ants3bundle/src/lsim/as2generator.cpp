#include "as2generator.h"
#include "aphotontracer.h"
#include "aphoton.h"
#include "aphotonsimhub.h"
#include "aphotonsimsettings.h"
#include "arandomhub.h"
#include "amaterialhub.h"
#include "amaterial.h"
#include "ageometryhub.h"
#include "adeporecord.h"
#include "aphotongenerator.h"
#include "alightsensorevent.h"

#include "aerrorhub.h"

#include <cmath>

#include "TGeoManager.h"

AS2Generator::AS2Generator(APhotonGenerator & photonGenerator, APhotonTracer & photonTracer, ALightSensorEvent &event) :
    PhotonGenerator (photonGenerator),
    PhotonTracer(photonTracer),
    SimSet(APhotonSimHub::getConstInstance().Settings),
    RandomHub(ARandomHub::getInstance()),
    MatHub(AMaterialHub::getConstInstance()),
    GeoManager(AGeometryHub::getInstance().GeoManager),
    Event(event) {}

bool AS2Generator::generateFromDeposition(ADepoRecord & rec)
{
    const double w = MatHub[rec.MatIndex]->W;
    if (w == 0) return true;

    int electrons;
    if (!PhotonGenerator.sampleFromMean(rec.Energy / w, 1.0, electrons,
                                        APhotonGenerator::Multiplicity::IonizationElectrons, rec.MatIndex)) return false;
    if (electrons == 0) return true;

    const bool lrf = SimSet.OptSet.TracingMode == APhotOptSettings::LRF;
    Drift common{{rec.Pos[0], rec.Pos[1], rec.Pos[2]}, rec.Time};
    const Result result = drift(common, lrf ? Mode::Direct : Mode::Shared);
    if (result == Result::Error) return false;
    if (result == Result::Lost) return true;
    if (result == Result::Arrived) return emitLight(common, electrons, lrf ? rec.Pos.data() : nullptr);

    // Share the trajectory up to the first medium with transverse diffusion.
    for (int i = 0; i < electrons; ++i)
    {
        Drift electron = common;
        const Result status = drift(electron, Mode::Individual);
        if (status == Result::Error) return false;
        if (status == Result::Arrived && !emitLight(electron, 1, nullptr)) return false;
    }
    return true;
}

bool AS2Generator::generateFromBomb(const double * position, double time, int photons)
{
    Drift bomb{{position[0], position[1], position[2]}, time};
    const Result result = drift(bomb, Mode::Direct);
    if (result == Result::Error) return false;
    if (result == Result::Lost) return true;
    return generatePhotons(bomb, bomb.time, photons);
}

AS2Generator::Result AS2Generator::drift(Drift & state, Mode mode)
{
    GeoManager->SetCurrentDirection(0, 0, 1.0);
    GeoManager->SetCurrentPoint(state.pos);
    if (!GeoManager->FindNode()) return Result::Lost;

    // Protect against stalled navigation without limiting ordinary layered geometries.
    for (int step = 0; step < 100000; ++step)
    {
        auto * volume = GeoManager->GetCurrentVolume();
        const int material = volume->GetMaterial()->GetIndex();
        double speed = MatHub.getDriftSpeed(material);
        if (speed == 0) return Result::Lost;
        if (volume->GetTitle()[0] == '2')
        {
            state.material = material;
            GeoManager->FindNextBoundary();
            state.span = GeoManager->GetStep();
            if (std::isfinite(state.span) && state.span > 0) return Result::Arrived;
            AErrorHub::addError("Invalid secondary scintillator extent along +Z. Check the geometry.");
            return Result::Error;
        }

        const bool transverse = mode != Mode::Direct && MatHub[material]->ElDiffusionT > 0;
        if (transverse && mode == Mode::Shared) return Result::Split;

        GeoManager->FindNextBoundaryAndStep();
        double distance = GeoManager->GetStep();
        if (mode != Mode::Direct)
        {
            const double sigma = MatHub.getDiffusionSigmaTime(material, distance);
            state.timeVariance += sigma * sigma;
            if (!std::isfinite(state.timeVariance))
            {
                AErrorHub::addError("Invalid diffusion time spread. Check diffusion and drift speed.");
                return Result::Error;
            }
        }
        if (transverse)
        {
            // Sample once for the nominal segment. Re-intersect from the displaced
            // start to account for curved surfaces, without resampling diffusion.
            const double sigma = MatHub.getDiffusionSigmaTransverse(material, distance);
            state.pos[0] += RandomHub.gauss(0, sigma);
            state.pos[1] += RandomHub.gauss(0, sigma);
            if (!std::isfinite(state.pos[0]) || !std::isfinite(state.pos[1]))
            {
                AErrorHub::addError("Invalid transverse displacement. Check diffusion and drift speed.");
                return Result::Error;
            }
            GeoManager->SetCurrentPoint(state.pos);
            if (!GeoManager->FindNode()) return Result::Lost;
            auto * displaced = GeoManager->GetCurrentVolume();
            speed = MatHub.getDriftSpeed(displaced->GetMaterial()->GetIndex());
            if (speed == 0) return Result::Lost;
            if (displaced->GetTitle()[0] == '2') continue;

            GeoManager->FindNextBoundaryAndStep();
            distance = GeoManager->GetStep();
        }

        if (GeoManager->IsOutside()) return Result::Lost;
        state.time += distance / speed;
        state.pos[2] = GeoManager->GetCurrentPoint()[2];
        if (!std::isfinite(state.time))
        {
            AErrorHub::addError("Invalid electron arrival time. Check diffusion and drift speed.");
            return Result::Error;
        }
    }
    AErrorHub::addError("Electron drift exceeded 100000 boundary steps. Check for geometry conflicts.");
    return Result::Error;
}

bool AS2Generator::emitLight(const Drift & state, int electrons, const double * lrfPosition)
{
    const AMaterial * material = MatHub[state.material];
    double yield = material->SecScintPhotonYield;
    if (material->SecScintYieldPerMillimeter) yield *= state.span;

    // Without time spread, independent Poisson yields can be sampled together.
    const double sigma = std::sqrt(state.timeVariance);
    const int groups = sigma > 0 ? electrons : 1;
    const double mean = sigma > 0 ? yield : electrons * yield;
    const auto kind = (sigma > 0 || electrons == 1) ?
                      APhotonGenerator::Multiplicity::SecondaryPhotonsPerElectron :
                      APhotonGenerator::Multiplicity::SecondaryPhotons;
    for (int i = 0; i < groups; ++i)
    {
        int photons;
        if (!PhotonGenerator.sampleFromMean(mean, 1.0, photons, kind, state.material)) return false;
        if (photons == 0) continue;
        if (lrfPosition)
            Event.generateHitsForLrfMode(photons, lrfPosition);
        else
        {
            const double arrival = state.time + (sigma > 0 ? RandomHub.gauss(0, sigma) : 0);
            if (!generatePhotons(state, arrival, photons)) return false;
        }
    }
    return true;
}

bool AS2Generator::generatePhotons(const Drift & state, double arrivalTime, int photons)
{
    APhoton photon;
    photon.r[0] = state.pos[0];
    photon.r[1] = state.pos[1];
    photon.SecondaryScint = true;

    const double speed = MatHub.getDriftSpeed(state.material);
    for (int i = 0; i < photons; ++i)
    {
        const double z = state.span * RandomHub.uniform();
        photon.r[2] = state.pos[2] + z;
        photon.time = arrivalTime + z / speed;
        PhotonGenerator.generateDirection(photon);
        PhotonGenerator.generateWave(photon, state.material);
        PhotonGenerator.generateTime(photon, state.material);
        if (!std::isfinite(photon.time))
        {
            AErrorHub::addError("Invalid secondary photon time. Check drift speed and emission delay.");
            return false;
        }
        PhotonTracer.tracePhoton(photon);
    }
    return true;
}
