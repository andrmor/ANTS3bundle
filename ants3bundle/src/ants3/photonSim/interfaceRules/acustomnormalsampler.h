#ifndef ACUSTOMNORMALSAMPLER_H
#define ACUSTOMNORMALSAMPLER_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

// Exact inverse-CDF sampling of a piecewise-linear relative polar-angle density.
// Independent of Qt, ROOT and the random-number generator.
class ACustomNormalSampler
{
public:
    using Table = std::vector<std::pair<double, double>>;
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

    void clear() { Segments.clear(); }
    bool isReady() const { return !Segments.empty(); }

    const char * configure(const Table & data)
    {
        clear();
        if (const char * err = validate(data)) return err;
        double maxDensity = 0.0;
        for (const auto & rec : data) maxDensity = std::max(maxDensity, rec.second);
        long double cumulative = 0.0L;
        for (std::size_t i = 1; i < data.size(); ++i)
        {
            const double x0 = data[i-1].first, x1 = data[i].first;
            const long double a = static_cast<long double>(data[i-1].second) / maxDensity;
            const long double b = static_cast<long double>(data[i].second) / maxDensity;
            const long double mass = (static_cast<long double>(x1) - x0) * (a + b) * 0.5L;
            if (mass <= 0.0L) continue;
            const long double next = cumulative + mass;
            if (next <= cumulative) continue; // below cumulative numerical resolution
            // Scale each segment separately for a stable quadratic inversion.
            const long double localScale = std::max(a, b);
            Segments.push_back({x0, x1, a/localScale, b/localScale, cumulative, next});
            cumulative = next;
        }
        if (!isReady()) return "Custom normal distribution integral is not numerically representable";
        return nullptr;
    }

    // Requires a configured sampler and u in [0,1). Endpoints handled defensively.
    double sample(double u) const
    {
        if (!isReady()) return 0.0;
        if (u <= 0.0) return Segments.front().X0;
        if (u >= 1.0) return Segments.back().X1;
        const long double target = static_cast<long double>(u) * Segments.back().End;
        const auto it = std::upper_bound(Segments.begin(), Segments.end(), target,
                                        [](long double t, const Segment & s) { return t < s.End; });
        if (it == Segments.end()) return Segments.back().X1;
        const long double q = (target - it->Begin) / (it->End - it->Begin);
        if (q <= 0.0L) return it->X0;
        if (q >= 1.0L) return it->X1;
        const long double a = it->A, b = it->B;
        // Invert q = (2*a*t + (b-a)*t*t)/(a+b), avoiding cancellation.
        const long double denom = a + std::sqrt((1.0L-q)*a*a + q*b*b);
        const long double t = q*(a+b)/denom;
        return it->X0 + (it->X1 - it->X0) * static_cast<double>(t);
    }

private:
    struct Segment
    {
        double X0, X1;
        long double A, B, Begin, End;
    };
    std::vector<Segment> Segments;
};

#endif // ACUSTOMNORMALSAMPLER_H
