#include "arandomhub.h"

#include "TRandom2.h"

#include <cmath>
#include <cstdint>
#include <limits>
#include <random>

ARandomHub &ARandomHub::getInstance()
{
    static ARandomHub instance;
    return instance;
}

ARandomHub::ARandomHub()
{
    RandGen = new TRandom2();
}

void ARandomHub::setSeed(int seed)
{
    RandGen->SetSeed(seed);
}

double ARandomHub::uniform()
{
    return RandGen->Rndm();
}

double ARandomHub::exp(double tau)
{
    return RandGen->Exp(tau);
}

double ARandomHub::gauss(double mean, double sigma)
{
    return RandGen->Gaus(mean, sigma);
}

double ARandomHub::poisson(double mean)
{
    return RandGen->Poisson(mean);
}

double ARandomHub::binomial(double ntot, double prob)
{
    return RandGen->Binomial(ntot, prob);
}

double ARandomHub::negativeBinomial(double ntot, double prob)
{
    if (ntot <= 0.0 || prob <= 0.0 || prob >= 1.0)
        return 0;

    // Gamma-Poisson mixture
    double scale = (1.0 - prob) / prob;
    double lambda = gamma(ntot, scale);

    return RandGen->Poisson(lambda);
}

bool ARandomHub::poissonInt(double mean, int limit, int & result)
{
    if (!std::isfinite(mean) || mean < 0 || limit < 0) return false;

    // ROOT uses a Gaussian at very large means. Independent Poisson chunks
    // retain the Poisson law and stop as soon as the remaining count budget is exceeded.
    constexpr double chunk = 1.0e8;
    int total = 0;
    while (mean > 0)
    {
        const double value = poisson(mean > chunk ? chunk : mean);
        if (!(value >= 0 && value <= limit - total)) return false;
        total += static_cast<int>(value);
        if (mean <= chunk) break;
        mean -= chunk;
    }
    result = total;
    return true;
}

long long ARandomHub::binomialFast(long long trials, double probability)
{
    // TRandom2::Rndm() returns a nonzero 32-bit integer scaled by 2^-32.
    // The adapter uses the existing stream, without maintaining another RNG.
    struct RandomHubAdapter
    {
        using result_type = std::uint32_t;
        ARandomHub & Hub;
        static constexpr result_type min() { return 1; }
        static constexpr result_type max() { return std::numeric_limits<result_type>::max(); }
        result_type operator()() { return static_cast<result_type>(Hub.uniform() * 4294967296.0); }
    };
    RandomHubAdapter adapter{*this};
    std::binomial_distribution<long long> distribution(trials, probability);
    return distribution(adapter);
}

double ARandomHub::uniformPrecise()
{
    // Rndm() supplies nonzero 32-bit words. Combine two zero-based words
    // in base (2^32 - 1), then reject the incomplete final block of 2^53 values.
    constexpr std::uint64_t wordCount = (1ULL << 32) - 1;
    constexpr std::uint64_t resolution = 1ULL << 53;
    constexpr std::uint64_t cutoff = (wordCount * wordCount / resolution) * resolution;
    std::uint64_t value;
    do
    {
        const auto first  = static_cast<std::uint64_t>(uniform() * 4294967296.0) - 1;
        const auto second = static_cast<std::uint64_t>(uniform() * 4294967296.0) - 1;
        value = first * wordCount + second;
    }
    while (value >= cutoff);
    return static_cast<double>(value % resolution) / resolution;
}

double ARandomHub::getPosUniRand() const // random number in (0,1) range (guaranteed u>0)
{
    double x;
    do
    {
        x = RandGen->Rndm();
    }
    while (x <= 0.0 || x >= 1.0);
    return x;
}

double ARandomHub::gamma(double a, double b)
{
    // implementation taken fron GNU GSL library

    /* New version based on Marsaglia and Tsang, "A Simple Method for
    * generating gamma variables", ACM Transactions on Mathematical
    * Software, Vol 26, No 3 (2000), p363-372.
    *
    * Implemented by J.D.Lamb@btinternet.com, minor modifications for GSL
    * by Brian Gough
    */

    if (a < 1.0)
    {
        double u = getPosUniRand();
        return gamma(1.0 + a, b) * pow(u, 1.0 / a);
    }

    double x, v, u;
    double d = a - 1.0 / 3.0;
    double c = (1.0 / 3.0) / sqrt(d);

    while (1)
    {
        do
        {
            x = RandGen->Gaus(0, 1.0); // normal distribution with zero mean and sigma=1.0
            v = 1.0 + c * x;
        }
        while (v <= 0);

        v = v * v * v;
        u = getPosUniRand();
        if (u < 1 - 0.0331 * x * x * x * x) break;
        if (log(u) < 0.5 * x * x + d * (1 - v + log(v))) break;
    }
    return b * d * v;
}
