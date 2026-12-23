#include "aphotonfunctionalhub.h"
#include "ageometryhub.h"
#include "ageoobject.h"
#include "aerrorhub.h"

#include <QJsonArray>
#include <QJsonDocument>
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

static QString invalidField(const QString & key, const QJsonValue & value, const QString & expected)
{
    if (value.isUndefined()) return QString("Missing field \"%1\".").arg(key);
    const QByteArray json = QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact);
    return QString("\"%1\" must be %2. Received %3.").arg(key, expected, QString::fromUtf8(json.mid(1, json.size()-2)));
}

QString APhotonFunctionalRecord::readFromJson(const QJsonObject & json)
{
    Index = json.value("Index").toInt(-1);
    if (Index < 0) return invalidField("Index", json.value("Index"), "a nonnegative integer");
    if (json.contains("LinkedTo"))
    {
        LinkedTo = json.value("LinkedTo").toInt(-1);
        if (LinkedTo < 0) return invalidField("LinkedTo", json.value("LinkedTo"), "a nonnegative integer");
    }
    if (json.contains("Disabled") && !json.value("Disabled").isBool())
        return invalidField("Disabled", json.value("Disabled"), "a Boolean (true or false)");
    Disabled = json.value("Disabled").toBool();
    if (Disabled && LinkedTo >= 0) return QString("Disabled status conflicts with the outgoing connection to photon functional %1.").arg(LinkedTo);

    if (json.contains("Model"))
    {
        if (!json.value("Model").isObject()) return "\"Model\" must be a JSON object.";
        QJsonObject js = json.value("Model").toObject();
        QString error = APhotonFunctionalModel::validateJson(js);
        if (!error.isEmpty()) return error;
        Model.reset(APhotonFunctionalModel::factory(js));
        // Older writers always stored LinkedTo for local models. The tracer ignored it.
        if (!Model->isLink()) LinkedTo = -1;
    }
    if (!Model && !Disabled && LinkedTo < 0) return "The assignment specifies no model, connection or disabled status.";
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
    if (!section.isUndefined() && !section.isObject()) return "Invalid photon functional configuration. \"PhotonFunctional\" must be a JSON object.";
    const QJsonValue records = section.toObject().value("OverritenRecords");
    if (!records.isUndefined() && !records.isArray()) return "Invalid photon functional configuration. \"OverritenRecords\" must be an array.";

    std::vector<APhotonFunctionalRecord> parsed;
    QSet<int> seen;
    const QJsonArray ar = records.toArray();
    for (int i = 0; i < ar.size(); ++i)
    {
        if (!ar.at(i).isObject())
            return QString("Photon functional assignment at array position %1 must be a JSON object.").arg(i);
        APhotonFunctionalRecord rec;
        const QString error = rec.readFromJson(ar.at(i).toObject());
        if (!error.isEmpty())
        {
            if (rec.Index < 0) return QString("Photon functional assignment at array position %1: %2").arg(i).arg(error);
            return QString("Photon functional %1: %2").arg(rec.Index).arg(error);
        }
        if (seen.contains(rec.Index)) return QString("Photon functional %1 has multiple assignments. Only one assignment per photon functional is allowed.").arg(rec.Index);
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

QString APhotonFunctionalHub::isGeoConstInUse(const QRegularExpression & nameRegExp) const
{
    for (const auto & rec : OverritenRecords)
        if (rec.Model && rec.Model->isGeoConstInUse(nameRegExp))
            return QString("Photon functional %1 (override)").arg(rec.Index);
    return "";
}

void APhotonFunctionalHub::replaceGeoConstName(const QRegularExpression & nameRegExp, const QString & newName)
{
    for (auto & rec : OverritenRecords)
        if (rec.Model) rec.Model->replaceGeoConstName(nameRegExp, newName);
}

void APhotonFunctionalHub::updateGeoConstRelatedSimProperties()
{
    for (auto & rec : OverritenRecords)
        if (rec.Model) rec.Model->updateGeoConstRelatedProperties();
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

static QString invalidIndex(int index, int from = -1)
{
    const int count = int(AGeometryHub::getConstInstance().PhotonFunctionals.size());
    QString error = from < 0 ? QString("Invalid photon functional index %1.").arg(index)
                             : QString("Photon functional %1: invalid destination index %2.").arg(from).arg(index);
    if (count == 0) return error + " The geometry contains no photon functionals.";
    if (index >= 0 && index < count)
        return QString("Photon functional %1 has no geometry-defined model.").arg(index);
    if (count == 1) return error + " The only photon functional has index 0.";
    return error + QString(" The geometry contains %1 photon functionals with indices 0–%2.").arg(count).arg(count-1);
}

static QString modelMismatch(int index, const QString & assigned, const QString & required)
{
    return QString("Photon functional %1: model type mismatch. The assigned model is %2, while the geometry requires %3.")
            .arg(index).arg(assigned, required);
}

static QString connections(bool incoming, bool outgoing)
{
    if (incoming && outgoing) return "both incoming and outgoing connections";
    return incoming ? "an incoming connection" : "an outgoing connection";
}

QString APhotonFunctionalHub::checkConnection(int from, int to, bool reverse) const
{
    auto * source = geometryModel(from);
    if (!source) return invalidIndex(from);
    if (!source->isLink())
        return QString("Photon functional %1: model %2 does not support outgoing connections.").arg(from).arg(source->getType());
    if (!geometryModel(to)) return invalidIndex(to, from);
    const auto * rec = findRecord(from);
    if (rec && rec->LinkedTo >= 0 && rec->LinkedTo != to)
    {
        const QString request = reverse ? "requested reverse connection" : "requested connection";
        return QString("Photon functional %1: the %2 to %3 conflicts with the existing connection to %4. Only one outgoing connection is allowed.")
                .arg(from).arg(request).arg(to).arg(rec->LinkedTo);
    }
    return source->checkLinkingConsistency(from, to);
}

QString APhotonFunctionalHub::apply(int index, const APhotonFunctionalModel * model, int to, bool bidirectional)
{
    const auto * base = geometryModel(index);
    if (!base) return invalidIndex(index);
    if (model)
    {
        if (model->getType() != base->getType())
            return modelMismatch(index, model->getType(), base->getType());
        QString error = model->checkModel(false);
        if (!error.isEmpty()) return QString("Photon functional %1 (%2): %3").arg(index).arg(model->getType(), error);
    }
    if (to < 0 && (!model || bidirectional || to != -1)) return invalidIndex(to, index);
    if (to >= 0)
    {
        QString error = checkConnection(index, to);
        if (!error.isEmpty()) return error;
        if (bidirectional)
        {
            error = checkConnection(to, index, true);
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

int APhotonFunctionalHub::destination(int index) const
{
    const auto * rec = findRecord(index);
    return rec ? rec->LinkedTo : -1;
}

QString APhotonFunctionalHub::replaceConnections(int index, const APhotonFunctionalModel * model, int to, bool both,
                                                const ConfirmChanges & confirm)
{
    if (!geometryModel(index)) return invalidIndex(index);
    if (to < -1 || (both && to < 0)) return invalidIndex(to, index);

    // Check geometry, both directions and any new settings without touching live assignments.
    APhotonFunctionalHub proposed;
    if (model || to >= 0)
    {
        const QString error = proposed.apply(index, model, to, both);
        if (!error.isEmpty()) return error;
    }

    std::vector<LinkChange> changes;
    bool needsConfirmation = false;
    auto change = [&](int from, int newTo)
    {
        const int oldTo = destination(from);
        if (oldTo == newTo) return;
        changes.push_back({from, oldTo, newTo});
        if (from != index && oldTo >= 0) needsConfirmation = true;
    };

    const int old = destination(index);
    change(index, to);
    // Release the former partner only if the two ends actually pointed to each other.
    if (old >= 0 && old != index && old != to && destination(old) == index)
        change(old, -1);

    if (to >= 0 && to != index)
    {
        const int partner = destination(to);
        if (both)
        {
            if (partner >= 0 && partner != index && partner != to && destination(partner) == to)
                change(partner, -1);
            change(to, index);
        }
        else if (partner == index)
            change(to, -1);
    }

    if (needsConfirmation && (!confirm || !confirm(changes))) return "";

    if (model) edit(index).Model = std::move(proposed.edit(index).Model);
    for (const LinkChange & link : changes)
        edit(link.From).LinkedTo = link.NewTo;
    if (to >= 0)
    {
        edit(index).Disabled = false;
        const auto * target = findRecord(to);
        if (target && target->Disabled) edit(to).Disabled = false;
    }
    prune();
    return "";
}

QString APhotonFunctionalHub::disconnect(int index)
{
    if (!geometryModel(index)) return invalidIndex(index);
    if (findRecord(index)) edit(index).LinkedTo = -1;
    prune();
    return "";
}

QString APhotonFunctionalHub::resetModel(int index)
{
    if (!geometryModel(index)) return invalidIndex(index);
    if (findRecord(index)) edit(index).Model.reset();
    prune();
    return "";
}

QString APhotonFunctionalHub::setDisabled(int index, bool disabled)
{
    auto * model = geometryModel(index);
    if (!model) return invalidIndex(index);
    if (!model->isLink())
        return QString("Photon functional %1: model %2 does not support the Disabled state.").arg(index).arg(model->getType());
    const auto * rec = findRecord(index);
    if (disabled)
    {
        const bool incoming = hasIncoming(index);
        const bool outgoing = rec && rec->LinkedTo >= 0;
        if (incoming || outgoing)
            return QString("Photon functional %1 cannot be disabled because it has %2.").arg(index).arg(connections(incoming, outgoing));
    }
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
    if (!base) return invalidIndex(index);
    const auto * rec = findRecord(index);
    auto * model = rec && rec->Model ? rec->Model.get() : base;
    if (model->getType() != base->getType())
        return modelMismatch(index, model->getType(), base->getType());

    const int to = rec ? rec->LinkedTo : -1;
    if (rec && rec->Disabled)
    {
        if (!base->isLink())
            return QString("Photon functional %1: model %2 does not support the Disabled state.").arg(index).arg(base->getType());
        const bool incoming = hasIncoming(index);
        if (to >= 0 || incoming)
            return QString("Photon functional %1: disabled status conflicts with %2.").arg(index).arg(connections(incoming, to >= 0));
        return "";
    }

    // Also called by the manager and lsim immediately before runtime preparation.
    model->updateGeoConstRelatedProperties();
    const QString error = model->checkModel(true);
    if (!error.isEmpty()) return QString("Photon functional %1 (%2): %3").arg(index).arg(model->getType(), error);
    if (to < 0)
    {
        if (!model->isLink()) return "";
        return QString("Photon functional %1: model %2 requires an outgoing connection, but none is defined.").arg(index).arg(model->getType());
    }
    return checkConnection(index, to);
}

QString APhotonFunctionalHub::checkRecordsReadyForRun() const
{
    for (const auto & rec : OverritenRecords)
        if (!geometryModel(rec.Index)) return invalidIndex(rec.Index);

    const int count = int(AGeometryHub::getConstInstance().PhotonFunctionals.size());
    for (int i = 0; i < count; ++i)
    {
        const QString error = checkAssignment(i);
        if (!error.isEmpty()) return error;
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
            AErrorHub::addQError(QString("Photon functional %1 (%2): %3").arg(i).arg(data.Model->getType(), err));
            RuntimeData.clear();
            return false;
        }
    }
    return true;
}
