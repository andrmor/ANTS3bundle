#include "asensorhub.h"
#include "ageoobject.h"
#include "ageoshape.h"
#include "ajsontools.h"
#include "ageometryhub.h"
#include "ageospecial.h"
#include "aphotonsimhub.h"
#include "aerrorhub.h"
#include <cmath>
#include <utility>

ASensorHub & ASensorHub::getInstance()
{
    static ASensorHub instance;
    return instance;
}

const ASensorHub & ASensorHub::getConstInstance()
{
    return getInstance();
}

int ASensorHub::countSensorsOfModel(int iModel) const
{
    int num = 0;
    for (const ASensorData & dat : SensorData)
        if (dat.ModelIndex == iModel) num++;
    return num;
}

QStringList ASensorHub::getListOfModelNames() const
{
    QStringList list;
    list.reserve(Models.size());
    for (const auto & m : Models) list << m.Name;
    return list;
}

ASensorModel * ASensorHub::model(int iModel)
{
    if (iModel < 0 || iModel >= (int)Models.size()) return nullptr;
    return &Models[iModel];
}

const ASensorModel * ASensorHub::model(int iModel) const
{
    if (iModel < 0 || iModel >= (int)Models.size()) return nullptr;
    return &Models[iModel];
}

const ASensorModel * ASensorHub::sensorModel(int iSensor) const
{
    if (iSensor < 0 || iSensor >= (int)SensorData.size()) return nullptr;
    const int & iModel = SensorData[iSensor].ModelIndex;
    if (iModel < 0 || iModel >= (int)Models.size()) return nullptr;
    return &Models[iModel];
}

int ASensorHub::getModelIndex(int iSensor) const
{
    if (iSensor < 0 || iSensor >= (int)SensorData.size()) return -1;
    return SensorData[iSensor].ModelIndex;
}

int ASensorHub::addNewModel()
{
    Models.push_back(ASensorModel());
    return Models.size()-1;
}

int ASensorHub::addModel(const ASensorModel & model)
{
    Models.push_back(model);
    return Models.size()-1;
}

int ASensorHub::cloneModel(int iModel)
{
    if (iModel < 0 || iModel >= (int)Models.size()) return -1;
    ASensorModel newModel = Models[iModel];
    newModel.Name += "_Clone";
    Models.push_back(newModel);
    return Models.size()-1;
}

// Traverse the complete stored tree, including inactive volumes and uninstantiated prototypes.
static const AGeoObject * findSensorModelReference(const AGeoObject * obj, int iModel)
{
    if (!obj) return nullptr;
    if (obj->isSensor() && static_cast<const AGeoSensor*>(obj->Role)->SensorModel == iModel)
        return obj;
    for (const AGeoObject * child : obj->HostedObjects)
        if (const AGeoObject * found = findSensorModelReference(child, iModel)) return found;
    return nullptr;
}

static QString checkSensorModelReferences(const AGeoObject * obj, int numModels)
{
    if (!obj) return "";
    if (obj->isSensor())
    {
        const int index = static_cast<const AGeoSensor*>(obj->Role)->SensorModel;
        if (index < 0 || index >= numModels)
            return QString("Geometry object '%1' has invalid sensor model index %2").arg(obj->Name).arg(index);
    }
    for (const AGeoObject * child : obj->HostedObjects)
    {
        const QString err = checkSensorModelReferences(child, numModels);
        if (!err.isEmpty()) return err;
    }
    return "";
}

QString ASensorHub::checkModelReferences() const
{
    const QString err = checkSensorModelReferences(AGeometryHub::getInstance().World, countModels());
    if (!err.isEmpty()) return err;
    for (size_t i = 0; i < CustomModelAssignmentArray.size(); ++i)
    {
        const int index = CustomModelAssignmentArray[i];
        if (index < 0 || index >= countModels())
            return QString("Custom sensor model assignment %1 has invalid model index %2").arg(qulonglong(i)).arg(index);
    }
    return "";
}

