#include "aphotonfunctionalhub.h"
#include "ageometryhub.h"
#include "ageoobject.h"
#include "aerrorhub.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QSet>

#include <algorithm>
#include <utility>

APhotonFunctionalHub & APhotonFunctionalHub::getInstance()
{
    static APhotonFunctionalHub instance;
    return instance;
}

const APhotonFunctionalHub & APhotonFunctionalHub::getConstInstance()
{
    return getInstance();
}

static APhotonFunctionalModel * geometryModel(int index)
{
    const auto & objects = AGeometryHub::getConstInstance().PhotonFunctionals;
    if (index < 0 || size_t(index) >= objects.size()) return nullptr;
    return std::get<0>(objects[index])->getDefaultPhotonFunctionalModel();
}

void APhotonFunctionalRecord::writeToJson(QJsonObject & json) const
{
    json["Index"] = Index;
    if (LinkedTo >= 0) json["LinkedTo"] = LinkedTo;
    if (Disabled) json["Disabled"] = true;
    if (Model)
    {
        QJsonObject js;
            Model->writeToJson(js);
        json["Model"] = js;
    }
}

QString APhotonFunctionalRecord::readFromJson(const QJsonObject & json)
{
    Index = json.value("Index").toInt(-1);
    if (Index < 0) return "Expected a nonnegative integer Index";
    if (json.contains("LinkedTo"))
    {
        LinkedTo = json.value("LinkedTo").toInt(-1);
        if (LinkedTo < 0) return "Expected a nonnegative integer LinkedTo";
    }
    if (json.contains("Disabled") && !json.value("Disabled").isBool())
        return "Disabled must be a boolean";
    Disabled = json.value("Disabled").toBool();
    if (Disabled && LinkedTo >= 0) return "A disabled endpoint cannot have an outgoing connection";

    if (json.contains("Model"))
    {
        QJsonObject js = json.value("Model").toObject();
        QString error = APhotonFunctionalModel::validateJson(js);
        if (!error.isEmpty()) return error;
        Model.reset(APhotonFunctionalModel::factory(js));
        // Older writers always stored LinkedTo for local models. The tracer ignored it.
        if (!Model->isLink()) LinkedTo = -1;
    }
    if (!Model && !Disabled && LinkedTo < 0) return "Empty assignment";
    return "";
}

void APhotonFunctionalHub::writeToJson(QJsonObject & json) const
{
    QJsonObject js;
        QJsonArray ar;
        for (const APhotonFunctionalRecord & rec : OverritenRecords)
        {
            QJsonObject entry;
                rec.writeToJson(entry);
            ar.append(entry);
        }
        js["OverritenRecords"] = ar;
    json["PhotonFunctional"] = js;
}

QString APhotonFunctionalHub::readFromJson(const QJsonObject & json)
{
    const QJsonValue section = json.value("PhotonFunctional");
    if (!section.isUndefined() && !section.isObject()) return "PhotonFunctional must be an object";
    const QJsonValue records = section.toObject().value("OverritenRecords");
    if (!records.isUndefined() && !records.isArray()) return "PhotonFunctional.OverritenRecords must be an array";

    std::vector<APhotonFunctionalRecord> parsed;
    QSet<int> seen;
    const QJsonArray ar = records.toArray();
    for (int i = 0; i < ar.size(); ++i)
    {
        APhotonFunctionalRecord rec;
        const QString error = rec.readFromJson(ar.at(i).toObject());
        if (!error.isEmpty()) return QString("Photon functional record %1: %2").arg(i).arg(error);
        if (seen.contains(rec.Index)) return QString("Duplicate photon functional index %1").arg(rec.Index);
        seen.insert(rec.Index);
        parsed.push_back(std::move(rec));
    }
    RuntimeData.clear();
    OverritenRecords = std::move(parsed);
    return "";
}

const APhotonFunctionalRecord * APhotonFunctionalHub::findRecord(int index) const
{
    for (const auto & rec : OverritenRecords)
        if (rec.Index == index) return &rec;
    return nullptr;
}

