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

static QString checkGrid(AGeoObject * grid)
{
    AGeoObject * cell = grid->getGridElement();
    if (!cell || !cell->fActive || !cell->Shape) return "Missing or disabled grid element";

    const auto * ge = static_cast<const ATypeGridElementObject*>(cell->Type);
    QString error = AGridHub::checkCellDimensions(ge->shape, ge->size1, ge->size2, ge->dz);
    if (!error.isEmpty()) return error;

    // The navigator uses the solid, while the tracer uses the dimensions in Type.
    if (!grid->Shape || !qFuzzyCompare(grid->Shape->getHeight(), ge->dz))
        return "The grid and its elementary cell must have the same thickness";

    if (ge->shape != 2)
    {
        const auto * box = dynamic_cast<const AGeoBox*>(cell->Shape);
        if (box && qFuzzyCompare(box->dx, ge->size1) && qFuzzyCompare(box->dy, ge->size2) &&
            qFuzzyCompare(box->dz, ge->dz)) return "";
    }
    else
    {
        const auto * hex = dynamic_cast<const AGeoPolygon*>(cell->Shape);
        if (hex && hex->nedges == 6 && hex->dphi == 360.0 && hex->rminL == 0 && hex->rminU == 0 &&
            qFuzzyCompare(hex->rmaxL, ge->size1) && qFuzzyCompare(hex->rmaxU, ge->size1) &&
            qFuzzyCompare(hex->dz, ge->dz)) return "";

        // Also accept a polygon with explicit end sections.
        const auto * pg = dynamic_cast<const AGeoPgon*>(cell->Shape);
        if (pg && pg->nedges == 6 && pg->phi == 0 && pg->dphi == 360.0 && pg->Sections.size() == 2)
        {
            const auto & low = pg->Sections.front();
            const auto & high = pg->Sections.back();
            if (low.rmin == 0 && high.rmin == 0 && qFuzzyCompare(low.rmax, ge->size1) &&
                qFuzzyCompare(high.rmax, ge->size1) && qFuzzyCompare(low.z, -ge->dz) &&
                qFuzzyCompare(high.z, ge->dz)) return "";
        }
    }
    return "Grid element shape or dimensions disagree with Type in the geometry configuration";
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
    GE->dz = obj->Shape->getHeight();
    if (GE->dz == 0) GE->dz = 1.001;
    elObj->Name = "GridElement_" + name;
    elObj->color = 1;
    elObj->Material = obj->Material;
    obj->addObjectFirst(elObj);
    elObj->updateGridElementShape();

    shapeGrid(obj, 1, 10, 10, 1, 0);
        //mesh - 1, pitchX, pitchY, wireDiameter
}

void AGridHub::shapeGrid(AGeoObject *obj, int shape, double p0, double p1, double p2, int wireMat)
{
    //qDebug() << "Grid shape request:"<<shape<<p0<<p1<<p2;
    if (!obj) return;
    if (!obj->Type->isGrid()) return;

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
    GE->dz    = 0.5*p2 + Clearance;
    obj->Shape->setHeight(GE->dz);
    GE->size1 = 0.5 * p0;
    GE->size2 = 0.5 * p1;

    switch (shape)
    {
    case 0: // parallel wires
    {
        AGeoObject * w = new AGeoObject(new ATypeSingleObject(), new AGeoTubeSeg(0, 0.5*p2, 0.5*p1, 90, 270));
        w->Position[0] = 0.5 * p0;
        w->Orientation[1] = 90.0;
        w->Material = wireMat;
        w->Name = GeoHub.generateObjectName("Wire");
        GEobj->addObjectFirst(w);

        w = new AGeoObject(new ATypeSingleObject(), new AGeoTubeSeg(0, 0.5*p2, 0.5*p1, -90, 90));
        w->Position[0] = -0.5 * p0;
        w->Orientation[1] = 90.0;
        w->Material = wireMat;
        w->Name = AGeometryHub::getInstance().generateObjectName("Wire");
        GEobj->addObjectFirst(w);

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

        AGeoObject * w1 = new AGeoObject();
        w1->Name = GeoHub.generateObjectName("Wire_1");
        delete w1->Shape; w1->Shape = new AGeoTubeSeg(0, 0.5*p2, 0.5*p1, -90.0, 90.0);
        w1->Position[0] = -0.5 * p0;
        w1->Orientation[1] = 90.0;
        w1->Material = wireMat;
        logicals->addObjectFirst(w1);

        AGeoObject * w2 = new AGeoObject();
        w2->Name = GeoHub.generateObjectName("Wire_2");
        delete w2->Shape; w2->Shape = new AGeoTubeSeg(0, 0.5*p2, 0.5*p1, 90.0, 270.0);
        w2->Position[0] = 0.5 * p0;
        w2->Orientation[1] = 90.0;
        w2->Material = wireMat;
        logicals->addObjectLast(w2);

        AGeoObject * w3 = new AGeoObject();
        w3->Name = GeoHub.generateObjectName("Wire_3");
        delete w3->Shape; w3->Shape = new AGeoTubeSeg(0, 0.5*p2, 0.5*p0, 90.0, 270.0);
        w3->Position[1] = 0.5 * p1;
        w3->Orientation[0] = 90.0;
        w3->Orientation[1] = 90.0;
        w3->Material = wireMat;
        logicals->addObjectLast(w3);

        AGeoObject * w4 = new AGeoObject();
        w4->Name = GeoHub.generateObjectName("Wire_4");
        delete w4->Shape; w4->Shape = new AGeoTubeSeg(0, 0.5*p2, 0.5*p0, -90.0, 90.0);
        w4->Position[1] = -0.5 * p1;
        w4->Orientation[0] = 90.0;
        w4->Orientation[1] = 90.0;
        w4->Material = wireMat;
        logicals->addObjectLast(w4);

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
