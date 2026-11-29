#include "afloodruntime.h"
#include "aphotonsimsettings.h"
#include "arandomhub.h"
#include "ageoconsts.h"
#include "TFormula.h"
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>

namespace
{
    constexpr double Pi = 3.14159265358979323846;
    constexpr int MaxIntervals = 100000;

    // Stable inverse CDF, including the weak attenuation limit.
    double truncatedExp(double width, double scale, double u)
    {
        const double t = width / scale;
        if (t == 0) return width * u;
        if (!std::isfinite(t)) return std::min(width, -scale * std::log1p(-u));
        if (t < 1e-4) return width * (-std::log1p(u * std::expm1(-t))/t);
        return std::min(width, -scale * std::log1p(u * std::expm1(-t)));
    }

    double jacobian(double x, int dim, double outer)
    {
        if (dim == 1) return 1;
        const double q = x / outer;
        return dim == 2 ? q : q*q;
    }

    double densityAt(const AFloodCoordSampler::Interval & i, double x)
    {
        const double t = (x-i.Lo)/(i.Hi-i.Lo);
        return (1-t)*i.Left + t*i.Right;
    }

    // Simpson is exact for a linear density times r^0, r^1 or r^2.
    double intervalWeight(const AFloodCoordSampler & s, const AFloodCoordSampler::Interval & i)
    {
        const double m = i.Lo + 0.5*(i.Hi-i.Lo);
        return (i.Hi-i.Lo) * (i.Left*jacobian(i.Lo,s.Dim,s.Hi)/6 +
                    (i.Left*0.5+i.Right*0.5)*jacobian(m,s.Dim,s.Hi)*(2.0/3) +
                    i.Right*jacobian(i.Hi,s.Dim,s.Hi)/6);
    }

    QString compileFormula(const QString & formula, const QString & name, std::shared_ptr<TFormula> & f)
    {
        if (formula.simplified().isEmpty()) return name + ": formula is empty";
        // GeoConsts generate the only permitted ROOT parameter references.
        if (formula.contains('[') || formula.contains(']')) return name + ": explicit ROOT parameters are not supported";
        const AGeoConsts & gc = AGeoConsts::getConstInstance();
        if (gc.getIndexByName("x") != -1) return name + ": geometry constant x conflicts with the coordinate variable";
        const QString str = gc.substituteConstsWithParameters(formula);
        f = std::make_shared<TFormula>("", str.toLocal8Bit().data());
        if (!f->IsValid() || f->GetNdim() > 1) return name + ": invalid formula (only coordinate x is allowed): " + formula;
        // ROOT shortcuts such as gaus or polN can introduce implicit parameters.
        // Every parameter slot must be in bounds, and the formula must not request
        // more slots than are present in the substituted expression.
        int maxIndex = -1;
        auto it = QRegularExpression("\\[(\\d+)\\]").globalMatch(str);
        while (it.hasNext()) maxIndex = std::max(maxIndex, it.next().captured(1).toInt());
        if (f->GetNpar() > gc.countConstants() || f->GetNpar() > maxIndex+1)
            return name + ": unbound ROOT formula parameters";
        // Explicitly reject parameter-generating shorthand, even when other GeoConsts exist.
        if (QRegularExpression("\\b(?:gausn?|landaun?|expo|pol[0-9]+|cheb[0-9]+)\\b").match(formula).hasMatch())
            return name + ": use an explicit mathematical expression, not a ROOT parameterized shorthand";
        if (f->GetNpar() > 0) f->SetParameters(gc.getParameterValues());
        return "";
    }

    double formulaValue(const std::shared_ptr<TFormula> & f, double x)
    {
        return f->EvalPar(&x, nullptr);
    }

    bool validDensity(double x) {return std::isfinite(x) && x >= 0;}