APhotonFunctionalModel * APhotonFunctionalHub::findModel(int index) const
{
    const auto * rec = findRecord(index);
    if (rec && rec->Model) return rec->Model.get();
    return geometryModel(index);
}

bool APhotonFunctionalHub::hasIncoming(int index) const
{
    for (const auto & rec : OverritenRecords)
        if (rec.LinkedTo == index) return true;
    return false;
}

APhotonFunctionalRecord & APhotonFunctionalHub::edit(int index)
{
    RuntimeData.clear();
    for (auto & rec : OverritenRecords)
        if (rec.Index == index) return rec;

    OverritenRecords.emplace_back();
    OverritenRecords.back().Index = index;
    return OverritenRecords.back();
}

void APhotonFunctionalHub::prune()
{
    RuntimeData.clear();
    auto empty = [](const APhotonFunctionalRecord & rec)
    {
        return !rec.Model && rec.LinkedTo < 0 && !rec.Disabled;
    };
    OverritenRecords.erase(std::remove_if(OverritenRecords.begin(), OverritenRecords.end(), empty),
                           OverritenRecords.end());
}

QString APhotonFunctionalHub::checkConnection(int from, int to) const
{
    auto * source = geometryModel(from);
    if (!source || !source->isLink()) return QString("Functional %1 is not a linking object").arg(from);
    if (!geometryModel(to)) return QString("Invalid destination index %1").arg(to);
    const auto * rec = findRecord(from);
    if (rec && rec->LinkedTo >= 0 && rec->LinkedTo != to)
        return QString("Functional %1 is already linked to %2. Disconnect it first.").arg(from).arg(rec->LinkedTo);
    return source->checkLinkingConsistency(from, to);
}

QString APhotonFunctionalHub::apply(int index, const APhotonFunctionalModel * model, int to, bool bidirectional)
{
    const auto * base = geometryModel(index);
    if (!base) return QString("Invalid photon functional index %1").arg(index);
    if (model)
    {
        if (model->getType() != base->getType())
            return QString("Functional %1 requires model %2").arg(index).arg(base->getType());
        QString error = model->checkModel();
        if (!error.isEmpty()) return error;
    }
    if (to < 0 && (!model || bidirectional || to != -1)) return "Invalid destination index";
    if (to >= 0)
    {
        QString error = checkConnection(index, to);
        if (!error.isEmpty()) return error;
        if (bidirectional)
        {
            error = checkConnection(to, index);
            if (!error.isEmpty()) return error;
        }
    }

    // Commit only after checking both directions. Adding a record may reallocate the vector.
    if (model) edit(index).Model.reset(APhotonFunctionalModel::clone(model));
    if (to >= 0)
    {
        auto & source = edit(index);
        source.LinkedTo = to;
        source.Disabled = false;
        if (bidirectional) edit(to).LinkedTo = index;
        const auto * destination = findRecord(to);
        if (destination && destination->Disabled)
        {
            edit(to).Disabled = false;
            prune();
        }
    }
    return "";
}

QString APhotonFunctionalHub::disconnect(int index)
{
    if (!geometryModel(index)) return QString("Invalid photon functional index %1").arg(index);
    if (findRecord(index)) edit(index).LinkedTo = -1;
    prune();
    return "";
}

QString APhotonFunctionalHub::resetModel(int index)
{
    if (!geometryModel(index)) return QString("Invalid photon functional index %1").arg(index);
    if (findRecord(index)) edit(index).Model.reset();
    prune();
    return "";
}

QString APhotonFunctionalHub::setDisabled(int index, bool disabled)
{
    auto * model = geometryModel(index);
    if (!model || !model->isLink()) return QString("Functional %1 is not a linking object").arg(index);
    const auto * rec = findRecord(index);
    if (disabled && ((rec && rec->LinkedTo >= 0) || hasIncoming(index)))
        return QString("Disconnect all links to and from functional %1 before disabling it").arg(index);
    if (disabled || rec) edit(index).Disabled = disabled;
    prune();
    return "";
}

