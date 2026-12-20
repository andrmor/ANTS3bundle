#ifndef ASENSOR_SI_H
#define ASENSOR_SI_H

#include "ascriptinterface.h"

#include <QVariantList>

class ASensorHub;

class ASensor_SI : public AScriptInterface
{
    Q_OBJECT

public:
    ASensor_SI(); // !!!*** todo help

    AScriptInterface * cloneBase() const {return new ASensor_SI();}

public slots:
    int countSensors();
    QVariantList getSensorIndices(QString objectName, QString instanceName = "");
    int countModels();

    QVariantList getGains();
    void setGains(QVariantList gains);

    void disableCustomModelAssignment();
    void enableCustomModelAssignment(QVariantList sensorModels);

    int  newModel();
    int  cloneModel(int iModel);

    void setPDE(int iModel, double effective_PDE);
    void setPDE_spectral(int iModel, QVariantList arWaveAndPDE);

    void setAngularFactors(int iModel, QVariantList arAngleAndFactor);
    void setAreaFactors(int iModel, QVariantList arFactorMatrix, double stepX, double stepY);
    void setArearFactors(int iModel, QVariantList arFactorMatrix, double stepX, double stepY);

    QVariantList getSensorPositions();

private:
    ASensorHub & SensHub;
};

#endif // ASENSOR_SI_H
