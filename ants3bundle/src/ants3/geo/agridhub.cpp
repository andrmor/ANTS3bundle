#include "agridhub.h"
#include "ageoobject.h"
#include "ageotype.h"
#include "ageoshape.h"
#include "agridelementrecord.h"
#include "ageometryhub.h"

#include <QDebug>
#include <cmath>

AGridHub::~AGridHub()
{
    clear();
}

void AGridHub::clear()
{
    for (AGridElementRecord * gr : GridRecords) delete gr;
    GridRecords.clear();
}

AGridHub & AGridHub::getInstance()
{
    static AGridHub instance;
    return instance;
}

const AGridHub & AGridHub::getConstInstance()
{
    return getInstance();
}

QString AGridHub::checkCellDimensions(int shape, double size1, double size2, double dz)
{
    if (shape < 0 || shape > 2) return "Unknown grid element shape";
    if (!std::isfinite(size1) || size1 <= 0 ||
        !std::isfinite(dz) || dz <= 0 ||
        (shape != 2 && (!std::isfinite(size2) || size2 <= 0)))
        return "Grid element dimensions must be finite and positive (mm)";
    return "";
}

QString AGridHub::checkGeneration(int shape, double p0, double p1, double p2)
{
    QString error = checkCellDimensions(shape, 0.5*p0, 0.5*p1, 0.5*p2);
    if (!error.isEmpty()) return error;

    if (shape == 2)
    {
        if (!std::isfinite(p1) || p1 <= 0 || p1 >= p0)
            return "The opening must be positive and smaller than the hexagonal cell (mm)";
    }
    else if (p2 >= p0 || (shape == 1 && p2 >= p1))
        return "The wire diameter must be smaller than each pitch (mm)";
    return "";
}

static QString * bulkHeightExpression(AGeoShape * shape)
{
    if (auto * box = dynamic_cast<AGeoBox*>(shape)) return &box->str2dz;
    if (auto * tube = dynamic_cast<AGeoTube*>(shape)) return &tube->str2dz;
    if (auto * polygon = dynamic_cast<AGeoPolygon*>(shape)) return &polygon->str2dz;
    return nullptr;
}

QString AGridHub::checkBulkShape(const AGeoObject * grid)
{
    if (dynamic_cast<const AGeoBox*>(grid->Shape)) return "";
    if (auto * tube = dynamic_cast<const AGeoTube*>(grid->Shape))
    {
        if (tube->rmin != 0) return "The grid Cylinder must have zero inner diameter.";
        return "";
    }
    auto * polygon = dynamic_cast<const AGeoPolygon*>(grid->Shape);
    if (!polygon) return "Unsupported bulk shape. Use Box, Cylinder or Polygon.";
    if (polygon->nedges < 3 || polygon->dphi != 360.0 ||
        polygon->rminL != 0 || polygon->rminU != 0 || polygon->rmaxL != polygon->rmaxU)
        return "The grid Polygon must be a solid regular prism with equal end diameters and a full 360 degree span.";
    return "";
}

void AGridHub::setBulkHeight(AGeoShape * shape, double halfHeight, const QString & expression)
{
    if (QString * height = bulkHeightExpression(shape))
    {
        shape->setHeight(halfHeight);
        *height = expression;
    }
}

// Undo only the generator's outer parentheses. A manually edited bulk may
// contain several parenthesized terms and still end in the same suffix.
QString AGridHub::contentThickness(AGeoShape * bulk)
{
    const QString height = bulk->getFullHeightString().trimmed();
    if (height.isEmpty())
        return QString::number(2 * (bulk->getHeight() - AGridHub::Clearance), 'g', 15);

    const QString clearance = QString::number(2 * AGridHub::Clearance);
    const QString suffix = ") + " + clearance;
    if (height.startsWith('(') && height.endsWith(suffix))
    {
        int depth = 0;
        for (int i = 0; i < height.size(); ++i)
        {
            if (height[i] == '(') ++depth;
            if (height[i] == ')') --depth;
            if (depth == 0)
            {
                if (i == height.size() - suffix.size()) return height.mid(1, i - 1);
                break;
            }
        }
    }
    return "(" + height + ") - " + clearance;
}

