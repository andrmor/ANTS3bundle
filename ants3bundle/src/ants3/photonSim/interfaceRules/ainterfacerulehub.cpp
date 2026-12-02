#include "ainterfacerulehub.h"
#include "ainterfacerule.h"
#include "amaterialhub.h"
#include "ajsontools.h"
#include "aerrorhub.h"
#include "ageometryhub.h"
#include "ageoobject.h"
#include "ageotype.h"

AInterfaceRuleHub::AInterfaceRuleHub() :
    MatHub(AMaterialHub::getConstInstance())
{
    clearRules();
}

AInterfaceRuleHub &AInterfaceRuleHub::getInstance()
{
    static AInterfaceRuleHub instance;
    return instance;
}

const AInterfaceRuleHub &AInterfaceRuleHub::getConstInstance()
{
    return getInstance();
}

AInterfaceRule * AInterfaceRuleHub::getVolumeRule(const TString & from, const TString & to) const
{
    auto it = VolumeRules.find({from, to});
    if (it != VolumeRules.end())
        return it->second;
    else return nullptr;
}

bool AInterfaceRuleHub::setMaterialRule(int matFrom, int matTo, AInterfaceRule * rule)
{
    if (matFrom < 0 || matFrom >= MaterialRules.size()) return false;
    std::vector<AInterfaceRule*> & vec = MaterialRules[matFrom];
    if (matTo < 0 || matTo >= vec.size()) return false;

    delete vec[matTo];
    vec[matTo] = rule;
    return true;
}

void AInterfaceRuleHub::setVolumeRule(const TString & from, const TString & to, AInterfaceRule * rule)
{
    VolumeRules[{from, to}] = rule;
}

bool AInterfaceRuleHub::isFromVolume(const TString & name) const
{
    return (VolumesFrom.find(name) != VolumesFrom.end());
}

bool AInterfaceRuleHub::isToVolume(const TString & name) const
{
    return (VolumesTo.find(name) != VolumesTo.end());
}

void AInterfaceRuleHub::removeVolumeRule(const TString & from, const TString & to)
{
    AInterfaceRule * old = getVolumeRule(from, to);
    delete old;
    VolumeRules.erase({from, to});
}

void AInterfaceRuleHub::moveVolumeRule(const TString & oldFrom, const TString & oldTo, const TString & newFrom, const TString & newTo)
{
    AInterfaceRule * rule = getVolumeRule(oldFrom, oldTo);
    VolumeRules.erase({oldFrom, oldTo});
    setVolumeRule(newFrom, newTo, rule);
}

void AInterfaceRuleHub::updateRuntimeProperties()
{
    for (auto & rv : MaterialRules)
        for (auto & r : rv)
            if (r) r->initializeWaveResolved();

    for (auto & r : VolumeRules)
        if (r.second) r.second->initializeWaveResolved();
}

void AInterfaceRuleHub::onMaterialRemoved(int iMat)
{
    const int size = MaterialRules.size();

    //delete rules from this material to other ones
    for (int iOther = 0; iOther < size; iOther++)
    {
        delete MaterialRules[iMat][iOther]; MaterialRules[iMat][iOther] = nullptr;
    }

    //delete rules from other materials to this one
    for (int iOther = 0; iOther < size; iOther++)
    {
        if (iOther == iMat) continue;

        delete MaterialRules[iOther][iMat]; MaterialRules[iOther][iMat] = nullptr;
        MaterialRules[iOther].erase(MaterialRules[iOther].begin() + iMat);
    }

    MaterialRules.erase(MaterialRules.begin() + iMat);

    // updating indexes of materials above iMat
    for (auto & rv : MaterialRules)
        for (auto & r : rv)
            if (r)
            {
                int iFrom = r->getMaterialFrom();
                int iTo   = r->getMaterialTo();

                if (iFrom > iMat) iFrom--;
                if (iTo   > iMat) iTo--;

                r->updateMatIndices(iFrom, iTo);
            }
}