std::vector<int> APhotonFunctionalHub::unconnected(const QString & name) const
{
    QSet<int> connected;
    for (const auto & rec : OverritenRecords)
        if (rec.LinkedTo >= 0)
        {
            connected.insert(rec.Index);
            connected.insert(rec.LinkedTo);
        }

    std::vector<int> result;
    const auto & objects = AGeometryHub::getConstInstance().PhotonFunctionals;
    for (int i = 0; i < int(objects.size()); ++i)
    {
        const auto * model = geometryModel(i);
        if (!model || !model->isLink() || connected.contains(i)) continue;
        if (name.isEmpty() || std::get<0>(objects[i])->templateName() == name)
            result.push_back(i);
    }
    return result;
}

int APhotonFunctionalHub::disableUnconnected(const QString & name)
{
    const auto indices = unconnected(name);
    for (int index : indices) edit(index).Disabled = true;
    return int(indices.size());
}

void APhotonFunctionalHub::clearConnections()
{
    for (auto & rec : OverritenRecords)
    {
        rec.LinkedTo = -1;
        rec.Disabled = false;
    }
    prune();
}

void APhotonFunctionalHub::clearAllRecords()
{
    RuntimeData.clear();
    OverritenRecords.clear();
}

void APhotonFunctionalHub::removeInvalidRecords()
{
    for (auto & rec : OverritenRecords)
    {
        if (rec.LinkedTo >= 0 && !geometryModel(rec.LinkedTo)) rec.LinkedTo = -1;
        if (!geometryModel(rec.Index))
        {
            rec.Model.reset();
            rec.LinkedTo = -1;
            rec.Disabled = false;
        }
    }
    prune();
}

QString APhotonFunctionalHub::checkAssignment(int index) const
{
    auto * base = geometryModel(index);
    if (!base) return QString("Unknown functional index %1").arg(index);
    const auto * rec = findRecord(index);
    auto * model = rec && rec->Model ? rec->Model.get() : base;
    if (model->getType() != base->getType())
        return QString("Model %1 cannot override %2").arg(model->getType(), base->getType());

    const int to = rec ? rec->LinkedTo : -1;
    if (rec && rec->Disabled)
    {
        if (!base->isLink()) return "Only linking models can be disabled";
        if (to >= 0 || hasIncoming(index)) return "Disabled functional has a connection";
        return "";
    }

    QString error = model->checkModel();
    if (!error.isEmpty()) return error;
    if (!model->isLink()) return to < 0 ? QString() : QString("Unexpected outgoing link");
    if (to < 0) return "Missing outgoing connection";
    return checkConnection(index, to);
}

QString APhotonFunctionalHub::checkRecordsReadyForRun() const
{
    for (const auto & rec : OverritenRecords)
        if (!geometryModel(rec.Index)) return QString("Unknown photon functional index %1").arg(rec.Index);

    const int count = int(AGeometryHub::getConstInstance().PhotonFunctionals.size());
    for (int i = 0; i < count; ++i)
    {
        const QString error = checkAssignment(i);
        if (!error.isEmpty()) return QString("Photon functional %1: %2").arg(i).arg(error);
    }
    return "";
}

bool APhotonFunctionalHub::updateRuntimeProperties()
{
    RuntimeData.clear();
    const QString error = checkRecordsReadyForRun();
    if (!error.isEmpty())
    {
        AErrorHub::addQError(error);
        return false;
    }

    const size_t count = AGeometryHub::getConstInstance().PhotonFunctionals.size();
    RuntimeData.resize(count);
    for (size_t i = 0; i < count; ++i)
    {
        const auto * rec = findRecord(int(i));
        if (rec && rec->Disabled) continue; // normal material and boundary transport

        ATunnelRuntimeData & data = RuntimeData[i];
        data.isTrigger = true;
        data.Model = rec && rec->Model ? rec->Model.get() : geometryModel(int(i));
        data.LinkedIndex = data.Model->isLink() ? size_t(rec->LinkedTo) : i;
        const QString err = data.Model->updateRuntimeProperties(int(i));
        if (!err.isEmpty())
        {
            AErrorHub::addQError(QString("Photon functional %1: %2").arg(i).arg(err));
            RuntimeData.clear();
            return false;
        }
    }
    return true;
}
