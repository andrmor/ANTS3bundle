#include "agridelementdelegate.h"
#include "agridelementdialog.h"
#include "ageoconsts.h"
#include "ageoobject.h"
#include "ageoshape.h"
#include "ageotype.h"
#include "agridhub.h"
#include "aonelinetextedit.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>

AGridDelegate::AGridDelegate(const QStringList & materials, QWidget * parent) :
    AGeoObjectDelegate(materials, parent)
{
    cbScale->hide();
    pbShapeInfo->setText("Read me");
    ShapeHelp =
        "Bulk and cell dimensions are full sizes in mm. GeoConst expressions are allowed.\n"
        "The cell inherits the bulk material and total thickness. Use the displayed total "
        "when positioning adjacent objects.\n\n"
        "Changing the envelope does not resize its contents. Use shared GeoConsts for "
        "dimensions that should change together. The generation dialog replaces the contents.\n\n"
        "1. Photons must never enter the wires. Set the bulk to wire interface to absorb "
        "or reflect every photon.\n\n"
        "2. Photons should leave the cell only when they leave the grid. Avoid open lateral "
        "paths. Check overlaps, protrusions and Grid navigation loss, especially for "
        "parallel wires, grazing rays and grid edges. This counter excludes wire absorption.";
}

static QString valueText(double value, const QString & expression)
{
    return expression.isEmpty() ? QString::number(value, 'g', 15) : expression;
}

void AGridDelegate::updateGui(const AGeoObject * obj)
{
    AGeoObjectDelegate::updateGui(obj);
    // The delegate factory has checked the bulk shape and presence of the cell.
    const AGeoObject * cell = obj->HostedObjects.front();
    const auto * ge = static_cast<const ATypeGridElementObject*>(cell->Type);
    auto * layout = new QGridLayout();
    addLocalLayout(layout);
    layout->setColumnStretch(1, 1);
    int row = 0;
    auto addEdit = [&](const QString & text, int span = 2)
    {
        auto * edit = new AOneLineTextEdit();
        configureHighligherAndCompleter(edit);
        edit->setText(text);
        connect(edit, &AOneLineTextEdit::textChanged, this, &AGeoBaseDelegate::onContentChangedBase);
        layout->addWidget(edit, row, 1, 1, span);
        return edit;
    };
    auto addBulkField = [&](const QString & label, double value, QString & expression)
    {
        layout->addWidget(new QLabel(label), row, 0);
        auto * edit = addEdit(valueText(value, expression));
        BulkFields.push_back({edit, &expression});
        ++row;
        return edit;
    };

    if (auto * box = dynamic_cast<AGeoBox*>(ShapeCopy))
    {
        labType->setText("Optical grid — Box");
        addBulkField("X size, mm", 2*box->dx, box->str2dx);
        addBulkField("Y size, mm", 2*box->dy, box->str2dy);
    }
    else if (auto * tube = dynamic_cast<AGeoTube*>(ShapeCopy))
    {
        labType->setText("Optical grid — Cylinder");
        addBulkField("Outer diameter, mm", 2*tube->rmax, tube->str2rmax);
        addBulkField("Inner diameter, mm", 2*tube->rmin, tube->str2rmin);
    }
    else if (auto * polygon = dynamic_cast<AGeoPolygon*>(ShapeCopy))
    {
        labType->setText("Optical grid — Polygon");
        addBulkField("Edges", polygon->nedges, polygon->strNedges)->bIntegerTooltip = true;
        addBulkField("Angle, deg", polygon->dphi, polygon->strdPhi);
        addBulkField("Lower outer flats, mm", 2*polygon->rmaxL, polygon->str2rmaxL);
        addBulkField("Lower inner flats, mm", 2*polygon->rminL, polygon->str2rminL);
        addBulkField("Upper outer flats, mm", 2*polygon->rmaxU, polygon->str2rmaxU);
        addBulkField("Upper inner flats, mm", 2*polygon->rminU, polygon->str2rminU);
    }

    layout->addWidget(new QLabel("Thickness, mm"), row, 0);
    Thickness = addEdit(AGridHub::contentThickness(ShapeCopy), 1);
    auto * total = new QLabel();
    layout->addWidget(total, row++, 2);
    auto updateTotal = [this, total]()
    {
        AGridElementDialog::showTotalThickness(total, Thickness->text());
    };
    connect(Thickness, &AOneLineTextEdit::textChanged, this, updateTotal);
    updateTotal();

    layout->addWidget(new QLabel("Cell"), row, 0);
    Pattern = new QComboBox();
    Pattern->addItems({"Parallel", "Crossed", "Hexagonal"});
    Pattern->setToolTip("Cell settings alone do not modify wires. Use the generation dialog to replace them.");
    Pattern->setCurrentIndex(ge->shape);
    layout->addWidget(Pattern, row++, 1, 1, 2);

    auto * first = new QLabel();
    auto * second = new QLabel();
    layout->addWidget(first, row, 0);
    Size1 = addEdit(valueText(2*ge->size1, ge->str2size1));
    layout->addWidget(second, ++row, 0);
    Size2 = addEdit(valueText(2*ge->size2, ge->str2size2));
    ++row;
    auto updateLabels = [this, first, second](int shape)
    {
        first->setText(shape == 2 ? "Across flats, mm" : "Pitch X, mm");
        second->setText(shape == 0 ? "Length Y, mm" : "Pitch Y, mm");
        second->setVisible(shape != 2);
        Size2->setVisible(shape != 2);
    };
    updateLabels(ge->shape);
    connect(Pattern, qOverload<int>(&QComboBox::currentIndexChanged), this, updateLabels);
    connect(Pattern, qOverload<int>(&QComboBox::currentIndexChanged), this, &AGeoBaseDelegate::onContentChangedBase);

    if (!cell->fActive)
    {
        CellEnabled = new QCheckBox("Enable disabled grid element");
        layout->addWidget(CellEnabled, row++, 0, 1, 3);
        connect(CellEnabled, &QCheckBox::toggled, this, &AGeoBaseDelegate::onContentChangedBase);
    }

    auto * generate = new QPushButton("Open generation/edit dialog");
    layout->addWidget(generate, row, 0, 1, 3);
    generate->setToolTip("Confirm pending edits first. Generation replaces all cell contents.");
    connect(generate, &QPushButton::clicked, this, [this]() { emit RequestReshapeGrid(CurrentObject->Name); });
    connect(this, &AGeoBaseDelegate::contentChanged, generate, [generate]() { generate->setEnabled(false); });
    connect(this, &AGeoBaseDelegate::contentChanged, pbTransform, [this]() { pbTransform->setEnabled(false); });
}

