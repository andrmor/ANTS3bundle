#include "agridelementdialog.h"
#include "ui_agridelementdialog.h"
#include "amaterialhub.h"
#include "ageoconsts.h"

#include <QMessageBox>
#include <cmath>

void AGridElementDialog::showTotalThickness(QLabel * label, QString text)
{
    text = text.trimmed();
    QString error;
    double thickness = 0;
    const bool valid = !text.isEmpty() &&
        AGeoConsts::getConstInstance().updateDoubleParameter(error, text, thickness, true, true, false) &&
        std::isfinite(thickness);
    const double margin = 2 * AGridHub::Clearance;
    const QString total = valid ? QString::number(thickness + margin, 'g', 15) : QStringLiteral("?");
    label->setText("+ " + QString::number(margin) + " mm = " + total + " mm");
    label->setToolTip("The total bulk and cell thickness includes " + QString::number(AGridHub::Clearance) +
                      " mm on each face for photon navigation. Use the total for positioning.");
}

AGridElementDialog::AGridElementDialog(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::AGridElementDialog)
{
    ui->setupUi(this);
    auto showMargin = [this](QLineEdit * edit, QLabel * label)
    {
        showTotalThickness(label, edit->text());
        connect(edit, &QLineEdit::textChanged, this, [label](const QString & text)
        {
            AGridElementDialog::showTotalThickness(label, text);
        });
    };
    showMargin(ui->ledWireDiameter, ui->label_7);
    showMargin(ui->ledHeight, ui->label_15);

    const QStringList MaterialList = AMaterialHub::getConstInstance().getListOfMaterialNames();

    ui->cobBulkMaterial->insertItems(0, MaterialList);
    ui->cobWireMaterial->insertItems(0, MaterialList);

    for (QLineEdit * edit : findChildren<QLineEdit*>())
        edit->setPlaceholderText("mm or GeoConst expression");
}

AGridElementDialog::~AGridElementDialog()
{
    delete ui;
}

void AGridElementDialog::setValues(int shape, const QString & first, const QString & second, const QString & thickness)
{
    ui->cobGridType->setCurrentIndex(shape);
    switch (shape)
    {
    case 0:
        ui->ledPitch->setText(first);
        ui->ledMaxLength->setText(second);
        ui->ledWireDiameter->setText(thickness);
        break;
    case 1:
        ui->ledPitchX->setText(first);
        ui->ledPitchY->setText(second);
        ui->ledWireDiameter->setText(thickness);
        break;
    case 2:
        ui->ledOut->setText(first);
        ui->ledIn->setText(second);
        ui->ledHeight->setText(thickness);
        break;
    }
}

void AGridElementDialog::setBulkMaterial(int iMat)
{
    if (iMat < ui->cobBulkMaterial->count())
        ui->cobBulkMaterial->setCurrentIndex(iMat);
}

void AGridElementDialog::setWireMaterial(int iMat)
{
    if (iMat < ui->cobWireMaterial->count())
        ui->cobWireMaterial->setCurrentIndex(iMat);
}

int AGridElementDialog::shape()
{
    return ui->cobGridType->currentIndex();
}

int AGridElementDialog::bulkMaterial()
{
    return ui->cobBulkMaterial->currentIndex();
}

int AGridElementDialog::wireMaterial()
{
    return ui->cobWireMaterial->currentIndex();
}

void AGridElementDialog::on_cobGridType_currentIndexChanged(int index)
{
    ui->frDiameter->setVisible(index != 2);
}

void AGridElementDialog::on_pbAccept_clicked()
{
    switch (shape())
    {
    case 0:
        Dimensions.expr1 = ui->ledPitch->text().trimmed();
        Dimensions.expr2 = ui->ledMaxLength->text().trimmed();
        Dimensions.exprThickness = ui->ledWireDiameter->text().trimmed();
        break;
    case 1:
        Dimensions.expr1 = ui->ledPitchX->text().trimmed();
        Dimensions.expr2 = ui->ledPitchY->text().trimmed();
        Dimensions.exprThickness = ui->ledWireDiameter->text().trimmed();
        break;
    case 2:
        Dimensions.expr1 = ui->ledOut->text().trimmed();
        Dimensions.expr2 = ui->ledIn->text().trimmed();
        Dimensions.exprThickness = ui->ledHeight->text().trimmed();
        break;
    default: return;
    }

    QString error;
    const AGeoConsts & gc = AGeoConsts::getConstInstance();
    auto read = [&](QString & expression, double & value)
    {
        if (expression.isEmpty())
        {
            error = "Enter all dimensions in mm or use GeoConst expressions.";
            return false;
        }
        return gc.updateDoubleParameter(error, expression, value, true, true, false);
    };
    if (read(Dimensions.expr1, Dimensions.size1) &&
        read(Dimensions.expr2, Dimensions.size2) &&
        read(Dimensions.exprThickness, Dimensions.thickness))
        error = AGridHub::checkGeneration(shape(), Dimensions.size1, Dimensions.size2, Dimensions.thickness);

    if (!error.isEmpty())
    {
        QMessageBox::warning(this, "Optical grid", error);
        return;
    }
    accept();
}

void AGridElementDialog::on_pbCancel_clicked()
{
    reject();
}
