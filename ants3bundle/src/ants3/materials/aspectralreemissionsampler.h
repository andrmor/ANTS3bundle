#ifndef ASPECTRALREEMISSIONSAMPLER_H
#define ASPECTRALREEMISSIONSAMPLER_H

#include <vector>

class ARandomHub;

// Discrete wavelength-node weights, accumulated from long to short wavelengths.
// This preserves a weak allowed long-wavelength tail without subtracting large sums.
namespace SpectralReemission
{
    void buildReverseCumulative(const std::vector<double> & weights, std::vector<double> & cumulative);
    bool sampleWaveIndex(const std::vector<double> & cumulative, int & waveIndex,
                         bool ignoreEnergyConservation, ARandomHub & random);
}

#endif // ASPECTRALREEMISSIONSAMPLER_H
