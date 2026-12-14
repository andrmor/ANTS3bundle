#include "arandomhub.h"

#include "TRandom2.h"

#include <cmath>
#include <cstdint>
#include <limits>
#include <random>
#include <stdexcept>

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

namespace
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

    int checkedMultiplicity(double value)
    {
        if (!std::isfinite(value) || value < 0 || value > std::numeric_limits<int>::max())
            throw std::runtime_error("Generated multiplicity is outside the non-negative int range");
        return static_cast<int>(value);
    }

    int samplePoissonMultiplicity(ARandomHub & hub, double mean)
    {
        int count;
        const char * error = hub.trySamplePoissonMultiplicity(mean, std::numeric_limits<int>::max(), count);
        if (error) throw std::runtime_error(error);
        return count;
    }
}

const char * ARandomHub::trySamplePoissonMultiplicity(double mean, int limit, int & result)
{
    if (!std::isfinite(mean) || mean < 0)
        return "Invalid Poisson multiplicity mean";

    // ROOT uses a Gaussian at very large means. Independent Poisson chunks
    // retain the Poisson law and stop as soon as the remaining count budget is exceeded.
    constexpr double chunk = 1.0e8;
    int total = 0;
    while (mean > 0)
    {
        const double value = poisson(mean > chunk ? chunk : mean);
        if (!(value >= 0 && value <= limit - total))
        {
            if (!(value >= 0 && value <= std::numeric_limits<int>::max()))
                return "Generated multiplicity is outside the non-negative int range";
            return limit == std::numeric_limits<int>::max() ? "Generated multiplicity exceeds INT_MAX" : "Generated multiplicity exceeds the remaining count budget";
        }
        total += static_cast<int>(value);
        if (mean <= chunk) break;
        mean -= chunk;
    }
    result = total;
    return nullptr;
}

double ARandomHub::uniformPrecise()
{
    RandomHubAdapter adapter{*this};
    const double value = std::generate_canonical<double, std::numeric_limits<double>::digits>(adapter);
    // Guard against rounding to one in the standard-library implementation.
    return value < 1 ? value : std::nextafter(1.0, 0.0);
}

int ARandomHub::sampleMultiplicity(double mean, double fanoFactor)
{
    if (!std::isfinite(mean) || mean < 0)
        throw std::runtime_error("Multiplicity mean must be finite and non-negative");
    if (!std::isfinite(fanoFactor) || fanoFactor < 0)
        throw std::runtime_error("Multiplicity Fano factor must be finite and non-negative");
    if (mean == 0) return 0;

    if (fanoFactor == 1) return samplePoissonMultiplicity(*this, mean);
    if (fanoFactor > 1)
    {
        // Negative binomial as a Gamma-Poisson mixture. Avoid cancellation
        // in 1 - 1/F for F close to one.
        const double scale = fanoFactor - 1;
        const double shape = mean / scale;
        if (!std::isfinite(shape) || shape <= 0)
            throw std::runtime_error("Negative-binomial shape is outside the supported numerical range");
        const double lambda = gamma(shape, 1.0) * scale;
        return samplePoissonMultiplicity(*this, lambda);
    }

    const long double mu = mean;
    const long double k = std::floor(mu);
    const long double r = mu - k;
    const long double minVariance = r * (1 - r);
    const long double variance = mu * fanoFactor;
    const auto stochasticRound = [&]()
    {
        return checkedMultiplicity(static_cast<double>(k + (r > 0 && uniform() < r ? 1 : 0)));
    };
    if (variance <= minVariance) return stochasticRound();

    // Keep trial counts in a range where the standard-library sampler works
    // with ordinary double precision. For larger required n, mix with Poisson.
    // Allow means near INT_MAX so that an individual draw can still be checked.
    constexpr long long baseCap = 1000000000LL;
    constexpr long long maxCap = 2LL * std::numeric_limits<int>::max();
    if (mu > maxCap)
        throw std::runtime_error("Sub-Poisson mean is outside the supported numerical range");
    const long long nMin = static_cast<long long>(std::ceil(mu));
    const long long cap = nMin > baseCap ? nMin : baseCap;
    const long double n = mu / (1.0L - fanoFactor);

    const auto binomialDraw = [&](long long trials)
    {
        RandomHubAdapter adapter{*this};
        const double p = static_cast<double>(mu / trials);
        std::binomial_distribution<long long> distribution(trials, p);
        const long long value = distribution(adapter);
        if (value < 0 || value > std::numeric_limits<int>::max())
            throw std::runtime_error("Generated multiplicity is outside the non-negative int range");
        return static_cast<int>(value);
    };

    if (n > cap)
    {
        // Stable Poisson mixture weight; both components have mean mu.
        const long double weight = 1 - (1.0L - fanoFactor) * cap / mu;
        return uniform() < weight ? samplePoissonMultiplicity(*this, mean) : binomialDraw(cap);
    }

    const long long lo = static_cast<long long>(std::floor(n));
    if (lo < nMin)
    {
        // Bracket between the minimum-variance law and the first valid
        // binomial (nMin trials). This branch requires a fractional mean.
        if (nMin == 1) return stochasticRound(); // identical Bernoulli laws
        const long double delta = k * (1 - r) * (1 - r) / nMin;
        const long double weight = (variance - minVariance) / delta;
        return uniform() < weight ? binomialDraw(nMin) : stochasticRound();
    }

    const long long hi = static_cast<long long>(std::ceil(n));
    if (lo == hi) return binomialDraw(lo);
    const long double weight = (n - lo) * hi / n;
    return binomialDraw(uniform() < weight ? hi : lo);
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
