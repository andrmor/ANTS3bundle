#ifndef ALIGHTSENSOREVENT_H
#define ALIGHTSENSOREVENT_H

#include <QBitArray>

#include <vector>

class ASensorHub;
class ASensorModel;
class ARandomHub;
class APhotonSimSettings;
class APhotonStatistics;

class ALightSensorEvent
{
public:
    ALightSensorEvent();

    std::vector<double>    PMhits;       // Sensor hits in photoelectrons [PM#]
    std::vector<QBitArray> SiPMpixels;   // on/off status of SiPM pixels [PM#] [pixY] [pixX]

    void init();

    void clearHits();
    bool isHitsEmpty() const;

    bool checkSensorHit(int ipm, double time, int iWave, double x, double y, double angle, int numTransitions, int iSensorMat, double rnd);

    void  addDarkCounts();
    bool  applyPromptCrosstalk();
    bool  convertHitsToSignals();

    void generateHitsForLrfMode(int numPhotons, const double * position);

    // Per-sensor operations on caller-owned event state; model must be prepared.
    static void addSiPMdarkCounts(const ASensorModel & model, double & hits, QBitArray & pixels,
                                  std::vector<int> & work, bool collect);
    static void applySpatialCrosstalk(const ASensorModel & model, double & hits, QBitArray & pixels,
                                      std::vector<int> & work);


private:
    const APhotonSimSettings & SimSet;
    const ASensorHub         & SensorHub;
    ARandomHub               & RandomHub;
    APhotonStatistics        & SimStat;

    int numPMs = 0;
    // Used only by active Four-neighbour crosstalk. Reuse storage between events.
    std::vector<std::vector<int>> SiPMfiredCells;

    static bool registerCell(int index, double & hits, QBitArray & pixels, std::vector<int> & work, bool collect);
    bool  registerSiPMhit(int ipm, size_t binX, size_t binY); // return false if the pixel is already lit
    void  fillDetectionStatistics(int waveIndex, double time, double angle, int numTransitions);
};

#endif // ALIGHTSENSOREVENT_H
