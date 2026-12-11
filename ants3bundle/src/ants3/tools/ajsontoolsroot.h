#ifndef AJSONTOOLSROOT_H
#define AJSONTOOLSROOT_H

#include <QString>
#include <QJsonObject>

class TH1D;
class TH2D;

namespace jstools
{
    bool        parseJson(const QJsonObject & json, const QString & name, TH1D* & distr);
    bool        parseJson(const QJsonObject & json, const QString & name, TH2D* & distr);

    QJsonObject regularTh1dToJson(TH1D * hist, bool allowEmptyAutoRange = false);
    QJsonObject regularTh2dToJson(TH2D * hist);

    TH1D      * jsonToRegularTh1D(const QJsonObject & json);
    TH2D      * jsonToRegularTh2D(const QJsonObject & json);

    void histToArray_lowerEdge(const TH1D * hist, std::vector<std::pair<double,double>> & content);
}

#endif // AJSONTOOLSROOT_H
