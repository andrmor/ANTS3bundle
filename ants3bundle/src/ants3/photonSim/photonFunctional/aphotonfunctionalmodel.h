#ifndef APHOTONFUNCTIONALMODEL_H
#define APHOTONFUNCTIONALMODEL_H

#include <QString>

#include <vector>

class QJsonObject;
class QRegularExpression;
class AGeoObject;
class AMaterial;

class APhotonExchangeData
{
public:
    double LocalPosition[3];
    double LocalDirection[3];
    int    WaveIndex;
    double Time;
};

class APhotonFunctionalModel
{
public:
    APhotonFunctionalModel(){}
    virtual ~APhotonFunctionalModel(){}

    virtual QString getType() const = 0;
    virtual bool isLink() const {return false;}  // true: teleports photons to another object, so needs two indexes

    // Always check intrinsic constraints. For run readiness also check settings
    // activated by the current simulation configuration. Do not prepare runtime data here.
    virtual QString updateGeoConstRelatedProperties() {return "";}
    virtual bool isGeoConstInUse(const QRegularExpression &) const {return false;}
    virtual void replaceGeoConstName(const QRegularExpression &, const QString &) {}

    virtual QString checkModel(bool /*checkReadyForRun*/) const {return "";}

    void writeToJson(QJsonObject & json) const;
    void readFromJson(const QJsonObject & json);

    virtual void writeSettingsToJson(QJsonObject & /*json*/) const {}
    virtual void readSettingsFromJson(const QJsonObject & /*json*/) {}

    virtual QString printSettingsToString() const = 0; // used in gui / scripting

    virtual QString updateRuntimeProperties(int /*iModel*/) {return "";} // iModel is the index of the functional object record; if -1, some runtime properties will not be updated!
    virtual QString checkLinkingConsistency(size_t /*iModelFrom*/, size_t /*iModelTo*/) {return "";}

    virtual bool applyModel(APhotonExchangeData & photonData, int index, int linkedToIndex) = 0;
    // photonData on call contains Trigger data, on return should return data for Target
    // true = continue tracing; false = kill this photon

    static QStringList getKnownModels();
    static QString validateJson(const QJsonObject & json);
    static APhotonFunctionalModel * factory(const QString & type);
    static APhotonFunctionalModel * factory(QJsonObject & json);
    static APhotonFunctionalModel * clone(const APhotonFunctionalModel * other);
};

class APFM_Dummy : public APhotonFunctionalModel
{
    QString getType() const override {return QStringLiteral("Dummy");}

    QString printSettingsToString() const override {return "";}

    bool applyModel(APhotonExchangeData &, int, int) override {return true;}
};

class APFM_OpticalFiber : public APhotonFunctionalModel
{
public:
    APFM_OpticalFiber(){}

    QString getType() const override {return QStringLiteral("OpticalFiber");}
    bool isLink() const override {return true;}

    QString checkModel(bool checkReadyForRun) const override;
    static QString checkSpectrum(const std::vector<std::pair<double,double>> & spectrum);

    void writeSettingsToJson(QJsonObject & json) const override;
    void readSettingsFromJson(const QJsonObject & json) override;

    QString printSettingsToString() const override;

    QString updateRuntimeProperties(int iModel) override;
    QString checkLinkingConsistency(size_t iModelFrom, size_t iModelTo) override;

    bool applyModel(APhotonExchangeData & photonData, int index, int linkedToIndex) override;

    QString updateGeoConstRelatedProperties() override;
    bool isGeoConstInUse(const QRegularExpression & nameRegExp) const override;
    void replaceGeoConstName(const QRegularExpression & nameRegExp, const QString & newName) override;

    double Length_mm = 100.0;
    QString strLength_mm;

    double CutOffAngle_deg = 80.0;
    std::vector<std::pair<double,double>> CutOffAngleSpectrum_deg;

    // runtime
    std::vector<double> _cutOffAngleSpectrumBinned;
    double _radius = 0;
    double _halfLength = 0; // half-length of the trigger object, used to reject side-wall entries
    const AMaterial * _material = nullptr;

private:
    QString LengthError;
};

class APFM_ThinLens : public APhotonFunctionalModel
{
public:
    QString getType() const override {return QStringLiteral("ThinLens");}

    QString checkModel(bool checkReadyForRun) const override;
    static QString checkSpectrum(const std::vector<std::pair<double,double>> & spectrum);

    void writeSettingsToJson(QJsonObject & json) const override;
    void readSettingsFromJson(const QJsonObject & json) override;

    QString printSettingsToString() const override;

    QString updateRuntimeProperties(int /*iModel*/) override;

    bool applyModel(APhotonExchangeData & photonData, int index, int linkedToIndex) override;

    double FocalLength_mm = 10.0;
    std::vector<std::pair<double,double>> FocalLengthSpectrum_mm;

    // runtime
    std::vector<double> _FocalLengthBinned;
};

class APFM_Filter : public APhotonFunctionalModel
{
public:
    QString getType() const override {return QStringLiteral("Filter");}

    QString checkModel(bool checkReadyForRun) const override;
    static QString checkSpectrum(const std::vector<std::pair<double,double>> & spectrum);

    void writeSettingsToJson(QJsonObject & json) const override;
    void readSettingsFromJson(const QJsonObject & json) override;

    QString printSettingsToString() const override;

    QString updateRuntimeProperties(int /*iModel*/) override;

    bool applyModel(APhotonExchangeData & photonData, int index, int linkedToIndex) override;

    bool   Gray = true;
    double GrayTransmission = 0.5;
    std::vector<std::pair<double,double>> TransmissionSpectrum;

    // runtime
    std::vector<double> _TransmissionBinned;
};

class APFM_WireGrid : public APhotonFunctionalModel
{
public:
    QString getType() const override {return QStringLiteral("WireGrid");}

    enum EField {Diameter, PitchX, PitchY, ShiftX, ShiftY, NumFields};
    bool Crossed = true;
    double Value_mm[NumFields] = {0.1, 1.0, 1.0, 0.0, 0.0};
    QString Expression[NumFields];

    bool isActive(int field) const {return Crossed || (field != PitchY && field != ShiftY);}
    static QString fieldName(int field);
    static QString validateSettings(const QJsonObject & json);
    void writeSettingsToJson(QJsonObject & json) const override;
    void readSettingsFromJson(const QJsonObject & json) override;
    QString printSettingsToString() const override;

    QString updateGeoConstRelatedProperties() override;
    bool isGeoConstInUse(const QRegularExpression & nameRegExp) const override;
    void replaceGeoConstName(const QRegularExpression & nameRegExp, const QString & newName) override;

    QString checkModel(bool checkReadyForRun) const override;
    QString updateRuntimeProperties(int index) override;
    bool applyModel(APhotonExchangeData & photonData, int index, int linkedToIndex) override;

private:
    QString ExpressionError;

    static double firstHit(double x, double z, double vx, double vz, double radius, double pitch, double shift);
};

#endif // APHOTONFUNCTIONALMODEL_H
