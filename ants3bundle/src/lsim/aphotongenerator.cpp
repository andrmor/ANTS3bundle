#include "aphotongenerator.h"
#include "aphoton.h"
#include "amaterialhub.h"
#include "amaterial.h"
#include "arandomhub.h"
#include "aphotonsimhub.h"
#include "aerrorhub.h"

#include <QDebug>
#include <QLocale>

#include <cmath>
#include <limits>

#include "TH1D.h"

void APhotonGenerator::init()
{
    const APhotonSimSettings     & SimSet       = APhotonSimHub::getConstInstance().Settings;
    const APhGenOverrideSettings & PhGenOverSet = SimSet.PhGenOverrideSet;

    // Direction inits
    APhoton photon;
    photon.v[0] = PhGenOverSet.DirDX;
    photon.v[1] = PhGenOverSet.DirDY;
    photon.v[2] = PhGenOverSet.DirDZ;
    photon.ensureUnitaryLength();
    ColDirUnitary = TVector3(photon.v);
    CosConeAngle = cos(PhGenOverSet.ConeAngle * TMath::Pi() / 180.0);

    // Waveindex init
    FixedWaveIndex = SimSet.WaveSet.toIndex(PhGenOverSet.FixedWavelength);
}

void APhotonGenerator::generateDirection(APhoton & photon)
{
    const APhotonSimSettings     & SimSet       = APhotonSimHub::getConstInstance().Settings;
    const APhGenOverrideSettings & PhGenOverSet = SimSet.PhGenOverrideSet;
    ARandomHub                   & RandomHub    = ARandomHub::getInstance();

    if      (PhGenOverSet.DirectionMode == APhGenOverrideSettings::Isotropic)
        photon.generateRandomDir();
    else if (PhGenOverSet.DirectionMode == APhGenOverrideSettings::Cone)
    {
        const double z = CosConeAngle + RandomHub.uniform() * (1.0 - CosConeAngle);
        const double tmp = sqrt(1.0 - z*z);
        const double phi = RandomHub.uniform() * 2.0 * TMath::Pi();
        TVector3 K1(tmp*cos(phi), tmp*sin(phi), z);
        K1.RotateUz(ColDirUnitary);
        for (int i = 0; i < 3; i++) photon.v[i] = K1[i];
    }
    else
    {
        for (size_t i = 0; i < 3; i++)
            photon.v[i] = ColDirUnitary[i];
    }
}

void APhotonGenerator::generateWave(APhoton & Photon, int iMaterial)
{
    const AMaterialHub           & MaterialHub  = AMaterialHub::getConstInstance();
    const APhotonSimSettings     & SimSet       = APhotonSimHub::getConstInstance().Settings;
    const APhGenOverrideSettings & PhGenOverSet = SimSet.PhGenOverrideSet;

    const AMaterial * Material = MaterialHub[iMaterial];

    if (!SimSet.WaveSet.Enabled)
        Photon.waveIndex = -1;
    else if (PhGenOverSet.bFixWave)
        Photon.waveIndex = FixedWaveIndex;
    else
    {
        if (Photon.SecondaryScint)
        {
            if (SimSet.WaveSet.Enabled && Material->_SecondarySpectrumHist)
            {
                double wavelength = Material->_SecondarySpectrumHist->GetRandom();
                Photon.waveIndex = SimSet.WaveSet.toIndexFast(wavelength);
                //  qDebug()<<"sec! lambda "<<wavelength<<" index:"<<Photon.waveIndex;
            }
        }
        else
        {
            if (Material->_PrimarySpectrumHist)
            {
                double wavelength = Material->_PrimarySpectrumHist->GetRandom();
                Photon.waveIndex = SimSet.WaveSet.toIndexFast(wavelength);
                //  qDebug()<<"prim! lambda "<<wavelength<<" index:"<<Photon.waveIndex;
            }
        }
    }
}

void APhotonGenerator::generateTime(APhoton & Photon, int iMaterial)
{
    ARandomHub                   & RandomHub    = ARandomHub::getInstance();
    const APhotonSimSettings     & SimSet       = APhotonSimHub::getConstInstance().Settings;
    const APhGenOverrideSettings & PhGenOverSet = SimSet.PhGenOverrideSet;
    const AMaterialHub           & MaterialHub  = AMaterialHub::getConstInstance();

    const AMaterial * Material = MaterialHub[iMaterial];

    if (PhGenOverSet.bFixDecay)
        Photon.time += RandomHub.exp(PhGenOverSet.DecayTime);
    else
    {
        if (!Photon.SecondaryScint) //primary scintillation
            Photon.time += Material->generatePrimScintTime(RandomHub);
        else //secondary scintillation
            Photon.time += RandomHub.exp(Material->SecScintDecayTime);
    }

    //  qDebug()<<"Final time"<<Photon->time;
}

