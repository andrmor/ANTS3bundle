#include "aspectralreemissionsampler.h"
#include "arandomhub.h"

#include <algorithm>
#include <cmath>

namespace SpectralReemission
{
    void buildReverseCumulative(const std::vector<double> & weights, std::vector<double> & cumulative)
    {
        cumulative.clear();
        cumulative.reserve(weights.size());
        double sum = 0;
        for (auto it = weights.rbegin(); it != weights.rend(); ++it)
        {
            sum += *it;
            if (*it < 0 || !std::isfinite(sum))
            {
                cumulative.clear();
                return;
            }
            cumulative.push_back(sum);
        }
    }

    bool sampleWaveIndex(const std::vector<double> & cumulative, int & waveIndex,
                         bool ignoreEnergyConservation, ARandomHub & random)
    {
        const int numNodes = static_cast<int>(cumulative.size());
        if (waveIndex < 0 || waveIndex >= numNodes) return false;

        const int numAllowed = ignoreEnergyConservation ? numNodes : numNodes - waveIndex;
        const auto begin = cumulative.cbegin();
        const auto end = begin + numAllowed;
        const double total = *(end - 1);
        if (total <= 0) return false;

        double target = random.uniform() * total;
        if (target >= total) target = std::nextafter(total, 0.0);
        const auto it = std::upper_bound(begin, end, target);
        waveIndex = numNodes - 1 - static_cast<int>(it - begin);
        return true;
    }
}
