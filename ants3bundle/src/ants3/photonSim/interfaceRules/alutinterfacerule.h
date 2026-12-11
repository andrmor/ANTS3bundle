#ifndef ALUTINTERFACERULE_H
#define ALUTINTERFACERULE_H

#include "ainterfacerule.h"

#include <vector>
#include <array>
#include <memory>
#include <utility>

class AGeoMeshHandler;
class TVector3;

class ALutInterfaceRule : public AInterfaceRule
{
public:
    ALutInterfaceRule(int MatFrom, int MatTo);
    ~ALutInterfaceRule() override;

    EInterfaceRuleResult calculate(APhoton * Photon, const double * NormalVector) override;
    QString getType() const override {return "LUT";}
    QString getAbbreviation() const override {return "LUT";}
    QString getReportLine() const override;
    QString getLongReportLine() const override {return getReportLine();}
    QString getDescription() const override;
    bool canHaveRoughSurface() const override {return false;}

    static constexpr int FileSchema = 1;
    QString loadLUT(const QJsonObject & json, QString * warning = nullptr);
    void writeLUT(QJsonObject & json) const;
    const std::vector<double> & getIncidentAngles() const {return Angles;}
    AGeoMeshHandler * getMesh(bool reflection) const;
    std::array<double,3> getProbabilities(double theta) const;
    std::vector<double> getAngularWeights(double theta, bool reflection) const;

protected:
    void doWriteToJson(QJsonObject & json) const override {writeLUT(json);}
    bool doReadFromJson(const QJsonObject & json) override;
    QString doCheckOverrideData() override;

private:
    using DirectionTable = std::vector<std::pair<double,std::vector<double>>>;
    DirectionTable DataReflection;
    DirectionTable DataTransmission;
    std::vector<std::pair<double,double>> DataAbsorption;

    struct Row
    {
        std::array<double,3> Probabilities{};
        double Scale = 0;
        double Total = 0;
        std::vector<double> ReflectionCdf;
        std::vector<double> TransmissionCdf;
    };
    std::vector<Row> Rows;
    std::vector<double> Angles;
    std::unique_ptr<AGeoMeshHandler> MeshReflection;
    std::unique_ptr<AGeoMeshHandler> MeshTransmission;

    struct Bracket {size_t Lower; size_t Upper; double Fraction;};
    Bracket getBracket(double theta) const;
    QString parseLUT(const QJsonObject & json, QString & warning);
    static void reflectedLocalToGlobal(const TVector3 & nHat, const TVector3 & aHat, const TVector3 & local, TVector3 & global);
};

#endif // ALUTINTERFACERULE_H
