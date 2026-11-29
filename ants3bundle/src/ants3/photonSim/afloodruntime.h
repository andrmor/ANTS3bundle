#ifndef AFLOODRUNTIME_H
#define AFLOODRUNTIME_H

#include <QString>
#include <vector>
#include <functional>
#include <utility>

// One local coordinate. Density intervals integrate the linear spatial density
// times the radial Jacobian exactly; histogram intervals use coordinate weights.
class AFloodSettings;
struct AFloodProfile;

class AFloodCoordSampler
{
public:
    enum EMode {Fixed, Uniform, Exponential, CylinderAttenuation, ShellUniform, Gauss, Grid};
    EMode Mode = Fixed;
    double Lo = 0, Hi = 0;
    double Lambda = 1, Entry = 0, Sign = 1;
    double Mu = 0, SigmaG = 1, Peak = 0;
    int Dim = 1;

    struct Interval {double Lo, Hi, Left, Right;};
    std::vector<Interval> Intervals;
    std::vector<double> Cumulative;
    double GridTotal = 0;
    bool Histogram = false;

    // Gaussian rejection envelope: constant central segment and exponential tails.
    struct Envelope {double Entry, Width, Sign, Rate, Weight, LogHeight;};
    std::vector<Envelope> GaussianEnvelope;
    double EnvelopeTotal = 0;
    double gaussianLogDensity(double x) const;

    // Independent diagnostic reference, evaluated only in the application.
    std::function<double(double)> ReferenceDensity;
    mutable double ReferenceIntegral = -1;
    int ReferenceBins = 4096;

    double sample() const;
    double expectedPdf(double x) const;
};

class AFloodRuntime
{
public:
    bool Ready = false;
    int Shape = 0, Axis = 2;
    double Center[3] = {0, 0, 0};
    AFloodCoordSampler C1, C2, C3;

    void clear();
    QString configure(const AFloodSettings & settings, QString * warnings);
    bool generatePosition(double * r) const;
    // Intrinsic table validation, independent of the generation interval.
    static QString validateTable(const std::vector<std::pair<double,double>> & data, bool radial, const QString & name);
    static QString checkFormula(const QString & formula, double x, double & value);
    static QString configureAxis(AFloodCoordSampler & s, const AFloodProfile & p, double size, const QString & name, QString * warnings);
    static QString configureRadial(AFloodCoordSampler & s, const AFloodProfile & p, double rIn, double rOut, int dim, const QString & name, QString * warnings);
};
#endif
