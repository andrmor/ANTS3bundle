#ifndef AS1GENERATOR_H
#define AS1GENERATOR_H

class APhotonTracer;
class APhotonSimSettings;
class AMaterialHub;
class ADepoRecord;
class ALightSensorEvent;
class APhotonGenerator;

class AS1Generator
{
public:
    AS1Generator(APhotonGenerator & photonGenerator, APhotonTracer & photonTracer, ALightSensorEvent & event);

    bool generateFromDeposition(ADepoRecord & rec);
    void generateFromBomb(const double * position, double time, int photons);

private:
    APhotonGenerator         & PhotonGenerator;
    APhotonTracer            & PhotonTracer;
    const APhotonSimSettings & SimSet;
    const AMaterialHub       & MatHub;
    ALightSensorEvent        & Event;    // only used in LRF mode

    void generatePhotons(const double * position, double time, int photons, int material);
};

#endif // AS1GENERATOR_H