    QString finishGrid(AFloodCoordSampler & s, const QString & name)
    {
        double maxDensity = 0;
        for (const auto & i : s.Intervals) maxDensity = std::max({maxDensity, i.Left, i.Right});
        if (!(maxDensity > 0) || !std::isfinite(maxDensity)) return name + ": zero or nonfinite effective weight";
        // Normalize density values before integration; absolute scale is irrelevant.
        double total = 0;
        for (auto & i : s.Intervals)
        {
            i.Left /= maxDensity; i.Right /= maxDensity;
            const double w = s.Histogram ? i.Left : intervalWeight(s,i);
            total += w;
            s.Cumulative.push_back(total);
        }
        if (!(total > 0) || !std::isfinite(total)) return name + ": zero or nonfinite effective weight";
        s.GridTotal = total;
        s.Mode = AFloodCoordSampler::Grid;
        return "";
    }

    QString configureTable(AFloodCoordSampler & s, const AFloodProfile & p, const QString & name)
    {
        const auto & d = p.Data;
        const QString error = AFloodRuntime::validateTable(d, s.Dim > 1, name);
        if (!error.isEmpty()) return error;
        if (d.back().first <= s.Lo || d.front().first >= s.Hi)
            return name + ": table does not overlap the generation interval";
        s.Histogram = p.TableMode == AFloodProfile::Bins;
        for (size_t i=0; i+1<d.size(); ++i)
        {
            const double x0=d[i].first, x1=d[i+1].first;
            const double a=std::max(s.Lo,x0), b=std::min(s.Hi,x1);
            if (!(b>a)) continue;
            const long double width = (long double)x1-x0;
            if (s.Histogram)
                s.Intervals.push_back({a,b,(double)(d[i].second*((long double)b-a)/width),0});
            else
            {
                auto value = [&](double x){const double t=(double)(((long double)x-x0)/width); return (1-t)*d[i].second+t*d[i+1].second;};
                s.Intervals.push_back({a,b,value(a),value(b)});
            }
        }
        const QString gridError = finishGrid(s,name);
        if (!gridError.isEmpty()) return gridError + " within the generation interval";
        return "";
    }

    QString configureFormula(AFloodCoordSampler & s, const AFloodProfile & p, const QString & name)
    {
        if (p.SamplingBins < 1 || p.SamplingBins > MaxIntervals) return name + ": intervals must be in 1..100000";
        std::shared_ptr<TFormula> f;
        const QString err = compileFormula(p.FormulaText,name,f);
        if (!err.isEmpty()) return err;
        double a=s.Lo, va=formulaValue(f,a);
        if (!validDensity(va)) return name + ": negative or nonfinite formula density";
        for (int i=1;i<=p.SamplingBins;++i)
        {
            const double b=i==p.SamplingBins?s.Hi:s.Lo+(s.Hi-s.Lo)*(double(i)/p.SamplingBins);
            const double vb=formulaValue(f,b);
            if (!validDensity(vb)) return name + ": negative or nonfinite formula density";
            if (!(b>a)) return name + ": interval resolution exceeds coordinate precision";
            s.Intervals.push_back({a,b,va,vb}); a=b; va=vb;
        }
        // Capture the original expression, not its discretized approximation.
        const int dim=s.Dim; const double outer=s.Hi;
        s.ReferenceDensity=[f,dim,outer](double x){return formulaValue(f,x)*jacobian(x,dim,outer);};
        s.ReferenceBins=std::max(4096,2*p.SamplingBins+1);
        return finishGrid(s,name);
    }