void AGridHub::setContentThickness(AGeoShape * bulk, double thickness, const QString & expression)
{
    QString height;
    if (!expression.isEmpty())
        height = "(" + expression + ") + " + QString::number(2 * Clearance);
    setBulkHeight(bulk, 0.5 * thickness + Clearance, height);
}

static QString checkGrid(AGeoObject * grid)
{
    const QString error = AGridHub::checkBulkShape(grid);
    if (!error.isEmpty()) return error;

    AGeoObject * cell = grid->getGridElement();
    if (!cell || !cell->fActive || !cell->Shape) return "Missing or disabled grid element";

    const auto * ge = static_cast<const ATypeGridElementObject*>(cell->Type);
    return AGridHub::checkCellDimensions(ge->shape, ge->size1, ge->size2, grid->Shape->getHeight());
}

static QString checkActiveGrids(AGeoObject * obj)
{
    // Instances are already expanded. Skip the templates and inactive branches.
    if (!obj->fActive || obj->Type->isPrototypeCollection() || obj->Type->isCompositeContainer()) return "";

    if (obj->Type->isGrid())
    {
        const QString error = checkGrid(obj);
        if (!error.isEmpty()) return "Optical grid " + obj->Name + ": " + error;
    }
    for (AGeoObject * child : obj->HostedObjects)
    {
        const QString error = checkActiveGrids(child);
        if (!error.isEmpty()) return error;
    }
    return "";
}

QString AGridHub::checkReadyForRun() const
{
    return checkActiveGrids(AGeometryHub::getConstInstance().World);
}

AGridElementRecord * AGridHub::createGridRecord(AGeoObject * obj)
{
    AGeoObject * geObj = obj->getGridElement();
    if (!geObj) return nullptr;
    if (!geObj->Type->isGridElement()) return nullptr;

    ATypeGridElementObject * GE = static_cast<ATypeGridElementObject*>(geObj->Type);
    return new AGridElementRecord(GE->shape, GE->size1, GE->size2);
}

void AGridHub::convertObjToGrid(AGeoObject * obj)
{
    delete obj->Type; obj->Type = new ATypeGridObject();
    QString name = obj->Name;

    //grid element inside
    AGeoObject* elObj = new AGeoObject();
    delete elObj->Type;
    ATypeGridElementObject * GE = new ATypeGridElementObject();
    elObj->Type = GE;
    elObj->Name = "GridElement_" + name;
    elObj->color = 1;
    elObj->Material = obj->Material;
    obj->addObjectFirst(elObj);

    shapeGrid(obj, 1, {10, 10, 1, {}, {}, {}}, 0); // crossed wires
}

