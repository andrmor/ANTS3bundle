#ifndef ACUSTOMNORMALSAMPLER_H
#define ACUSTOMNORMALSAMPLER_H

#include "apiecewiselinearsampler.h"

// Exact inverse-CDF sampling of a piecewise-linear relative polar-angle density.
// Independent of Qt, ROOT and the random-number generator.
class ACustomNormalSampler
{
public:
    using Table = APiecewiseLinearSampler::Table;
    static constexpr double HalfPi = 1.57079632679489661923;

    static const char * validate(const Table & data)
    {
        if (data.size() < 2) return "Custom normal distribution requires at least two points";
        bool positive = false;
        for (std::size_t i = 0; i < data.size(); ++i)
        {
            const auto & rec = data[i];
            if (!std::isfinite(rec.first) || rec.first < 0.0 || rec.first > HalfPi)
                return "Custom normal angles must be finite and within [0, pi/2] radians";
            if (i && rec.first <= data[i-1].first)
                return "Custom normal angles must be strictly increasing";
            if (!std::isfinite(rec.second) || rec.second < 0.0)
                return "Custom normal densities must be finite and nonnegative";
            positive = positive || rec.second > 0.0;
        }
        if (!positive) return "Custom normal distribution must have a positive integral";
        return nullptr;
    }

    void clear() { Sampler.clear(); }
    bool isReady() const { return Sampler.isReady(); }

    const char * configure(const Table & data)
    {
        clear();
        if (const char * err = validate(data)) return err;
        if (Sampler.configure(data)) return "Custom normal distribution integral is not numerically representable";
        return nullptr;
    }

    double sample(double u) const { return Sampler.sample(u); }

private:
    APiecewiseLinearSampler Sampler;
};

#endif // ACUSTOMNORMALSAMPLER_H
