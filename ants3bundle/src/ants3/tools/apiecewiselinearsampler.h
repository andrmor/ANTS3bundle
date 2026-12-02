#ifndef APIECEWISELINEARSAMPLER_H
#define APIECEWISELINEARSAMPLER_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

// Exact inverse-CDF sampling of a piecewise-linear relative probability density.
// Independent of Qt, ROOT and the random-number generator.
class APiecewiseLinearSampler
{
public:
    using Table = std::vector<std::pair<double, double>>;

    static const char * validate(const Table & data)
    {
        if (data.size() < 2) return "Piecewise-linear distribution requires at least two points";
        bool positive = false;
        for (std::size_t i = 0; i < data.size(); ++i)
        {
            const auto & rec = data[i];
            if (!std::isfinite(rec.first))
                return "Distribution coordinates must be finite";
            if (i && rec.first <= data[i-1].first)
                return "Distribution coordinates must be strictly increasing";
            if (!std::isfinite(rec.second) || rec.second < 0.0)
                return "Distribution densities must be finite and nonnegative";
            positive = positive || rec.second > 0.0;
        }
        if (!positive) return "Piecewise-linear distribution must have a positive integral";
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
            if (!std::isfinite(mass))
            {
                clear();
                return "Piecewise-linear distribution integral is not numerically representable";
            }
            if (mass <= 0.0L) continue;
            const long double next = cumulative + mass;
            if (!std::isfinite(next))
            {
                clear();
                return "Piecewise-linear distribution integral is not numerically representable";
            }
            if (next <= cumulative) continue; // below cumulative numerical resolution
            // Scale each segment separately for a stable quadratic inversion.
            const long double localScale = std::max(a, b);
            Segments.push_back({x0, x1, a/localScale, b/localScale, cumulative, next});
            cumulative = next;
        }
        if (!isReady()) return "Piecewise-linear distribution integral is not numerically representable";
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
        const double width = it->X1 - it->X0;
        if (std::isfinite(width)) return it->X0 + width * static_cast<double>(t);
        // Avoid overflow in the subtraction for very widely separated signed coordinates.
        return static_cast<double>((1.0L-t)*it->X0 + t*it->X1);
    }

private:
    struct Segment
    {
        double X0, X1;
        long double A, B, Begin, End;
    };
    std::vector<Segment> Segments;
};

#endif // APIECEWISELINEARSAMPLER_H
