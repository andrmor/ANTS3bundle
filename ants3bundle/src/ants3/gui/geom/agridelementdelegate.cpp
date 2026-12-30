#include "agridelementdelegate.h"
#include "ageoconsts.h"
#include "ageoobject.h"
#include "ageoshape.h"
#include "ageotype.h"
#include "agridhub.h"
#include "aonelinetextedit.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <cmath>

AGridDelegate::AGridDelegate(const QStringList & materials, QWidget * parent) :
    AGeoObjectDelegate(materials, parent)
{
    cbScale->hide();
    pbTransform->hide();
    pbShapeInfo->setText("Info");
    ShapeHelp =
        "Enter full dimensions as numbers or GeoConst expressions. "
        "The cell inherits the bulk material and thickness. "
        "Use the displayed total thickness when positioning adjacent objects.\n"
        "Polygon and hexagonal cell diameters refer to inscribed circles. "
        "Cell diameter includes the walls. Opening diameter excludes them.\n\n"
        "Editing the bulk or pattern does not resize the wires or walls. Use shared GeoConsts "
        "for dimensions that should change together. The generation/edit dialog replaces "
        "all cell contents.\n\n"
        "Requirements for photon tracing\n\n"
        "1. Set the optical interface from the bulk to the wires or walls to absorb or "
        "reflect every photon. Photons must never enter them.\n\n"
        "2. Photons should leave the cell only when they leave the bulk. "
        "Parallel wires leave the cell open at both Y ends. For a Box, set Wire length Y "
        "equal to the bulk Y size. For a Cylinder or Polygon, check cell containment "
        "and assess edge effects.\n\n"
        "Check Grid navigation loss in photon statistics, especially for grazing rays. "
        "It excludes absorption at wires and walls.";
}

static void showTotalThickness(QLabel * label, QString text)
{
    text = text.trimmed();
    QString error;
    double thickness = 0;
    const bool valid = !text.isEmpty() &&
        AGeoConsts::getConstInstance().updateDoubleParameter(error, text, thickness, true, true, false) &&
        std::isfinite(thickness);
    const double margin = 2 * AGridHub::Clearance;
    const QString total = valid ? QString::number(thickness + margin, 'g', 15) : QStringLiteral("?");
    label->setText("mm + " + QString::number(margin) + " mm = " + total + " mm");
    label->setToolTip("The total bulk and cell thickness includes " + QString::number(AGridHub::Clearance) +
                      " mm on each face for photon navigation. Use the total for positioning.");
}

static QString valueText(double value, const QString & expression)
{
    return expression.isEmpty() ? QString::number(value, 'g', 15) : expression;
}