bool AGridDelegate::updateObject(AGeoObject * obj) const
{
    AGeoObject * cell = obj->getGridElement();
    if (!cell) return false;
    auto * ge = static_cast<ATypeGridElementObject*>(cell->Type);
    const int shape = Pattern->currentIndex();
    QString expr1 = Size1->text().trimmed();
    QString expr2 = shape == 2 ? ge->str2size2 : Size2->text().trimmed();
    QString thickness = Thickness->text().trimmed();

    for (const BulkField & field : BulkFields)
    {
        *field.expression = field.edit->text().trimmed();
        if (field.expression->isEmpty())
        {
            QMessageBox::warning(ParentWidget, "Optical grid", "Enter all bulk dimensions.");
            return false;
        }
    }

    QString error;
    double size1 = 0, size2 = ge->size2, depth = 0;
    const AGeoConsts & gc = AGeoConsts::getConstInstance();
    if (expr1.isEmpty() || (shape != 2 && expr2.isEmpty()) || thickness.isEmpty())
        error = "Enter all dimensions in mm or use GeoConst expressions.";
    else if (gc.updateDoubleParameter(error, expr1, size1) &&
             (shape == 2 || gc.updateDoubleParameter(error, expr2, size2)) &&
             gc.updateDoubleParameter(error, thickness, depth, true, true, false))
        error = AGridHub::checkCellDimensions(shape, size1, size2, 0.5*depth);
    if (!error.isEmpty())
    {
        QMessageBox::warning(ParentWidget, "Optical grid", error);
        return false;
    }

    // Preserve a manually specified total expression on unrelated edits.
    if (Thickness->text().trimmed() == AGridHub::contentThickness(obj->Shape))
        AGridHub::setBulkHeight(ShapeCopy, obj->Shape->getHeight(), obj->Shape->getFullHeightString());
    else
        AGridHub::setContentThickness(ShapeCopy, depth, thickness);
    if (!AGeoObjectDelegate::updateObject(obj)) return false;

    ge->shape = shape;
    ge->size1 = size1;
    ge->size2 = size2;
    ge->str2size1 = expr1;
    ge->str2size2 = expr2;
    if (CellEnabled) cell->fActive = CellEnabled->isChecked();
    cell->updateGridElementShape();
    return true;
}
