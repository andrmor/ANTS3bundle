#ifndef ASENSORHUB_H
#define ASENSORHUB_H

#include "asensormodel.h"
#include "avector.h"

#include <QString>
#include <QStringList>

#include <vector>

class AGeoObject;
class QJsonObject;

struct ASensorData
{
    AGeoObject * GeoObj     = nullptr;
    int          ModelIndex = 0;
    AVector3     Position   = {0, 0, 0};
};

class ASensorHub
{
public:
    static ASensorHub & getInstance();
    static const ASensorHub & getConstInstance();

    int countModels() const {return Models.size();}
    int countSensors() const {return SensorData.size();}
    int countSensorsOfModel(int iModel) const;

    ASensorModel       * model(int iModel);               // can return nullptr
    const ASensorModel * model(int iModel) const;         // can return nullptr

    QStringList getListOfModelNames() const;

    const ASensorModel * sensorModel(int iSensor) const; // can return nullptr
    const ASensorModel * sensorModelFast(int iSensor) const {return & Models[SensorData[iSensor].ModelIndex];}

    int     getModelIndex(int iSensor) const;

    void    clearSensors();
    void    registerNextSensor(ASensorData & sr);

    int     addNewModel();
    int     addModel(const ASensorModel & model);
    int     cloneModel(int iModel);

    QString removeModel(int iModel);

    AVector3 getPosition(int iSensor) const;
    AVector3 getPositionFast(int iSensor) const;

    double   getMinSize(int iSensor) const;     // obsolete
    double   getMinSizeFast(int iSensor) const; // obsolete

    AGeoObject * getGeoObject(int iSensor) const;

    bool    useSensorGains() const {return UseSensorGains;}
    double  getSensorGain(int iSensor) const {return SensorGains[iSensor];}

    QString checkModelReferences() const;
    QString checkCustomAssignmentSize() const;
    QString validateConfiguration() const; // after geometry and photon simulation settings are loaded
    QString updateRuntimeProperties(); // returns error

    void    writeToJson(QJsonObject & json) const;
    QString readFromJson(const QJsonObject & json);

    void    clear();

    double  getMaxQE(bool bWaveRes) const;

    const ASensorData * getSensorData(int iSensor) const;

    void shiftModelAssignemnt(int iModel);

private:
    ASensorHub();
    ~ASensorHub(){}

    ASensorHub(const ASensorHub&)            = delete;
    ASensorHub(ASensorHub&&)                 = delete;
    ASensorHub& operator=(const ASensorHub&) = delete;
    ASensorHub& operator=(ASensorHub&&)      = delete;

private:  // --> public?
    std::vector<ASensorModel> Models;

public:
    bool UseSensorGains = false;
    std::vector<double> SensorGains;

    bool CustomModelAssignmentEnabled = false;
    std::vector<int> CustomModelAssignmentArray;

private:
    // runtime - populated together with GeoManager, updated by updateRuntimeProperties()
    std::vector<ASensorData> SensorData;

};

#endif // ASENSORHUB_H