    // Build an exact rejection envelope for the log-concave Gaussian coordinate PDF.
    // The central segment has height 1; beyond the first one-log-unit drop,
    // concavity bounds the tails by an exponential through that point.
    QString configureGaussian(AFloodCoordSampler & s, const AFloodProfile & p, const QString & name)
    {
        if (!(p.Sigma>0) || !std::isfinite(p.Sigma) || (s.Dim==1 && !std::isfinite(p.Mean))) return name + ": invalid Gaussian parameters";
        s.Mu=s.Dim==1?p.Mean:0; s.SigmaG=p.Sigma;
        const double mode=s.Dim==1?s.Mu:s.SigmaG*std::sqrt(double(s.Dim-1));
        s.Peak=std::max(s.Lo,std::min(s.Hi,mode));
        auto boundary=[&](double end)
        {
            if (s.gaussianLogDensity(end)>=-1) return end;
            double inside=s.Peak, outside=end;
            // Bisection in double coordinate space, including very wide regions.
            for(int i=0;i<1100;++i)
            {
                const double mid=inside+0.5*(outside-inside);
                if(mid==inside || mid==outside) break;
                if(s.gaussianLogDensity(mid)>-1) inside=mid; else outside=mid;
            }
            return inside;
        };
        const double left=boundary(s.Lo), right=boundary(s.Hi);
        if (!(right>left) || (left==s.Peak && s.Lo<left) || (right==s.Peak && s.Hi>right))
            return name + ": Gaussian distribution cannot be resolved within numerical coordinate precision";
        bool envelopeValid=true;
        auto add=[&](double entry,double width,double sign,double rate,double height)
        {
            if(!(width>0)) return;
            if(!std::isfinite(rate) || rate<0) {envelopeValid=false;return;}
            const double t=rate*width;
            const double mass=height*(t==0?width:(!std::isfinite(t)?1/rate:width*(-std::expm1(-t)/t)));
            if(mass>0) {s.GaussianEnvelope.push_back({entry,width,sign,rate,mass,std::log(height)}); s.EnvelopeTotal+=mass;}
        };
        // Use the actual log height and secant slope at each boundary, not a rounded -1.
        if(left>s.Lo && left<s.Peak)
        {const double l=s.gaussianLogDensity(left); add(left,left-s.Lo,-1,-l/(s.Peak-left),std::exp(l));}
        add(left,right-left,1,0,1);
        if(right<s.Hi && right>s.Peak)
        {const double l=s.gaussianLogDensity(right); add(right,s.Hi-right,1,-l/(right-s.Peak),std::exp(l));}
        if (!envelopeValid || !(s.EnvelopeTotal>0) || !std::isfinite(s.EnvelopeTotal)) return name + ": invalid Gaussian normalization";
        s.Mode=AFloodCoordSampler::Gauss;
        return "";
    }

    QString configureProfile(AFloodCoordSampler & s, const AFloodProfile & p, const QString & name)
    {
        if(s.Lo==s.Hi) {s.Mode=AFloodCoordSampler::Fixed;return "";}
        switch(p.Type)
        {
        case AFloodProfile::Uniform: s.Mode=s.Dim==1?AFloodCoordSampler::Uniform:AFloodCoordSampler::ShellUniform;return "";
        case AFloodProfile::Attenuation:
            if(!(p.AttenuationLength>0) || !std::isfinite(p.AttenuationLength)) return name + ": attenuation length must be finite and positive";
            s.Lambda=p.AttenuationLength;
            s.Mode=s.Dim==2?AFloodCoordSampler::CylinderAttenuation:AFloodCoordSampler::Exponential;
            s.Sign=(s.Dim==1 && p.Direction==AFloodProfile::Minus)?-1:1;
            s.Entry=s.Sign>0?s.Lo:s.Hi;return "";
        case AFloodProfile::Gauss:return configureGaussian(s,p,name);
        case AFloodProfile::Formula:return configureFormula(s,p,name);
        case AFloodProfile::Table:return configureTable(s,p,name);
        }
        return name + ": unknown profile";
    }

    // Midpoint quadrature in angle, independent of the generation algorithm.
    double cylindricalIntegral(double depth,double width,double lambda,bool normalization)
    {
        constexpr int n=2048;
        double sum=0;
        for(int i=0;i<n;++i)
        {
            const double sinTheta=std::sin((i+0.5)*(0.5*Pi/n));
            const double t=width/lambda/sinTheta;
            if(normalization) sum += width/lambda<=1 ? (t==0 ? 1 : -std::expm1(-t)/t) : sinTheta*(-std::expm1(-t));
            else sum += std::exp(-depth/lambda/sinTheta);
        }
        return sum/n;
    }
}

