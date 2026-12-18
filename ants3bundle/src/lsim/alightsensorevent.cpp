#include "alightsensorevent.h"
#include "asensorhub.h"
#include "arandomhub.h"
#include "aphotonsimhub.h"
#include "astatisticshub.h"
#include "aphotonstatistics.h"
#include "aphotonsimsettings.h"
#include "aerrorhub.h"

#include <QDebug>
#include <limits>
#include <string>

//#include "TMath.h"
//#include "TH1D.h"

ALightSensorEvent::ALightSensorEvent() :
    SimSet(APhotonSimHub::getInstance().Settings),
    SensorHub(ASensorHub::getConstInstance()),
    RandomHub(ARandomHub::getInstance()),
    SimStat(AStatisticsHub::getInstance().SimStat)
{}

void ALightSensorEvent::init()
{
    numPMs = SensorHub.countSensors();

    PMhits.resize(numPMs);
    SiPMpixels.resize(numPMs);
    SiPMfiredCells.resize(numPMs);

    for (int iSensor = 0; iSensor < numPMs; iSensor++)
    {
        const ASensorModel * model = SensorHub.sensorModel(iSensor);
        if (model->SiPM)
            SiPMpixels[iSensor] = QBitArray(model->PixelsX * model->PixelsY);
        else
            SiPMpixels[iSensor] = QBitArray();
    }

    clearHits(); //clears and resizes the hits / signals containers
}

void ALightSensorEvent::clearHits()
{
    for (int ipm = 0; ipm < numPMs; ipm++)
    {
        PMhits[ipm] = 0;
        SiPMpixels[ipm].fill(false);
        SiPMfiredCells[ipm].clear();
    }
}

bool ALightSensorEvent::checkSensorHit(int ipm, double time, int iWave, double x, double y, double angle, int numTransitions, int iSensorMat, double rnd)
{
    const ASensorModel * model = SensorHub.sensorModelFast(ipm); // already checked

    double detectionProb = model->getPDE(iWave, iSensorMat);
    detectionProb *= model->getAngularFactor(angle, iSensorMat); // angle is undefined if model has no angular sensitivity data (then always returns 1.0)
    detectionProb *= model->getAreaFactor(x, y);

    if (rnd > detectionProb) return false; //random number is provided by the tracker (accelerator mechanics!)

    if (!model->SiPM)
    {
        PMhits[ipm] += 1.0f;
    }
    else
    {
        size_t binX, binY;
        bool isPixelHit = model->getPixelHit(x, y, binX, binY);
        if (!isPixelHit) return false;

        bool bDetected = registerSiPMhit(ipm, binX, binY);
        if (!bDetected) return false; // not logging if the pixel was already lit
    }

    if (SimSet.RunSet.SaveStatistics) fillDetectionStatistics(iWave, time, angle, numTransitions);
    return true;
}

bool ALightSensorEvent::registerSiPMhit(int ipm, size_t binX, size_t binY)
{
    const ASensorModel * model = SensorHub.sensorModelFast(ipm);
    const bool collect = model->PromptCrosstalkModel == ASensorModel::ECrosstalk::FourNeighbours &&
                         model->FourNeighboursProbability != 0 && SimSet.RunSet.SaveSensorSignals;
    return registerCell(model->getPixelIndex(binX, binY), PMhits[ipm], SiPMpixels[ipm], SiPMfiredCells[ipm], collect);
}

bool ALightSensorEvent::registerCell(int index, double & hits, QBitArray & pixels,
                                    std::vector<int> & work, bool collect)
{
    if (pixels.testBit(index)) return false;
    pixels.setBit(index, true);
    hits += 1.0f;
    if (collect) work.push_back(index);
    return true;
}

bool ALightSensorEvent::isHitsEmpty() const
{
    for (int ipm = 0; ipm < numPMs; ipm++)
        if (PMhits[ipm] != 0) return false;  // set to exact zero on init, any non-zero is fine
    return true;
}

bool ALightSensorEvent::applyPromptCrosstalk()
{
    using Model = ASensorModel::ECrosstalk;
    for (int ipm = 0; ipm < numPMs; ++ipm)
    {
        const ASensorModel * model = SensorHub.sensorModelFast(ipm);
        if (!model->SiPM || model->PromptCrosstalkModel == Model::None || PMhits[ipm] == 0) continue;
        if (model->PromptCrosstalkModel != Model::FourNeighbours)
        {
            if (!model->applyStatisticalCrosstalk(PMhits[ipm]))
            {
                const char * name = "Custom";
                switch (model->PromptCrosstalkModel)
                {
                case Model::Linear: name = "Linear"; break;
                case Model::Borel:  name = "Borel";  break;
                default: break;
                }
                AErrorHub::addError("Sensor " + std::to_string(ipm) + ", " + name + " model.");
                return false;
            }
            continue;
        }

        applySpatialCrosstalk(*model, PMhits[ipm], SiPMpixels[ipm], SiPMfiredCells[ipm]);
    }
    return true;
}