QString ASensorHub::checkCustomAssignmentSize() const
{
    if (CustomModelAssignmentEnabled && CustomModelAssignmentArray.size() != SensorData.size())
        return QString("Custom sensor model assignment size mismatch: %1 assignments for %2 physical sensors")
                .arg(qulonglong(CustomModelAssignmentArray.size())).arg(countSensors());
    return "";
}

QString ASensorHub::removeModel(int iModel)
{
    if (iModel < 0 || iModel >= (int)Models.size())
        return "Invalid model index";
    if (Models.size() < 2)
        return "Cannot remove the last remaining model";
    if (const AGeoObject * obj = findSensorModelReference(AGeometryHub::getInstance().World, iModel))
        return QString("Cannot remove: sensor model is referenced by geometry object '%1'").arg(obj->Name);
    for (int assigned : CustomModelAssignmentArray)
        if (assigned == iModel) return "Cannot remove: sensor model is referenced by the custom assignment array";
    if (countSensorsOfModel(iModel) > 0)
        return "Cannot remove: there are sensors of this model";

    Models.erase(Models.begin() + iModel);
    shiftModelAssignemnt(iModel);

    return "";
}

void ASensorHub::shiftModelAssignemnt(int iModel)
{
    for (int & iAssigned : CustomModelAssignmentArray)
        if (iAssigned > iModel) iAssigned--;

    AGeometryHub::getInstance().shiftSensorModelsOnRemoveModel(iModel);
    AGeometryHub::getInstance().populateGeoManager();
}

AVector3 ASensorHub::getPosition(int iSensor) const
{
    if (iSensor < 0 || iSensor >= (int)SensorData.size()) return {0,0,0};
    return getPositionFast(iSensor);
}

AVector3 ASensorHub::getPositionFast(int iSensor) const
{
    return SensorData[iSensor].Position;
}

double ASensorHub::getMinSize(int iSensor) const
{
    if (iSensor < 0 || iSensor >= (int)SensorData.size())
    {
        qWarning() << "Invalid sensor index in ASensorHub::getMinSize()";
        return 1000;
    }
    return getMinSizeFast(iSensor);
}

double ASensorHub::getMinSizeFast(int iSensor) const
{
    return SensorData[iSensor].GeoObj->Shape->minSize();
}

AGeoObject * ASensorHub::getGeoObject(int iSensor) const
{
    if (iSensor < 0 || iSensor >= (int)SensorData.size()) return nullptr;
    return SensorData[iSensor].GeoObj;
}

namespace
{
    QString checkGainValues(const std::vector<double> & gains)
    {
        for (double gain : gains)
            if (!std::isfinite(gain) || gain < 0) return "Sensor gains must be finite and nonnegative";
        return "";
    }

    QString checkGainCount(size_t numGains, int numSensors)
    {
        if (numGains != static_cast<size_t>(numSensors))
            return QString("Sensor gain vector has invalid size: %1 gains for %2 physical sensors")
                    .arg(qulonglong(numGains)).arg(numSensors);
        return "";
    }
}

QString ASensorHub::validateConfiguration() const
{
    const bool waveResolved = APhotonSimHub::getConstInstance().Settings.WaveSet.Enabled;
    for (int iMod = 0; iMod < countModels(); ++iMod)
    {
        const ASensorModel & m = Models[iMod];
        const QString err = m.checkPDE_spectral();
        if (err.isEmpty()) continue;
        const QString msg = QString("Sensor model '%1' (index %2): spectral PDE: %3").arg(m.Name).arg(iMod).arg(err);
        if (waveResolved) return msg;
        AErrorHub::addQWarning(msg + ". Wavelength resolution is disabled; spectral data retained.");
    }

    const QString assignmentWarning = checkCustomAssignmentSize();
    if (!assignmentWarning.isEmpty())
        AErrorHub::addQWarning(assignmentWarning + ". Optical simulation requires a complete assignment.");
    if (UseSensorGains)
    {
        const QString gainWarning = checkGainCount(SensorGains.size(), countSensors());
        if (!gainWarning.isEmpty())
            AErrorHub::addQWarning(gainWarning + ". Optical simulation requires a complete gain vector.");
    }
    return "";
}

