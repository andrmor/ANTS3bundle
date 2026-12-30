#ifndef AGRIDELEMENTDELEGATE_H
#define AGRIDELEMENTDELEGATE_H

#include "ageoobjectdelegate.h"

class AGridDelegate : public AGeoObjectDelegate
{
    Q_OBJECT

public:
    AGridDelegate(const QStringList & materials, QWidget * parent);
    bool updateObject(AGeoObject * obj) const override;
    void updateGui(const AGeoObject * obj) override;

signals:
    void RequestReshapeGrid(QString);

private:
    enum BulkShape {Box, Cylinder, Polygon};
    QComboBox * Bulk = nullptr;
    AOneLineTextEdit * Width = nullptr;
    AOneLineTextEdit * YSize = nullptr;
    AOneLineTextEdit * Edges = nullptr;
    AOneLineTextEdit * Thickness = nullptr;
    AOneLineTextEdit * Size1 = nullptr;
    AOneLineTextEdit * Size2 = nullptr;
    QComboBox * Pattern = nullptr;
    QCheckBox * CellEnabled = nullptr;
};

#endif // AGRIDELEMENTDELEGATE_H
