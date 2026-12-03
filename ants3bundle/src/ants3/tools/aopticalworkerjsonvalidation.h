#ifndef AOPTICALWORKERJSONVALIDATION_H
#define AOPTICALWORKERJSONVALIDATION_H

class QString;
class QJsonObject;
class QJsonValue;
class TH1;

// Internal optical worker results only. The shared JSON readers remain permissive.
namespace OpticalWorkerJson
{
    QString loadObject(const QString & fileName, QJsonObject & json);
    bool validCounter(const QJsonValue & value);
    QString histogram(const QJsonValue & value, bool twoDimensional, const TH1 * reference = nullptr);
}

#endif
