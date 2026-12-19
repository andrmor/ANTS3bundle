#ifndef APHOTONGENERATOR_H
#define APHOTONGENERATOR_H

#include "TVector3.h"

class APhoton;

class APhotonGenerator
{
public:
    void init();

    void generateDirection(APhoton & photon);
    void generateWave(APhoton & Photon, int iMaterial);  // !!!*** TH1.random to custom?
    void generateTime(APhoton & Photon, int iMaterial);

    enum class Multiplicity {PrimaryPhotons, IonizationElectrons, SecondaryPhotons, SecondaryPhotonsPerElectron};
    bool sampleFromMean(double mean, double fanoFactor, int & result, Multiplicity kind, int materialIndex);

protected:
    TVector3 ColDirUnitary{0, 0, 1.0};
    double   CosConeAngle = 0;

    int      FixedWaveIndex = -1;

private:
    static bool reportCountOverflow(double mean, Multiplicity kind, int materialIndex);
};

#endif // APHOTONGENERATOR_H
