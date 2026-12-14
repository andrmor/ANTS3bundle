#ifndef ARANDOMHUB_H
#define ARANDOMHUB_H

class TRandom2;

class ARandomHub
{
public:
    static ARandomHub & getInstance();

private:
    ARandomHub();
    ~ARandomHub(){}

    ARandomHub(const ARandomHub&)            = delete;
    ARandomHub(ARandomHub&&)                 = delete;
    ARandomHub& operator=(const ARandomHub&) = delete;
    ARandomHub& operator=(ARandomHub&&)      = delete;

public:
    void   setSeed(int seed);

    double uniform();
    double uniformPrecise(); // double-resolution draw for discrete rare-tail sampling
    double exp(double tau);
    double gauss(double mean, double sigma);
    double poisson(double mean);
    double binomial(double ntot, double prob);
    double negativeBinomial(double ntot, double prob);
    double gamma(double a, double b);
    int    sampleMultiplicity(double mean, double fanoFactor);
    // Nonnegative limit; nullptr on success, error message otherwise. Result is unchanged on failure.
    const char * trySamplePoissonMultiplicity(double mean, int limit, int & result);

private:
    TRandom2 * RandGen = nullptr;

    double getPosUniRand() const;
};

#endif // ARANDOMHUB_H