bool APhotonGenerator::sampleFromMean(double mean, double fanoFactor, int & result, Multiplicity kind, int materialIndex)
{
    const auto fail = [materialIndex](const QString & reason)
    {
        AErrorHub::addQError(QString("Material %1: %2").arg(AMaterialHub::getConstInstance()[materialIndex]->Name, reason));
        return false;
    };

    if (!std::isfinite(mean) || mean < 0)
        return fail("Multiplicity mean must be finite and non-negative.");
    if (!std::isfinite(fanoFactor) || fanoFactor < 0)
        return fail("Multiplicity Fano factor must be finite and non-negative.");
    if (mean == 0)
    {
        result = 0;
        return true;
    }

    ARandomHub & random = ARandomHub::getInstance();
    const auto poissonDraw = [&](double lambda)
    {
        if (random.poissonInt(lambda, std::numeric_limits<int>::max(), result)) return true;
        if (!std::isfinite(lambda) || lambda < 0) return fail("Invalid Poisson rate.");
        return reportCountOverflow(mean, kind, materialIndex);
    };
    const auto storeCount = [&](double value)
    {
        if (!std::isfinite(value) || value < 0) return fail("Invalid sampled count.");
        if (value > std::numeric_limits<int>::max()) return reportCountOverflow(mean, kind, materialIndex);
        result = static_cast<int>(value);
        return true;
    };

    if (fanoFactor == 1) return poissonDraw(mean);
    if (fanoFactor > 1)
    {
        // Negative binomial as a Gamma-Poisson mixture. Avoid cancellation
        // in 1 - 1/F for F close to one.
        const double scale = fanoFactor - 1;
        const double shape = mean / scale;
        if (!std::isfinite(shape) || shape <= 0)
            return fail("Negative-binomial shape is outside the supported numerical range.");
        const double lambda = random.gamma(shape, 1.0) * scale;
        return poissonDraw(lambda);
    }

    const long double mu = mean;
    const long double k = std::floor(mu);
    const long double r = mu - k;
    const long double minVariance = r * (1 - r);
    const long double variance = mu * fanoFactor;
    const auto stochasticRound = [&]()
    {
        return storeCount(static_cast<double>(k + (r > 0 && random.uniform() < r ? 1 : 0)));
    };
    if (variance <= minVariance) return stochasticRound();

    // Keep trial counts in a range where the standard-library sampler works
    // with ordinary double precision. For larger required n, mix with Poisson.
    // Allow means near INT_MAX so that an individual draw can still be checked.
    constexpr long long baseCap = 1000000000LL;
    constexpr long long maxCap = 2LL * std::numeric_limits<int>::max();
    if (mu > maxCap)
        return fail("Sub-Poisson mean is outside the supported numerical range.");
    const long long nMin = static_cast<long long>(std::ceil(mu));
    const long long cap = nMin > baseCap ? nMin : baseCap;
    const long double n = mu / (1.0L - fanoFactor);

    const auto binomialDraw = [&](long long trials)
    {
        const double p = static_cast<double>(mu / trials);
        return storeCount(random.binomialFast(trials, p));
    };

    if (n > cap)
    {
        // Stable Poisson mixture weight; both components have mean mu.
        const long double weight = 1 - (1.0L - fanoFactor) * cap / mu;
        return random.uniform() < weight ? poissonDraw(mean) : binomialDraw(cap);
    }

    const long long lo = static_cast<long long>(std::floor(n));
    if (lo < nMin)
    {
        // Bracket between the minimum-variance law and the first valid
        // binomial (nMin trials). This branch requires a fractional mean.
        if (nMin == 1) return stochasticRound(); // identical Bernoulli laws
        const long double delta = k * (1 - r) * (1 - r) / nMin;
        const long double weight = (variance - minVariance) / delta;
        return random.uniform() < weight ? binomialDraw(nMin) : stochasticRound();
    }

    const long long hi = static_cast<long long>(std::ceil(n));
    if (lo == hi) return binomialDraw(lo);
    const long double weight = (n - lo) * hi / n;
    return binomialDraw(random.uniform() < weight ? hi : lo);
}

bool APhotonGenerator::reportCountOverflow(double mean, Multiplicity kind, int materialIndex)
{
    const AMaterial * material = AMaterialHub::getConstInstance()[materialIndex];
    QString quantity;
    QString settings;
    switch (kind)
    {
    case Multiplicity::PrimaryPhotons:
        quantity = "primary photons";
        settings = "the deposited energy, primary photon yield and Fano factor";
        break;
    case Multiplicity::IonizationElectrons:
        quantity = "ionization electrons";
        settings = "the deposited energy and W";
        break;
    case Multiplicity::SecondaryPhotons:
        quantity = "secondary photons";
        settings = "the electron count and secondary photon yield";
        break;
    case Multiplicity::SecondaryPhotonsPerElectron:
        quantity = "secondary photons per electron";
        settings = "the secondary photon yield";
        break;
    }

    const QString limit = QLocale(QLocale::English, QLocale::UnitedStates).toString(std::numeric_limits<int>::max());
    AErrorHub::addQError(QString("The sampled number of %1 (mean %2) exceeds the supported maximum of %3. Check %4 for material %5.")
                         .arg(quantity, QString::number(mean, 'g', 12), limit, settings, material->Name));
    return false;
}