void AGridHub::shapeGrid(AGeoObject *obj, int shape, const AGridDimensions & dimensions, int wireMat)
{
    if (!obj || !obj->Type->isGrid() || !checkBulkShape(obj).isEmpty()) return;

    const double p0 = dimensions.size1;
    const double p1 = dimensions.size2;
    const double p2 = dimensions.thickness;
    AGeoObject * GEobj = obj->getGridElement();
    if (!GEobj) return;

    const AGeometryHub & GeoHub = AGeometryHub::getConstInstance();
    ATypeGridElementObject * GE = static_cast<ATypeGridElementObject*>(GEobj->Type);

    // Keep references to the physical wall when regenerating a hexagonal grid.
    QString wallName;
    if (shape == 2 && GE->shape == 2 && GEobj->HostedObjects.size() == 1)
        wallName = GEobj->HostedObjects.front()->Name;

    //clear anything which is inside grid element
    for (int i = GEobj->HostedObjects.size() - 1; i > -1; i--)
    {
        //qDebug() << "...."<< GEobj->HostedObjects[i]->Name;
        GEobj->HostedObjects[i]->clearAll();
    }
    GEobj->HostedObjects.clear();

    GE->shape = shape;
    GE->size1 = 0.5 * p0;
    GE->size2 = 0.5 * p1;
    GE->str2size1 = dimensions.expr1;
    GE->str2size2 = dimensions.expr2;
    setContentThickness(obj->Shape, p2, dimensions.exprThickness);

    // Daughters own ordinary expressions after generation, including composite members.
    enum Edge {Left, Right, Top, Bottom};
    auto makeWire = [&](Edge edge)
    {
        const bool alongY = edge == Left || edge == Right;
        const bool positive = edge == Right || edge == Top;
        const double length = alongY ? p1 : p0;
        const double offset = alongY ? GE->size1 : GE->size2;
        const QString & pitch = alongY ? dimensions.expr1 : dimensions.expr2;
        auto * tube = new AGeoTubeSeg(0, 0.5*p2, 0.5*length, positive ? 90 : -90, positive ? 270 : 90);
        tube->str2rmax = dimensions.exprThickness;
        tube->str2dz = alongY ? dimensions.expr2 : dimensions.expr1;

        auto * wire = new AGeoObject(new ATypeSingleObject(), tube);
        const int axis = alongY ? 0 : 1;
        wire->Position[axis] = positive ? offset : -offset;
        if (!pitch.isEmpty())
            wire->PositionStr[axis] = (positive ? "0.5*(" : "-0.5*(") + pitch + ")";
        wire->Orientation[0] = alongY ? 0 : 90;
        wire->Orientation[1] = 90;
        wire->Material = wireMat;
        return wire;
    };

    switch (shape)
    {
    case 0: // parallel wires
    {
        for (Edge edge : {Right, Left})
        {
            AGeoObject * wire = makeWire(edge);
            wire->Name = GeoHub.generateObjectName("Wire");
            GEobj->addObjectFirst(wire);
        }
        break;
    }
    case 1: // mesh
    {
        AGeoObject* com = new AGeoObject();
        com->Name = GeoHub.generateObjectName("Wires");
        GeoHub.convertObjToComposite(com);
        com->Material = wireMat;
        com->clearCompositeMembers();
        AGeoObject * logicals = com->getContainerWithLogical();

        AGeoObject * w1 = makeWire(Left);
        AGeoObject * w2 = makeWire(Right);
        AGeoObject * w3 = makeWire(Top);
        AGeoObject * w4 = makeWire(Bottom);
        w1->Name = GeoHub.generateObjectName("Wire_1");
        w2->Name = GeoHub.generateObjectName("Wire_2");
        w3->Name = GeoHub.generateObjectName("Wire_3");
        w4->Name = GeoHub.generateObjectName("Wire_4");
        for (AGeoObject * wire : {w1, w2, w3, w4}) logicals->addObjectLast(wire);

        AGeoComposite * comSh = static_cast<AGeoComposite*>(com->Shape);
        comSh->GenerationString = "TGeoCompositeShape( " +
                w1->Name + " + " +
                w2->Name + " + " +
                w3->Name + " + " +
                w4->Name + " )";

        GEobj->addObjectFirst(com);
        break;
    }
    case 2: // hexagonal wall, radii measured to the flats
    {
        if (wallName.isEmpty()) wallName = GeoHub.generateObjectName("Wires");
        auto * polygon = new AGeoPolygon(6, 360.0, 0.5*p2, GE->size2, GE->size1, GE->size2, GE->size1);
        polygon->str2rmaxL = polygon->str2rmaxU = dimensions.expr1;
        polygon->str2rminL = polygon->str2rminU = dimensions.expr2;
        polygon->str2dz = dimensions.exprThickness;
        auto * wall = new AGeoObject(wallName, polygon);
        wall->Material = wireMat;
        GEobj->addObjectFirst(wall);
        break;
    }

    default:
        qWarning() << "Unknown grid element shape!";
        return;
    }
    GEobj->updateGridElementShape();
}
