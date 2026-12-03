#ifndef AOPTICALWORKERJSONVALIDATION_H
#define AOPTICALWORKERJSONVALIDATION_H

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <TAxis.h>
#include <TH1.h>

#include <cmath>
#include <limits>

// Internal optical worker results only. The shared JSON readers remain permissive.
namespace OpticalWorkerJson
{
inline QString loadObject(const QString & fileName, QJsonObject & json)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) return file.errorString();
    const QByteArray data = file.readAll();
    if (file.error() != QFileDevice::NoError) return file.errorString();
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError) return error.errorString();
    if (!doc.isObject()) return "Expected a JSON object";
    json = doc.object();
    return {};
}

inline bool finiteNumber(const QJsonValue & value)
{
    return value.isDouble() && std::isfinite(value.toDouble());
}

inline bool nonnegativeNumber(const QJsonValue & value)
{
    return finiteNumber(value) && value.toDouble() >= 0.0;
}

inline bool validCounter(const QJsonValue & value)
{
    if (!nonnegativeNumber(value)) return false;
    const double n = value.toDouble();
    return std::floor(n) == n && n < std::ldexp(1.0, std::numeric_limits<long>::digits);
}

inline QString axis(const QJsonObject & json, const QString & binsKey,
                    const QString & fromKey, const QString & toKey,
                    int & bins, double & from, double & to, const TAxis * reference)
{
    const QJsonValue n = json.value(binsKey);
    const QJsonValue lo = json.value(fromKey), hi = json.value(toKey);
    if (!finiteNumber(n) || n.toDouble() < 1 ||
        n.toDouble() > std::numeric_limits<int>::max() - 2 || std::floor(n.toDouble()) != n.toDouble())
        return "Invalid " + binsKey;
    if (!finiteNumber(lo) || !finiteNumber(hi) || !(lo.toDouble() < hi.toDouble()))
        return "Invalid axis range: " + fromKey + "/" + toKey;
    bins = n.toInt(); from = lo.toDouble(); to = hi.toDouble();
    const double width = (to - from) / bins;
    if (!std::isfinite(width) || width <= 0.0) return "Invalid bin width";
    if (reference && (bins != reference->GetNbins() || from != reference->GetXmin() || to != reference->GetXmax()))
        return "Incompatible worker histogram binning";
    return {};
}

inline QString histogram(const QJsonValue & value, bool twoDimensional, const TH1 * reference = nullptr)
{
    if (!value.isObject()) return "Expected histogram object";
    const QJsonObject json = value.toObject();
    int nx = 0, ny = 0;
    double xlo = 0.0, xhi = 0.0, ylo = 0.0, yhi = 0.0;
    QString err = axis(json, twoDimensional ? "Xbins" : "Bins", twoDimensional ? "Xfrom" : "From",
                       twoDimensional ? "Xto" : "To", nx, xlo, xhi, reference ? reference->GetXaxis() : nullptr);
    if (!err.isEmpty()) return err;
    if (twoDimensional)
    {
        err = axis(json, "Ybins", "Yfrom", "Yto", ny, ylo, yhi, reference ? reference->GetYaxis() : nullptr);
        if (!err.isEmpty()) return err;
    }
    if (!nonnegativeNumber(json.value("Entries"))) return "Invalid Entries";
    if (!json.value("Data").isArray()) return "Missing or invalid Data array";
    const QJsonArray rows = json.value("Data").toArray();
    const qint64 expected = qint64(nx + 2) * (twoDimensional ? qint64(ny + 2) : 1);
    if (expected > std::numeric_limits<int>::max() || rows.size() != expected)
        return "Incorrect histogram data length";

    const TAxis xAxis(nx, xlo, xhi);
    const TAxis yAxis(twoDimensional ? ny : 1, twoDimensional ? ylo : 0.0, twoDimensional ? yhi : 1.0);
    const int stride = twoDimensional ? ny + 2 : 1;
    for (qsizetype i = 0; i < rows.size(); ++i)
    {
        const QJsonArray row = rows.at(i).toArray();
        if (row.size() != (twoDimensional ? 3 : 2) || !finiteNumber(row.at(0)) ||
            !nonnegativeNumber(row.at(twoDimensional ? 2 : 1)))
            return QString("Invalid histogram data row %1").arg(i);
        if (xAxis.FindFixBin(row.at(0).toDouble()) != i / stride ||
            (twoDimensional && (!finiteNumber(row.at(1)) || yAxis.FindFixBin(row.at(1).toDouble()) != i % stride)))
            return QString("Invalid histogram bin coordinate in row %1").arg(i);
    }
    return {};
}
}

#endif