void AInterfaceRuleHub::clearRules()
{
    for (auto & rv : MaterialRules)
        for (auto & r : rv)
            delete r;
    const int numMats = MatHub.countMaterials();
    MaterialRules.resize(numMats);
    for (auto & rv : MaterialRules)
        rv = std::vector<AInterfaceRule*>(numMats, nullptr);

    for (auto const & r : VolumeRules) delete r.second;
    VolumeRules.clear();
    VolumesFrom.clear();
    VolumesTo.clear();
}

void AInterfaceRuleHub::writeToJson(QJsonObject & json) const
{
    QJsonObject js;

    // Material to material
    {
        QJsonArray ar;
        for (auto & rv : MaterialRules)
            for (auto & r : rv)
                if (r)
                {
                    QJsonObject js;
                    r->writeToJson(js);
                    ar.append(js);
                }
        js["MaterialRules"] = ar;
    }

    // Volume to volume
    {
        QJsonArray ar;
        for (auto const & r : VolumeRules)
        {
            QJsonObject jj;
            const TString from = r.first.first;  jj["VolumeFrom"] = from.Data();
            const TString to   = r.first.second; jj["VolumeTo"]   = to  .Data();
            r.second->writeToJson(jj);
            ar.append(jj);
        }
        js["VolumeRules"] = ar;
    }

    json["InterfaceRules"] = js;
}

QString AInterfaceRuleHub::readFromJson(const QJsonObject & json)
{
    clearRules();

    QJsonObject js;
    bool ok = jstools::parseJson(json, "InterfaceRules", js);
    if (!ok) return "Config json does not contain settings for interface rules!";

    QString err = readMaterialRulesFromJson(js);
    if (!err.isEmpty()) return err;

    err = readVolumeRulesFromJson(js);
    if (!err.isEmpty()) return err;

    //emit rulesLoaded();
    return "";
}

QString AInterfaceRuleHub::readMaterialRulesFromJson(const QJsonObject & json)
{
    QJsonArray ar;
    jstools::parseJson(json, "MaterialRules", ar);
    for (int iAr = 0; iAr < ar.size(); iAr++)
    {
        QJsonObject js = ar[iAr].toObject();

        QString Model = "NotProvided";
        int MatFrom = -1;
        int MatTo   = -1;

        jstools::parseJson(js, "Model",   Model);
        jstools::parseJson(js, "MatFrom", MatFrom);
        jstools::parseJson(js, "MatTo",   MatTo);

        if (MatFrom < 0 || MatFrom >= MatHub.countMaterials())
            return QString("Bad material index %0\n").arg(MatFrom);
        if (MatTo < 0 || MatTo >= MatHub.countMaterials())
            return QString("Bad material index %0\n").arg(MatTo);
        AInterfaceRule * rule = AInterfaceRule::interfaceRuleFactory(Model, MatFrom, MatTo);
        if (!rule)
            return "Unknown rule model: " + Model + '\n';
        bool ok = rule->readFromJson(js);
        if (!ok)
        {
            delete rule;
            return QString("Failed to read rule (%0 %1 -> %2)\n").arg(Model).arg(MatFrom).arg(MatTo) + AErrorHub::getQError();
        }

        MaterialRules[MatFrom][MatTo] = rule;
    }

    return "";
}