double AFloodCoordSampler::gaussianLogDensity(double x) const
{
    // long double avoids cancellation when the active range lies far into a tail.
    const long double z=((long double)x-Peak)/SigmaG;
    const long double z0=((long double)Peak-Mu)/SigmaG;
    long double l=-z*(z0+0.5L*z);
    if(Dim>1)
    {
        if(x==0) return -std::numeric_limits<double>::infinity();
        l+=(Dim-1)*std::log((long double)x/Peak);
    }
    return (double)l;
}

double AFloodCoordSampler::sample() const
{
    ARandomHub & rh=ARandomHub::getInstance();
    const double width=Hi-Lo;
    switch(Mode)
    {
    case Fixed:return Lo;
    case Uniform:return Lo+width*rh.uniform();
    case ShellUniform:
    {
        const double a=Lo/Hi, u=rh.uniform();
        if(Dim==2) return Hi*std::sqrt(a*a+u*(1-a)*(1+a));
        return Hi*std::cbrt(a*a*a+u*(1-a)*(1+a+a*a));
    }
    case Exponential:return std::clamp(Entry+Sign*truncatedExp(width,Lambda,rh.uniform()),Lo,Hi);
    case CylinderAttenuation:
    {
        const double a=width/Lambda;
        double sn;
        while(true)
        {
            if(a<=1)
            {
                sn=std::sin(0.5*Pi*rh.uniform());
                if(sn<=0) continue;
                const double t=a/sn;
                if(rh.uniform() <= (t==0?1:-std::expm1(-t)/t)) break;
            }
            else
            {
                const double mu=rh.uniform(); sn=std::sqrt((1-mu)*(1+mu));
                if(rh.uniform() <= -std::expm1(-a/sn)) break;
            }
        }
        return std::min(Hi,Lo+truncatedExp(width,Lambda*sn,rh.uniform()));
    }
    case Gauss:
        while(true)
        {
            double v=rh.uniform()*EnvelopeTotal;
            const Envelope * e=&GaussianEnvelope.back();
            for(const auto & candidate:GaussianEnvelope) {if(v<candidate.Weight){e=&candidate;break;}v-=candidate.Weight;}
            const double d=e->Rate==0?e->Width*rh.uniform():truncatedExp(e->Width,1/e->Rate,rh.uniform());
            const double x=std::clamp(e->Entry+e->Sign*d,Lo,Hi);
            if(std::log(rh.uniform())<=gaussianLogDensity(x)-e->LogHeight+e->Rate*d) return x;
        }
    case Grid:
    {
        const double u=std::min(rh.uniform()*GridTotal,std::nextafter(GridTotal,0.0));
        const size_t k=std::min(size_t(std::upper_bound(Cumulative.begin(),Cumulative.end(),u)-Cumulative.begin()),Intervals.size()-1);
        const auto & i=Intervals[k];
        if(Histogram) return i.Lo+(i.Hi-i.Lo)*rh.uniform();
        // Local rejection from a uniform coordinate proposal. The bound is the
        // product of the maximum endpoint density and maximum Jacobian.
        const double bound=std::max(i.Left,i.Right)*jacobian(i.Hi,Dim,Hi);
        while(true)
        {
            const double x=i.Lo+(i.Hi-i.Lo)*rh.uniform();
            if(rh.uniform()*bound<=densityAt(i,x)*jacobian(x,Dim,Hi)) return x;
        }
    }
    }
    return Lo;
}

