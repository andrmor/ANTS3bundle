#ifndef ACONFIG_H
#define ACONFIG_H

#include <QObject>
#include <QJsonObject>
#include <QString>
#include <QStringList>

class QJsonObject;

class AConfig final : public QObject
{
    Q_OBJECT

public:
    static AConfig & getInstance();
    static const AConfig & getConstInstance();

private:
    AConfig();
    ~AConfig(){}

    AConfig(const AConfig&)            = delete;
    AConfig(AConfig&&)                 = delete;
    AConfig& operator=(const AConfig&) = delete;
    AConfig& operator=(AConfig&&)      = delete;

public:
    // Geometry config is handled by AGeometryHub    singleton
    // Material config is handled by AMaterialHub    singleton
    // Optical interface rules    -> AOpticalRileHub singleton
    // SensorHub   config is handled by ASensorHub   singleton

    // ParticleSim config is handled by AParticleSimHub singleton
    // PhotonSim   config is handled by APhotonSimHub   singleton

    // LightResponse config is handled by ALightResponseHub singleton (if Mercury lib is enabled)

    QJsonObject JSON;

    QString     ConfigName = "--";
    QString     ConfigDescription = "Description is empty";

    // Temporary (demo)
    QString     from = "b";
    QString     to   = "B";
    QString     lines;

    std::vector<QJsonObject> UndoConfigs;
    int                      UndoCurrentPosition = -1;

    void    updateJSONfromConfig(bool includeGuiSettings = true);
    QString updateConfigFromJSON(bool updateGui);

    void overrideGeoConstsInJson(); // used only from script

    QString load(const QString & fileName, bool bUpdateGui);
    QString save(const QString & fileName);

    void    writeToJson(QJsonObject & json, bool addRuntimeExport) const;
    QString readFromJson(const QJsonObject & json, bool updateGui);

    QString resetConfigToEmptyState();

    enum class ERecovery {NotNeeded, Restored, Reset, Failed};
    void    onScriptStart();
    ERecovery onScriptFinished(QString & report, bool & createBaseline);
    bool    isScriptRestorePending() const { return ScriptRestorePending; }

    // undo / redo
    void createUndo();
    bool isUndoAvailable() const;
    bool isRedoAvailable() const;
    void clearUndo();
    QString doUndo();
    QString doRedo();
    void updateUndoMaxDepth(int newDepth);

    void replaceEmptyInputOutputDirsWithTemporary();
    void clearTemporaryInputOutputDirs();

private:
    QJsonObject ScriptStart;
    bool ScriptRestorePending = false;
    bool ScriptLoadedFile = false;

    ERecovery restoreConfiguration(const QJsonObject & previous, QString & report);
    QString applyConfiguration(const QJsonObject & json);
    QString tryReadFromJson(const QJsonObject & json); // resets error hub on call

signals:
    void configLoaded();  // signal to GUI
    void configLoadWarnings(const QString & warnings);
    void requestSaveGuiSettings();

};

#endif // ACONFIG_H