QString ASensorHub::updateRuntimeProperties()
{
    for (ASensorData & sd : SensorData)
    {
        const int & index = sd.ModelIndex;
        if (index < 0 || index >= (int)Models.size())
            return QString("Light sensor is assigned an invalid model index (%0)").arg(index);
    }

    for (int iMod = 0; iMod < Models.size(); iMod++)
    {
        ASensorModel & model = Models[iMod];

        std::vector<int> seenSensorMats;
        for (ASensorData & sd : SensorData)
        {
            if (sd.ModelIndex != iMod) continue;
            int iMat = sd.GeoObj->Material;
            if (std::find(seenSensorMats.begin(), seenSensorMats.end(), iMat) == seenSensorMats.end()) seenSensorMats.push_back(iMat);
        }
        if (seenSensorMats.empty()) continue; // unassigned models do not participate in simulation

        QString err = model.updateRuntimeProperties(seenSensorMats);
        if (!err.isEmpty()) return QString("Sensor model '%1' (index %2): %3").arg(model.Name).arg(iMod).arg(err);
    }

    if (UseSensorGains)
    {
        const QString sizeError = checkGainCount(SensorGains.size(), countSensors());
        if (!sizeError.isEmpty()) return sizeError;
        const QString valueError = checkGainValues(SensorGains);
        if (!valueError.isEmpty()) return valueError;
    }

    return "";
}

void ASensorHub::writeToJson(QJsonObject & json) const
{
    QJsonObject mainJs;

    // Models
    {
        QJsonArray ar;
        for (const ASensorModel & m : Models)
        {
            QJsonObject js;
            m.writeToJson(js);
            ar.push_back(js);
        }
        mainJs["Models"] = ar;
    }

    // Custom model assignment
    {
        QJsonObject js;
            js["Enabled"] = CustomModelAssignmentEnabled;
            QJsonArray ar;
                for (int iModel : CustomModelAssignmentArray) ar << iModel;
            js["ModelAssignment"] = ar;
        mainJs["CustomModelAssignment"] = js;
    }

    // Gains
    {
        QJsonObject js;
            js["Enabled"] = UseSensorGains;
            QJsonArray ar;
            for (double gain : SensorGains)
                ar.push_back(gain);
            js["Gains"] = ar;
        mainJs["SensorGains"] = js;
    }

    json["Sensors"] = mainJs;
}