double AFloodCoordSampler::expectedPdf(double x) const
{
    if(x<Lo || x>Hi || Mode==Fixed) return 0;
    const double width=Hi-Lo;
    switch(Mode)
    {
    case Fixed:return 0;
    case Uniform:return 1/width;
    case ShellUniform:
    {
        const double a=Lo/Hi;
        return Dim*jacobian(x,Dim,Hi)/(width*(Dim==2?1+a:1+a+a*a));
    }
    case Exponential:
    {
        const double t=width/Lambda;
        return t==0?1/width:std::exp(-Sign*(x-Entry)/Lambda)/(-Lambda*std::expm1(-t));
    }
    case CylinderAttenuation:
        if(ReferenceIntegral<0) ReferenceIntegral=cylindricalIntegral(0,width,Lambda,true);
        return cylindricalIntegral(x-Lo,width,Lambda,false)/((width/Lambda<=1?width:Lambda)*ReferenceIntegral);
    case Gauss:
    {
        if(ReferenceIntegral<0)
        {
            // Integrate using the envelope's inverse CDF as a change of variable.
            ReferenceIntegral=0;
            constexpr int n=4096;
            for(const auto & e:GaussianEnvelope)
            {
                double sum=0;
                for(int i=0;i<n;++i)
                {
                    const double u=(i+0.5)/n;
                    const double d=e.Rate==0?e.Width*u:truncatedExp(e.Width,1/e.Rate,u);
                    const double xx=std::clamp(e.Entry+e.Sign*d,Lo,Hi);
                    sum+=std::exp(gaussianLogDensity(xx)-e.LogHeight+e.Rate*d);
                }
                ReferenceIntegral+=e.Weight*sum/n;
            }
        }
        return std::exp(gaussianLogDensity(x))/ReferenceIntegral;
    }
    case Grid:
    {
        if(ReferenceDensity)
        {
            if(ReferenceIntegral<0)
            {
                long double sum=0;
                for(int i=0;i<ReferenceBins;++i)
                {
                    const double v=ReferenceDensity(Lo+width*(i+0.5)/ReferenceBins);
                    if(!validDensity(v)) return std::numeric_limits<double>::quiet_NaN();
                    sum+=v;
                }
                ReferenceIntegral=(double)(sum/ReferenceBins*width);
            }
            const double y=ReferenceDensity(x);
            return validDensity(y)&&ReferenceIntegral>0&&std::isfinite(ReferenceIntegral)?y/ReferenceIntegral:std::numeric_limits<double>::quiet_NaN();
        }
        auto it=std::upper_bound(Intervals.begin(),Intervals.end(),x,[](double v,const Interval & i){return v<i.Lo;});
        if(it==Intervals.begin()) return 0;
        --it;
        if(x>it->Hi) return 0;
        return Histogram?it->Left/((it->Hi-it->Lo)*GridTotal):densityAt(*it,x)*jacobian(x,Dim,Hi)/GridTotal;
    }
    }
    return 0;
}

QString AFloodRuntime::validateTable(const std::vector<std::pair<double,double>> & data, bool radial, const QString & name)
{
    if (data.size() < 2) return name + ": table needs at least two rows";
    for (size_t i = 0; i < data.size(); ++i)
    {
        const auto row = [i](){return QString(" (row %1)").arg(static_cast<qulonglong>(i+1));};
        if (!std::isfinite(data[i].first))
            return name + ": invalid table coordinates: expected a finite number" + row();
        if (radial && data[i].first < 0)
            return name + ": invalid table coordinates: radius must be nonnegative" + row();
        if (i && !(data[i].first > data[i-1].first))
            return name + ": invalid table coordinates: coordinates must be strictly increasing" + row();
        if (!validDensity(data[i].second))
            return name + ": invalid table values: expected a finite nonnegative number" + row();
    }
    return "";
}

