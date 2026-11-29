#include "aphotonsimhub.h"
//#include "ajsontools.h"

APhotonSimHub & APhotonSimHub::getInstance()
{
    static APhotonSimHub instance;
    return instance;
}

const APhotonSimHub &APhotonSimHub::getConstInstance()
{
    return getInstance();
}

void APhotonSimHub::writeToJson(QJsonObject & json, bool addRuntimeExport) const
{
    Settings.writeToJson(json, addRuntimeExport);
}

QString APhotonSimHub::readFromJson(const QJsonObject & json)
{
    Settings.clear();

    QString ErrorString = Settings.readFromJson(json);

    //if (ErrorString.isEmpty()) emit settingsChanged();

    return ErrorString;
}

void APhotonSimHub::clear()
{
    Settings.clear();
}

void APhotonSimHub::updateGeoConstRelatedSimProperties()
{
    Settings.BombSet.updateGeoConstRelatedSimProperties(Settings.SimType == EPhotSimType::PhotonBombs);
}

QString APhotonSimHub::isGeoConstInUse(const QRegularExpression & nameRegExp) const
{
    return Settings.BombSet.isGeoConstInUse(nameRegExp);
}

void APhotonSimHub::replaceGeoConstName(const QRegularExpression & nameRegExp, const QString & newName)
{
    Settings.BombSet.replaceGeoConstName(nameRegExp, newName);
}
