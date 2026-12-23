#ifndef APHOTONFUNCTIONALHUB_H
#define APHOTONFUNCTIONALHUB_H

#include "aphotonfunctionalmodel.h"

#include <functional>
#include <memory>
#include <vector>

class APhotonFunctionalRecord
{
public:
    int Index = -1;
    int LinkedTo = -1; // no outgoing connection
    bool Disabled = false;
    std::unique_ptr<APhotonFunctionalModel> Model; // empty means use geometry settings

    void writeToJson(QJsonObject & json) const;
    QString readFromJson(const QJsonObject & json);
};

class ATunnelRuntimeData
{
public:
    bool   isTrigger = false;
    size_t LinkedIndex = 0;
    APhotonFunctionalModel * Model = nullptr; // borrowed during a run
};

class APhotonFunctionalHub
{
    APhotonFunctionalHub() = default;
    APhotonFunctionalHub(const APhotonFunctionalHub&) = delete;
    APhotonFunctionalHub & operator=(const APhotonFunctionalHub&) = delete;

public:
    static       APhotonFunctionalHub & getInstance();
    static const APhotonFunctionalHub & getConstInstance();

    void writeToJson(QJsonObject & json) const;
    QString readFromJson(const QJsonObject & json);

    const std::vector<APhotonFunctionalRecord> & records() const {return OverritenRecords;}
    const APhotonFunctionalRecord * findRecord(int index) const;
    APhotonFunctionalModel * findModel(int index) const;
    QString isGeoConstInUse(const QRegularExpression & nameRegExp) const;
    void replaceGeoConstName(const QRegularExpression & nameRegExp, const QString & newName);
    void updateGeoConstRelatedSimProperties();

    bool hasIncoming(int index) const;

    // Apply optional settings and connection together. A missing argument leaves that part unchanged.
    QString apply(int index, const APhotonFunctionalModel * model, int to = -1, bool bidirectional = false);
    int destination(int index) const;
    struct LinkChange { int From, OldTo, NewTo; };
    using ConfirmChanges = std::function<bool(const std::vector<LinkChange> &)>;
    // Interactive replacement only. Scripts use apply() and reject conflicts.
    QString replaceConnections(int index, const APhotonFunctionalModel * model, int to, bool both,
                               const ConfirmChanges & confirm);
    QString disconnect(int index);
    QString resetModel(int index);
    QString setDisabled(int index, bool disabled);
    std::vector<int> unconnected(const QString & name = QString()) const;
    int disableUnconnected(const QString & name = QString());
    void clearConnections();
    void clearAllRecords();
    void removeInvalidRecords();

    QString checkAssignment(int index) const;
    QString checkRecordsReadyForRun() const;
    bool updateRuntimeProperties();
    std::vector<ATunnelRuntimeData> RuntimeData;

private:
    std::vector<APhotonFunctionalRecord> OverritenRecords;
    APhotonFunctionalRecord & edit(int index);
    void prune();
    QString checkConnection(int from, int to, bool reverse = false) const;
};

#endif // APHOTONFUNCTIONALHUB_H
