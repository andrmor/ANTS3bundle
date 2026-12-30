#ifndef AGRIDELEMENTDIALOG_H
#define AGRIDELEMENTDIALOG_H

#include "agridhub.h"

#include <QDialog>

class QLabel;

namespace Ui {
class AGridElementDialog;
}

class AGridElementDialog : public QDialog
{
    Q_OBJECT

public:
    explicit AGridElementDialog(QWidget *parent = 0);
    ~AGridElementDialog();

    static void showTotalThickness(QLabel * label, QString text);
    void setValues(int shape, const QString & first, const QString & second, const QString & thickness);
    void setBulkMaterial(int iMat);
    void setWireMaterial(int iMat);

    int shape();
    const AGridDimensions & dimensions() const { return Dimensions; }
    int    bulkMaterial();
    int    wireMaterial();

private slots:
    void on_cobGridType_currentIndexChanged(int index);
    void on_pbAccept_clicked();
    void on_pbCancel_clicked();

private:
    AGridDimensions Dimensions{};
    Ui::AGridElementDialog *ui;
};

#endif // AGRIDELEMENTDIALOG_H
