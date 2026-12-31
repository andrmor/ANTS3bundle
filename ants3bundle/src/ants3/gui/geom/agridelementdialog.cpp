#include "agridelementdialog.h"
#include "ui_agridelementdialog.h"
#include "ageobasedelegate.h"
#include "aonelinetextedit.h"
#include "amaterialhub.h"
#include "ageoconsts.h"

#include <QMessageBox>

AGridElementDialog::AGridElementDialog(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::AGridElementDialog)
{
    ui->setupUi(this);
    QFont heading = ui->labPattern->font();
    heading.setWeight(QFont::DemiBold);
    ui->labPattern->setFont(heading);
    on_cobGridType_currentIndexChanged(shape());

    const QStringList MaterialList = AMaterialHub::getConstInstance().getListOfMaterialNames();

    ui->cobBulkMaterial->insertItems(0, MaterialList);
    ui->cobWireMaterial->insertItems(0, MaterialList);

    for (AOneLineTextEdit * edit : findChildren<AOneLineTextEdit*>())
    {
        AGeoBaseDelegate::configureHighligherAndCompleter(edit);
        edit->setPlaceholderText("mm or GeoConst expression");
    }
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
    const bool hexagonal = index == 2;
    ui->labThickness->setText(hexagonal ? "Wall height" : "Wire diameter");
    ui->labWireMaterial->setText(hexagonal ? "Wall material:" : "Wire material:");
    ui->ledWireDiameter->setVisible(!hexagonal);
    ui->ledHeight->setVisible(hexagonal);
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

    if (QMessageBox::warning(this, "Replace grid contents",
                             "Applying these settings replaces all objects inside the grid element.\n"
                             "Continue?", QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes)
        accept();
}

void AGridElementDialog::on_pbCancel_clicked()
{
    reject();
}