QString AInterfaceRuleHub::readVolumeRulesFromJson(const QJsonObject & json)
{
    QJsonArray ar;
    bool ok = jstools::parseJson(json, "VolumeRules", ar);
    if (ok)
    {
        for (int i=0; i<ar.size(); i++)
        {
            QJsonObject js = ar[i].toObject();
            QString From = js["VolumeFrom"].toString();
            QString To   = js["VolumeTo"].toString();

            QString Model = "NotProvided";
            int MatFrom = 0;  // updated in runtime
            int MatTo   = 0;  // updated in runtime

            jstools::parseJson(js, "Model",   Model);
            jstools::parseJson(js, "MatFrom", MatFrom);
            jstools::parseJson(js, "MatTo",   MatTo);

            AInterfaceRule * rule = AInterfaceRule::interfaceRuleFactory(Model, MatFrom, MatTo);
            if (!rule) return "Unknown rule model: " + Model + '\n';
            bool ok = rule->readFromJson(js);
            if (!ok)
            {
                delete rule;
                return QString("Failed to read volume rule (%0 %1 -> %2)\n").arg(Model).arg(From).arg(To) + AErrorHub::getQError();
            }
            setVolumeRule(From.toLatin1().data(), To.toLatin1().data(), rule);
        }
    }

    return "";
}

void AInterfaceRuleHub::updateVolumesFromTo()
{
    VolumesFrom.clear();
    VolumesTo.clear();
    for (auto const & r : VolumeRules)
    {
        VolumesFrom.insert(r.first.first);
        VolumesTo  .insert(r.first.second);
    }
}

QString AInterfaceRuleHub::checkVolumeRuleNames() const
{
    if (VolumeRules.empty()) return "";

    AGeoObject * world = AGeometryHub::getConstInstance().World;
    if (!world) return "Cannot validate optical volume rules: geometry is not available";

    // Validate original geometry definitions, not the populated ROOT volumes.
    // Disabled objects and members of unused prototypes remain valid endpoints.
    const auto checkName = [world](const QString & name) -> QString
    {
        const AGeoObject * obj = world->findObjectByName(name);
        if (!obj) return "does not identify a geometry object (use an exact original object name)";
        if (!obj->NameWithoutSuffix.isEmpty())
            return QString("is a generated instance member; use the original prototype object name '%1'").arg(obj->NameWithoutSuffix);

        // The following objects do not create a physical TGeoVolume.
        const AGeoType * type = obj->Type;
        if (type->isPrototypeCollection() || type->isCompositeContainer() ||
            obj->isCompositeMemeber() || type->isHandlingSet() ||
            type->isHandlingArray() || type->isInstance() || type->isGroup())
            return "is not a physical volume definition";
        return "";
    };

    QString err;
    for (const auto & r : VolumeRules)
    {
        const QString from = QString::fromLatin1(r.first.first.Data());
        const QString to   = QString::fromLatin1(r.first.second.Data());
        const QString fromErr = checkName(from);
        const QString toErr   = checkName(to);
        if (!fromErr.isEmpty())
            err += QString("Optical volume rule '%1' -> '%2': source '%1' %3\n").arg(from, to, fromErr);
        if (!toErr.isEmpty())
            err += QString("Optical volume rule '%1' -> '%2': destination '%2' %3\n").arg(from, to, toErr);
    }
    return err;
}

QString AInterfaceRuleHub::checkAll()
{
    QString err;

    for (auto & rv : MaterialRules)
        for (auto & r : rv)
        {
            if (!r) continue;
            QString es = r->checkOverrideData();
            if (!es.isEmpty())
            {
                const QString matFrom = MatHub[r->getMaterialFrom()]->Name;
                const QString matTo   = MatHub[r->getMaterialTo()]  ->Name;
                err += QString("In interface rule from %1 to %2:\n").arg(matFrom, matTo) + es + "\n";
            }
        }

    for (auto & NNIpair : VolumeRules)
    {
        if (!NNIpair.second) continue;
        QString es = NNIpair.second->checkOverrideData();
        if (!es.isEmpty())
        {
            const std::pair<TString, TString> & np = NNIpair.first;
            err += QString("In interface rule from %1 to %2:\n").arg(np.first.Data(), np.second.Data()) + es + "\n";
        }
    }

    return err;
}

void AInterfaceRuleHub::onMaterialAdded()
{
    const int size = MaterialRules.size();
    for (auto & r : MaterialRules) r.push_back(nullptr);
    MaterialRules.push_back(std::vector<AInterfaceRule*>(size+1, nullptr));
}