void AGridDelegate::updateGui(const AGeoObject * obj)
{
    AGeoObjectDelegate::updateGui(obj);
    labType->setText("Optical grid");
    scaleWidget->hide();
    // The delegate factory has checked the presence of the cell.
    const AGeoObject * cell = obj->HostedObjects.front();
    const auto * ge = static_cast<const ATypeGridElementObject*>(cell->Type);
    auto * layout = new QGridLayout();
    addLocalLayout(layout);
    layout->setContentsMargins(10, 0, 10, 3);
    layout->setVerticalSpacing(1);
    layout->setColumnStretch(1, 1);
    const auto right = Qt::AlignRight | Qt::AlignVCenter;
    int row = 0;
    auto addEdit = [&](const QString & text)
    {
        auto * edit = new AOneLineTextEdit();
        configureHighligherAndCompleter(edit);
        edit->setText(text);
        connect(edit, &AOneLineTextEdit::textChanged, this, &AGeoBaseDelegate::onContentChangedBase);
        layout->addWidget(edit, row, 1);
        return edit;
    };
    const QString problem = AGridHub::checkBulkShape(obj);
    if (!problem.isEmpty())
    {
        auto * warning = new QLabel(problem + " Select a replacement shape.");
        warning->setWordWrap(true);
        layout->addWidget(warning, row++, 0, 1, 3);
    }

    int selected = -1;
    QString width, ySize, edges = "6";
    if (auto * box = dynamic_cast<AGeoBox*>(ShapeCopy))
    {
        selected = Box;
        width = valueText(2*box->dx, box->str2dx);
        ySize = valueText(2*box->dy, box->str2dy);
    }
    else if (auto * tube = dynamic_cast<AGeoTube*>(ShapeCopy))
    {
        selected = Cylinder;
        width = valueText(2*tube->rmax, tube->str2rmax);
    }
    else if (auto * polygon = dynamic_cast<AGeoPolygon*>(ShapeCopy))
    {
        selected = Polygon;
        width = valueText(2*polygon->rmaxL, polygon->str2rmaxL);
        edges = valueText(polygon->nedges, polygon->strNedges);
    }

    auto * bulkLabel = new QLabel("Bulk");
    QFont heading = bulkLabel->font();
    heading.setWeight(QFont::DemiBold);
    bulkLabel->setFont(heading);
    auto * bulkTitle = new QHBoxLayout();
    bulkTitle->setSpacing(4);
    bulkTitle->addWidget(bulkLabel);
    bulkTitle->addWidget(new QLabel("shape"));
    bulkTitle->addStretch();
    layout->addLayout(bulkTitle, row, 0);
    Bulk = new QComboBox();
    Bulk->addItems({"Box", "Cylinder", "Polygon"});
    Bulk->setCurrentIndex(problem.isEmpty() ? selected : -1);
    layout->addWidget(Bulk, row, 1);
    layout->addWidget(pbShapeInfo, row++, 2, right);

    auto * widthLabel = new QLabel();
    layout->addWidget(widthLabel, row, 0, right);
    Width = addEdit(width);
    layout->addWidget(new QLabel("mm"), row++, 2);
    auto * yLabel = new QLabel("Y size");
    auto * yUnit = new QLabel("mm");
    layout->addWidget(yLabel, row, 0, right);
    YSize = addEdit(ySize.isEmpty() ? width : ySize);
    layout->addWidget(yUnit, row++, 2);
    auto * edgeLabel = new QLabel("Edges");
    layout->addWidget(edgeLabel, row, 0, right);
    Edges = addEdit(edges);
    Edges->bIntegerTooltip = true;
    ++row;

    auto showFields = [this, widthLabel, yLabel, yUnit, edgeLabel](int index)
    {
        widthLabel->setText(index == Box ? "X size" : index == Polygon ? "Incircle diameter" : "Diameter");
        yLabel->setVisible(index == Box);
        YSize->setVisible(index == Box);
        yUnit->setVisible(index == Box);
        edgeLabel->setVisible(index == Polygon);
        Edges->setVisible(index == Polygon);
    };
    showFields(Bulk->currentIndex());
    connect(Bulk, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, showFields](int index)
    {
        // Only the delegate's draft changes until the user confirms.
        delete ShapeCopy;
        ShapeCopy = nullptr;
        switch (index)
        {
        case Box:      ShapeCopy = new AGeoBox(); break;
        case Cylinder: ShapeCopy = new AGeoTube(); break;
        case Polygon:  ShapeCopy = new AGeoPolygon(); break;
        }
        showFields(index);
        onContentChangedBase();
    });

    layout->addWidget(new QLabel("Thickness"), row, 0, right);
    Thickness = addEdit(selected < 0 ? QString() : AGridHub::contentThickness(ShapeCopy));
    auto * total = new QLabel();
    layout->addWidget(total, row++, 2);
    auto updateTotal = [this, total]()
    {
        showTotalThickness(total, Thickness->text());
    };
    connect(Thickness, &AOneLineTextEdit::textChanged, this, updateTotal);
    updateTotal();

    const int sectionGap = lMF->spacing();
    layout->setRowMinimumHeight(row++, sectionGap);
    auto * patternLabel = new QLabel("Pattern");
    patternLabel->setFont(heading);
    layout->addWidget(patternLabel, row, 0);
    Pattern = new QComboBox();
    Pattern->addItems({"Parallel wires", "Crossed wires", "Hexagonal"});
    Pattern->setToolTip("Cell settings alone do not modify wires. Use the generation dialog to replace them.");
    Pattern->setCurrentIndex(ge->shape);
    layout->addWidget(Pattern, row++, 1);

    auto * first = new QLabel();
    auto * second = new QLabel();
    layout->addWidget(first, row, 0, right);
    Size1 = addEdit(valueText(2*ge->size1, ge->str2size1));
    layout->addWidget(new QLabel("mm"), row++, 2);
    layout->addWidget(second, row, 0, right);
    Size2 = addEdit(valueText(2*ge->size2, ge->str2size2));
    auto * secondUnit = new QLabel("mm");
    layout->addWidget(secondUnit, row++, 2);
    auto updateLabels = [this, first, second, secondUnit](int shape)
    {
        first->setText(shape == 2 ? "Cell diameter" : "Pitch X");
        first->setToolTip(shape == 2 ? "Diameter of the circle inscribed in the full hexagonal cell." : "");
        second->setText(shape == 0 ? "Wire length Y" : "Pitch Y");
        second->setVisible(shape != 2);
        Size2->setVisible(shape != 2);
        secondUnit->setVisible(shape != 2);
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

    layout->setRowMinimumHeight(row++, sectionGap);
    auto * generate = new QPushButton("Open generation/edit dialog");
    layout->addWidget(generate, row++, 0, 1, 3);
    generate->setEnabled(problem.isEmpty());
    generate->setToolTip("Confirm pending edits first. Generation replaces all cell contents.");
    connect(generate, &QPushButton::clicked, this, [this]() { emit RequestReshapeGrid(CurrentObject->Name); });
    connect(this, &AGeoBaseDelegate::contentChanged, generate, [generate]() { generate->setEnabled(false); });

    layout->setRowMinimumHeight(row++, sectionGap);
    auto * separator = new QFrame();
    separator->setFrameShape(QFrame::HLine);
    separator->setFrameShadow(QFrame::Sunken);
    layout->addWidget(separator, row, 0, 1, 3);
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

    const QString width = Width->text().trimmed();
    const QString ySize = YSize->text().trimmed();
    const QString edges = Edges->text().trimmed();
    if (Bulk->currentIndex() < 0 || width.isEmpty() ||
        (Bulk->currentIndex() == Box && ySize.isEmpty()) ||
        (Bulk->currentIndex() == Polygon && edges.isEmpty()))
    {
        QMessageBox::warning(ParentWidget, "Optical grid", "Select a bulk shape and enter its dimensions.");
        return false;
    }

    if (auto * box = dynamic_cast<AGeoBox*>(ShapeCopy))
    {
        box->str2dx = width;
        box->str2dy = ySize;
    }
    else if (auto * tube = dynamic_cast<AGeoTube*>(ShapeCopy))
        tube->str2rmax = width;
    else if (auto * polygon = dynamic_cast<AGeoPolygon*>(ShapeCopy))
    {
        polygon->strNedges = edges;
        polygon->str2rmaxL = polygon->str2rmaxU = width;
    }
    else return false;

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
    if (AGridHub::checkBulkShape(obj).isEmpty() &&
        Thickness->text().trimmed() == AGridHub::contentThickness(obj->Shape))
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