void ALightSensorEvent::applySpatialCrosstalk(const ASensorModel & model, double & hits,
                                             QBitArray & pixels, std::vector<int> & work)
{
    const double p = model.FourNeighboursProbability;
    if (p == 0) return;
    const int nx = model.PixelsX, ny = model.PixelsY;
    const int n = nx * ny; // checked during model initialization
    if (hits == n) return;
    ARandomHub & random = ARandomHub::getInstance();
    // All primary cells are already marked and collected during registration.
    const auto tryNeighbour = [&](int index)
    {
        if (pixels.testBit(index)) return;
        if (p == 1 || random.uniform() < p)
        {
            pixels.setBit(index, true);
            hits += 1;
            work.push_back(index);
        }
    };
    for (size_t i = 0; i < work.size(); ++i)
    {
        const int index = work[i];
        const int x = index % nx, y = index / nx;
        if (x > 0)      tryNeighbour(index - 1);
        if (x < nx - 1) tryNeighbour(index + 1);
        if (y > 0)      tryNeighbour(index - nx);
        if (y < ny - 1) tryNeighbour(index + nx);
    }
}

bool ALightSensorEvent::convertHitsToSignals()
{
    for (int ipm = 0; ipm < numPMs; ipm++)
    {
        const ASensorModel * model = SensorHub.sensorModelFast(ipm);
        if (model->PhElToSignalModel == ASensorModel::Custom &&
            !(PMhits[ipm] >= 0 && PMhits[ipm] <= std::numeric_limits<int>::max()))
        {
            AErrorHub::addError("Custom pulse height sampling: sensor " + std::to_string(ipm) +
                ", hit count " + std::to_string(PMhits[ipm]) + " is outside the supported int range");
            return false;
        }
        const double gain = SensorHub.useSensorGains() ? SensorHub.getSensorGain(ipm) : 1.0;
        PMhits[ipm] = model->convertHitsToSignal(PMhits[ipm], gain);

        // not implemented in Ants3
        //PMhits[ipm] = model->simulateDigitalization(PMhits[ipm]);
    }
    return true;
}

#ifdef USE_MERCURY
#include "alightresponsehub.h"
#include "lrmodel.h"
#include "alightsensorevent.h"
#endif
void ALightSensorEvent::generateHitsForLrfMode(int numPhotons, const double * position)
{
#ifdef USE_MERCURY
    for (int iSens = 0; iSens < numPMs; iSens++)
    {
        double meanSignal = ALightResponseHub::getInstance().Model->Eval(iSens, position) * numPhotons / SimSet.OptSet.LRF_photonsPerNode;
        PMhits[iSens] += RandomHub.poisson(meanSignal * SimSet.OptSet.LRF_photoElectrons);
    }
#endif
}

void ALightSensorEvent::addDarkCounts()
{
    for (int ipm = 0; ipm < numPMs; ipm++)
    {
        const ASensorModel * model = SensorHub.sensorModelFast(ipm);
        if (!model->SiPM)
            PMhits[ipm] += RandomHub.poisson(model->_AverageDarkCounts);
        else
        {
            const bool collect = model->PromptCrosstalkModel == ASensorModel::ECrosstalk::FourNeighbours &&
                                 model->FourNeighboursProbability != 0 && SimSet.RunSet.SaveSensorSignals;
            addSiPMdarkCounts(*model, PMhits[ipm], SiPMpixels[ipm], SiPMfiredCells[ipm], collect);
        }
    }
}

void ALightSensorEvent::addSiPMdarkCounts(const ASensorModel & model, double & hits,
                                          QBitArray & pixels, std::vector<int> & work, bool collect)
{
    ARandomHub & random = ARandomHub::getInstance();
    if (model._MeanDarkAttemptsPerPixel < 0.10) // performance switch; both branches are exact
    {
        int darkCounts = random.poisson(model._AverageDarkCounts);
        for (int iev = 0; iev < darkCounts; iev++)
        {
            size_t iX = model.PixelsX * random.uniform();
            size_t iY = model.PixelsY * random.uniform();

            if (iX >= model.PixelsX) iX = model.PixelsX - 1;
            if (iY >= model.PixelsY) iY = model.PixelsY - 1;

            registerCell(model.getPixelIndex(iX, iY), hits, pixels, work, collect);
        }
    }
    else
    {
        // Independent probability of at least one Poisson attempt per pixel.
        for (size_t iX = 0; iX < model.PixelsX; iX++)
            for (size_t iY = 0; iY < model.PixelsY; iY++)
                if (random.uniform() < model._PixelDarkFiringProbability)
                    registerCell(model.getPixelIndex(iX, iY), hits, pixels, work, collect);
    }
}

void ALightSensorEvent::fillDetectionStatistics(int waveIndex, double time, double angle, int numTransitions)
{
    SimStat.registerWave(waveIndex);
    SimStat.registerTime(time);
    SimStat.registerAngle(angle);
    SimStat.registerNumTrans(numTransitions);
}
