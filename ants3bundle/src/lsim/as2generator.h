#ifndef as2generator_H
#define as2generator_H

class APhotonGenerator;
class APhotonTracer;
class APhotonSimSettings;
class ARandomHub;
class AMaterialHub;
class TGeoManager;
class ADepoRecord;
class ALightSensorEvent;

class AS2Generator
{
public:
    AS2Generator(APhotonGenerator & photonGenerator, APhotonTracer & photonTracer, ALightSensorEvent & event);

    bool generateFromDeposition(ADepoRecord & rec);
    bool generateFromBomb(const double * position, double time, int photons);

private:
    APhotonGenerator         & PhotonGenerator;
    APhotonTracer            & PhotonTracer;
    const APhotonSimSettings & SimSet;
    ARandomHub               & RandomHub;
    const AMaterialHub       & MatHub;
    TGeoManager              * GeoManager = nullptr;
    ALightSensorEvent        & Event;

    struct Drift
    {
        double pos[3];
        double time;
        double timeVariance = 0;
        int    material = -1;
        double span = 0;
    };

    enum class Mode {Direct, Shared, Individual};
    enum class Result {Lost, Arrived, Split, Error};

    Result drift(Drift & state, Mode mode);
    bool emitLight(const Drift & state, int electrons, const double * lrfPosition);
    bool generatePhotons(const Drift & state, double arrivalTime, int photons);
};

#endif // as2generator_H