QString AFloodRuntime::checkFormula(const QString & formula,double x,double & value)
{
    std::shared_ptr<TFormula> f;
    const QString err=compileFormula(formula,"Formula",f);
    if(!err.isEmpty()) return err;
    value=formulaValue(f,x);
    return validDensity(value)?QString():QString("Formula density is negative or nonfinite at the test coordinate");
}
void AFloodRuntime::clear(){*this=AFloodRuntime();}
QString AFloodRuntime::configureAxis(AFloodCoordSampler & s,const AFloodProfile & p,double size,const QString & name,QString *)
{
    if(!std::isfinite(size)||size<0) return name+": size must be finite and nonnegative";
    s.Lo=-0.5*size;s.Hi=0.5*size;s.Dim=1;
    return configureProfile(s,p,name);
}
QString AFloodRuntime::configureRadial(AFloodCoordSampler & s,const AFloodProfile & p,double rIn,double rOut,int dim,const QString & name,QString *)
{
    if(!std::isfinite(rIn)||!std::isfinite(rOut)||rIn<0||rOut<rIn) return name+": invalid radial dimensions";
    s.Lo=rIn;s.Hi=rOut;s.Dim=dim;
    return configureProfile(s,p,name);
}
QString AFloodRuntime::configure(const AFloodSettings & set,QString * warnings)
{
    clear();
    if(set.Number<1) return "Number of bombs must be at least 1";
    Shape=set.Shape;Axis=set.Axis;Center[0]=set.X0;Center[1]=set.Y0;Center[2]=set.Z0;
    for(double c:Center) if(!std::isfinite(c)) return "Flood center must be finite";
    QString err;
    switch(set.Shape)
    {
    case AFloodSettings::Box:
        err=configureAxis(C1,set.ProfileX,set.SizeX,"ProfileX",warnings);if(!err.isEmpty())return err;
        err=configureAxis(C2,set.ProfileY,set.SizeY,"ProfileY",warnings);if(!err.isEmpty())return err;
        err=configureAxis(C3,set.ProfileZ,set.SizeZ,"ProfileZ",warnings);if(!err.isEmpty())return err;
        break;
    case AFloodSettings::Cylinder:
        if(Axis<0||Axis>2) return "Invalid cylinder axis";
        err=configureRadial(C1,set.ProfileRadial,0.5*set.InnerDiameter,0.5*set.OuterDiameter,2,"ProfileRadial",warnings);if(!err.isEmpty())return err;
        err=configureAxis(C2,set.ProfileAxial,set.Length,"ProfileAxial",warnings);if(!err.isEmpty())return err;
        break;
    case AFloodSettings::Sphere:
        err=configureRadial(C1,set.ProfileSphereRadial,0.5*set.SphereInnerDiameter,0.5*set.SphereOuterDiameter,3,"ProfileSphereRadial",warnings);if(!err.isEmpty())return err;
        break;
    default:return "Invalid flood shape";
    }
    for (int i=0;i<3;++i)
    {
        double half = Shape==AFloodSettings::Box ? (i==0?C1.Hi:(i==1?C2.Hi:C3.Hi)) : C1.Hi;
        if (Shape==AFloodSettings::Cylinder && i==Axis) half=C2.Hi;
        if (!std::isfinite(Center[i]-half) || !std::isfinite(Center[i]+half)) return "Flood region exceeds finite global coordinates";
    }
    Ready=true;return "";
}
bool AFloodRuntime::generatePosition(double * r) const
{
    if(!Ready)return false;
    ARandomHub & rh=ARandomHub::getInstance();
    double local[3]={0,0,0};
    if(Shape==AFloodSettings::Box) {local[0]=C1.sample();local[1]=C2.sample();local[2]=C3.sample();}
    else if(Shape==AFloodSettings::Cylinder)
    {
        const double radius=C1.sample(),phi=2*Pi*rh.uniform();
        local[Axis]=C2.sample();local[(Axis+1)%3]=radius*std::cos(phi);local[(Axis+2)%3]=radius*std::sin(phi);
    }
    else
    {
        const double radius=C1.sample(),mu=2*rh.uniform()-1,phi=2*Pi*rh.uniform(),sn=std::sqrt(std::max(0.0,1-mu*mu));
        local[0]=radius*sn*std::cos(phi);local[1]=radius*sn*std::sin(phi);local[2]=radius*mu;
    }
    for(int i=0;i<3;++i){r[i]=Center[i]+local[i];if(!std::isfinite(r[i]))return false;}
    return true;
}
