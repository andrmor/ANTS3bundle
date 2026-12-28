#include "agridelementdelegate.h"
#include "ageoobject.h"
#include "ageotype.h"
#include "agridhub.h"

#include <QDebug>
#include <QWidget>
#include <QFrame>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QFont>
#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>
#include <QDoubleValidator>
#include <QMessageBox>

AGridElementDelegate::AGridElementDelegate(QWidget * ParentWidget)
    : AGeoBaseDelegate(ParentWidget)
{
    QFrame * frMainFrame = new QFrame();
    frMainFrame->setFrameShape(QFrame::Box);

    Widget = frMainFrame;

    QPalette palette = frMainFrame->palette();
    //palette.setColor( frMainFrame->backgroundRole(), QColor( 255, 255, 255 ) );
    palette.setColor( frMainFrame->backgroundRole(), palette.color(QPalette::AlternateBase) );
    frMainFrame->setPalette( palette );
    frMainFrame->setAutoFillBackground( true );
    //frMainFrame->setMinimumHeight(150);
    //frMainFrame->setMaximumHeight(150);

    QVBoxLayout* vl = new QVBoxLayout();

    //object type
    QLabel * labType = new QLabel("Elementary block of the grid");
    labType->setAlignment(Qt::AlignCenter);
    QFont font = labType->font();
    font.setBold(true);
    labType->setFont(font);
    vl->addWidget(labType);

    QGridLayout *lay = new QGridLayout();
    lay->setContentsMargins(20, 5, 20, 5);
    lay->setVerticalSpacing(3);

      QLabel *la = new QLabel("Shape:");
      lay->addWidget(la, 0, 0);
      lSize1 = new QLabel("dX, mm:");
      lay->addWidget(lSize1, 1, 0);
      la = new QLabel("    dZ, mm:");
      la->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
      lay->addWidget(la, 0, 2);
      lSize2 = new QLabel("    dY, mm:");
      lSize2->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
      lay->addWidget(lSize2, 1, 2);

      cobShape = new QComboBox();
      cobShape->addItem("Rectangular");
      cobShape->addItem("Hexagonal");
      connect(cobShape, SIGNAL(activated(int)), this, SLOT(onContentChanged()));
      lay->addWidget(cobShape, 0, 1);

      ledDZ = new QLineEdit();
      connect(ledDZ, SIGNAL(textChanged(QString)), this, SLOT(onContentChanged()));
      lay->addWidget(ledDZ, 0, 3);
      ledDX = new QLineEdit();
      connect(ledDX, SIGNAL(textChanged(QString)), this, SLOT(onContentChanged()));
      lay->addWidget(ledDX, 1, 1);
      ledDY = new QLineEdit();
      connect(ledDY, SIGNAL(textChanged(QString)), this, SLOT(onContentChanged()));
      lay->addWidget(ledDY, 1, 3);

    vl->addLayout(lay);
    QPushButton* pbInstructions = new QPushButton();
    connect(pbInstructions, SIGNAL(clicked(bool)), this, SLOT(onInstructionsForGridRequested()));
    pbInstructions->setText("Read me");
    pbInstructions->setMinimumWidth(200);
    pbInstructions->setMaximumWidth(200);
    vl->addWidget(pbInstructions);
    vl->setAlignment(pbInstructions, Qt::AlignHCenter);

    QPushButton* pbAuto = new QPushButton();
    connect(pbAuto, SIGNAL(clicked(bool)), this, SLOT(StartDialog()));
    pbAuto->setText("Open generation/edit dialog");
    pbAuto->setMinimumWidth(200);
    pbAuto->setMaximumWidth(200);
    vl->addWidget(pbAuto);
    vl->setAlignment(pbAuto, Qt::AlignHCenter);

    frMainFrame->setLayout(vl);

    //installing double validators for edit boxes
    QDoubleValidator* dv = new QDoubleValidator(this);
    dv->setNotation(QDoubleValidator::ScientificNotation);
    ledDX->setValidator(dv);
    ledDY->setValidator(dv);
    ledDZ->setValidator(dv);
}

QString AGridElementDelegate::getName() const
{
    if (!CurrentObject) return "Undefined";
    return CurrentObject->Name;
}

bool AGridElementDelegate::updateObject(AGeoObject * obj) const
{
    if (!obj) return false;
    if (!obj->Type->isGridElement()) return false;

    ATypeGridElementObject* GE = static_cast<ATypeGridElementObject*>(obj->Type);
    const int shape = cobShape->currentIndex() == 1 ? 2 : (GE->shape == 0 ? 0 : 1);
    const double size1 = ledDX->text().toDouble();
    const double size2 = shape == 2 ? GE->size2 : ledDY->text().toDouble();
    const double dz = ledDZ->text().toDouble();
    const QString error = AGridHub::checkCellDimensions(shape, size1, size2, dz);
    if (!error.isEmpty())
    {
        QMessageBox::warning(Widget, "Optical grid", error);
        return false;
    }

    GE->shape = shape;
    GE->size1 = size1;
    GE->size2 = size2;
    GE->dz = dz;
    obj->updateGridElementShape();

    return true;
}

void AGridElementDelegate::updateVisibility()
{
    if (cobShape->currentIndex() == 0)
    {  //rectangular
       lSize1->setText("dX, mm:");
       lSize2->setVisible(true);
       ledDY->setVisible(true);
    }
    else
    {
        lSize1->setText("dR, mm:");
        lSize2->setVisible(false);
        ledDY->setVisible(false);
    }
}

void AGridElementDelegate::updateGui(const AGeoObject *obj)
{
    ATypeGridElementObject * GE = dynamic_cast<ATypeGridElementObject*>(obj->Type);
    if (!GE)
    {
        qWarning() << "Attempt to use non-grid element object to update grid element delegate!";
        return;
    }

    CurrentObject = obj;

    if (GE->shape==0 || GE->shape==1) cobShape->setCurrentIndex(0);
    else cobShape->setCurrentIndex(1);
    updateVisibility();

    ledDZ->setText( QString::number(GE->dz, 'g', 15));
    ledDX->setText( QString::number(GE->size1, 'g', 15));
    ledDY->setText( QString::number(GE->size2, 'g', 15));
}

void AGridElementDelegate::onContentChanged()
{
    updateVisibility();
    onContentChangedBase();
}

void AGridElementDelegate::StartDialog()
{
    if (!CurrentObject->Container) return;
    emit RequestReshapeGrid(CurrentObject->Container->Name);
}

void AGridElementDelegate::onInstructionsForGridRequested()
{
    const QString s =
        "1. Photons must never enter the wires. Set the optical interface from the grid "
        "bulk to the wires to absorb or reflect every photon. The cell inherits the bulk material.\n\n"
        "2. Photons should leave the cell only when they leave the grid. "
        "Avoid open lateral paths. Parallel wire ends, grazing rays and grid edges "
        "can violate this assumption. Check Grid navigation loss in the photon statistics. "
        "This counter excludes physical absorption at wires.\n\n"
        "Use the generation dialog for standard cells. It replaces the cell contents. "
        "Direct edits use half dimensions and do not resize the wires. Keep the cell and "
        "grid thicknesses equal and check for overlaps and protrusions.";

    QMessageBox::information(Widget, "", s);
}