QString ASensorHub::readFromJson(const QJsonObject & json)
{
    Models.clear();
    CustomModelAssignmentEnabled = false;
    CustomModelAssignmentArray.clear();

    QJsonObject mainJs;
    bool ok = jstools::parseJson(json, "Sensors", mainJs);
    if (!ok)
    {
        qWarning() << "No sensor models are defined, adding an ideal PMT"; // runtime check will catch
        Models.push_back(ASensorModel());
    }
    else
    {
        QJsonArray ar;
        jstools::parseJson(mainJs, "Models", ar);
        Models.reserve(ar.size());

        for (int i = 0; i < ar.size(); i++)
        {
            const QJsonObject js = ar[i].toObject();
            ASensorModel model;
            QString err = model.readFromJson(js);
            if (!err.isEmpty()) return err;
            Models.push_back(model);
        }
    }

    // Custom model assignment. The new representation takes precedence over the old one.
    {
        const int maxModel = Models.size() - 1;
        QJsonValue assignment;
        if (mainJs.contains("CustomModelAssignment"))
        {
            if (!mainJs["CustomModelAssignment"].isObject()) return "Custom sensor model assignment must be an object";
            const QJsonObject js = mainJs["CustomModelAssignment"].toObject();
            if (js.contains("Enabled") && !js["Enabled"].isBool())
                return "Custom sensor model assignment Enabled must be boolean";
            jstools::parseJson(js, "Enabled", CustomModelAssignmentEnabled);
            assignment = js.value("ModelAssignment");
        }
        else if (mainJs.contains("ModelAssignment"))
        {
            assignment = mainJs.value("ModelAssignment");
            if (!assignment.isArray()) return "Legacy sensor model assignment must be an array";
            CustomModelAssignmentEnabled = !assignment.toArray().isEmpty();
        }
        else assignment = QJsonValue(QJsonValue::Undefined);

        QString err;
        if (!assignment.isUndefined() && !assignment.isArray())
            err = "Custom sensor model assignment must be an array";
        else
        {
            const QJsonArray ar = assignment.toArray();
            for (const QJsonValue value : ar)
            {
                const int iMod = value.toInt(-1);
                if (iMod < 0 || iMod > maxModel)
                {
                    err = "Bad model index(es) in loaded custom sensor model assignment";
                    break;
                }
                CustomModelAssignmentArray.push_back(iMod);
            }
        }
        if (!err.isEmpty())
        {
            if (CustomModelAssignmentEnabled) return err;
            CustomModelAssignmentArray.clear();
            AErrorHub::addQWarning(err + ". Custom assignment is disabled; array cleared.");
        }
    }

    // Gains
    {
        UseSensorGains = false;
        SensorGains.clear();
        QJsonObject js;
        if (mainJs.contains("SensorGains") && !mainJs["SensorGains"].isObject())
            return "Sensor gains settings must be an object";
        if (jstools::parseJson(mainJs, "SensorGains", js))
        {
            if (js.contains("Enabled") && !js["Enabled"].isBool()) return "Sensor gains Enabled must be boolean";
            jstools::parseJson(js, "Enabled", UseSensorGains);
            QString err;
            std::vector<double> gains;
            if (js.contains("Gains") && !js["Gains"].isArray()) err = "Sensor gains must be an array";
            else
            {
                const QJsonArray ar = js.value("Gains").toArray();
                gains.reserve(ar.size());
                for (const QJsonValue value : ar)
                {
                    if (!value.isDouble() || !std::isfinite(value.toDouble()))
                    {
                        err = "Sensor gains must be finite numeric values";
                        break;
                    }
                    gains.push_back(value.toDouble());
                }
            }
            if (!err.isEmpty())
            {
                if (UseSensorGains) return err;
                AErrorHub::addQWarning(err + ". Sensor gains are disabled; array cleared.");
            }
            else
            {
                const QString valueError = checkGainValues(gains);
                if (!valueError.isEmpty())
                {
                    if (UseSensorGains) return valueError;
                    AErrorHub::addQWarning(valueError + ". Sensor gains are disabled; values retained.");
                }
                SensorGains = std::move(gains);
            }
        }
    }

    return "";
}

void ASensorHub::clear()
{
    Models.clear();
    Models.resize(1);
    Models.front().Name = "Ideal";

    UseSensorGains = false;
    SensorGains.clear();

    CustomModelAssignmentEnabled = false;
    CustomModelAssignmentArray.clear();

    clearSensors();
}

double ASensorHub::getMaxQE(bool bWaveRes) const
{
    double maxQE = 0;
    for (const ASensorData & SM : SensorData)
    {
        const int & iModel = SM.ModelIndex;
        if (iModel < 0 || iModel >= (int)Models.size()) continue;
        double modelMaxQE = Models[iModel].getMaxQE(bWaveRes);
        if (modelMaxQE > maxQE) maxQE = modelMaxQE;
    }
    //qDebug() << "----- Max QE:" << maxQE;
    return maxQE;
}

const ASensorData *ASensorHub::getSensorData(int iSensor) const
{
    if (iSensor > -1 && iSensor < SensorData.size()) return &(SensorData[iSensor]);
    return nullptr;
}

ASensorHub::ASensorHub()
{
    Models.resize(1);
    Models.front().Name = "Ideal";
}

void ASensorHub::clearSensors()
{
    SensorData.clear();
}

void ASensorHub::registerNextSensor(ASensorData & sr)
{
    if (CustomModelAssignmentEnabled)
    {
        const size_t index = SensorData.size();
        sr.ModelIndex = ( index < CustomModelAssignmentArray.size() ? CustomModelAssignmentArray[index]
                                                                    : 0 );
    }

    SensorData.push_back(sr);
}
