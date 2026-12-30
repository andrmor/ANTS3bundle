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
    struct BulkField
    {
        AOneLineTextEdit * edit;
        QString * expression;  // belongs to the delegate's ShapeCopy
    };
    std::vector<BulkField> BulkFields;

    AOneLineTextEdit * Thickness = nullptr;
    AOneLineTextEdit * Size1 = nullptr;
    AOneLineTextEdit * Size2 = nullptr;
    QComboBox * Pattern = nullptr;
    QCheckBox * CellEnabled = nullptr;
};

#endif // AGRIDELEMENTDELEGATE_H
