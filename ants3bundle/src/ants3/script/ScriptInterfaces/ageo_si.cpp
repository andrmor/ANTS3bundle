#include "ageo_si.h"
#include "ageometryhub.h"
#include "amaterialhub.h"
#include "ageoobject.h"
#include "ageoshape.h"
#include "ageotype.h"
//#include "afiletools.h"
#include "avector.h"
#include "ascripthub.h"
#include "ageospecial.h"
#include "asensorhub.h"

#include <QDebug>

#include <array>

AGeo_SI::AGeo_SI() :
    AScriptInterface(), GeoHub(AGeometryHub::getInstance())
{
    Description = "Geometry configurator. Based on CERN ROOT TGeoManager";

    QString s = "It is filled with the given material (material index iMat)\n"
                "and positioned inside 'container' object\n"
                "at coordinates (x,y,z) and orientation angles (phi,thetha,psi)\n"
                "in the local frame of the container;\n"
                "Requires updateGeometry() to take effect!";

    Help["box"] = "Add a box 'name' with the sizes (sizeX,sizeY,sizeZ).\n" + s;
    Help["cylinder"] = "Add a cylinder 'name' with the given diameter and height.\n" + s;
    Help["tube"] = "Add a tube 'name' with the given outer and inner diameters and height.\n" + s;
    Help["cone"] =  "Add a cone 'name' with the given top and bottom diameters and height.\n" +s;
    Help["polygone"] =  "Add a polygon 'name' with the given number of edges, top and bottom diameters of the inscribed "
                        "circles and height.\n" +s;
    Help["sphere"] = "Add a sphere 'name' with the given diameter.\n" + s;
    Help["srb8"] = "Add a TGeoArb8 object with name 'name' and the given height and two arrays,\n"
                   "containing X and Y coordinates of the nodes.\n"+ s;
    Help["customTGeo"] = "Add an object with name 'name' and the shape generated using the CERN ROOT geometry system.\n" + s +
                   "\nFor example, to generate a box of (10,10,10) half sizes use the generation string \"TGeoBBox(10, 10, 10)\".\n"
                   "To generate a composite object, first create logical volumes (using TGeo command or \"Box\" etc), and then "
                   "create the composite using, e.g., the generation string \"TGeoCompositeShape( name1 + name2 )\". Note that the logical volume is removed "
                   "from the generation list after it was used by composite object generator!";

    Help["tesselated"] = "Add a tessellated volume (defined by bounding polygons of size 3 or 4).\n"
                         "It is possible to provide either directly an array of faces with vertixes [iFacet] [iVertex] [xyz],\n"
                         "or to give separately an array of vertices ([iVertex] [xyz]), and an array of facets using vertex indexes ([iFace] [3or4indexesOfVertexes])"
                         "The faces should be defined counter-clock wise so the normal is pointed outside of the volume.";

    Help["setLineProperties"] = "Set color, width and style of the line for visualisation of the object \"name\".";
    Help["clearWorld"] = "Remove all objects and prototypes leaving only World.\nRequires updateGeometry() to be called (can be after adding all required objects)!";

    Help["clearHosted"] = "Remove all objects hosted inside the given Object.\nRequires updateGeometry().";
    Help["removeWithHosted"] = "Remove the object and all objects hosted inside.\nRequires updateGeometry().";

    Help["updateGeometry"] = "Update geometry and optionally run the geometry check for conflicts.\n"
                             "To update the view at the geometry window use geowin.redraw()";

    Help["stack"] = "Add empty stack. Objects can be added to the stack by giving the stack name as their container.";
    Help["group"] = "Add empty group: a logical assembly of objects without a shape or material.\n"
                    "Objects are added to the group by giving the group name as their container;\n"
                    "their positions and orientations are given in the local frame of the group.\n"
                    "The group is positioned inside 'container' at (x,y,z) with orientation (phi,theta,psi).\n"
                    "Groups can be nested and placed inside prototypes.\n"
                    "A group cannot be placed inside a stack, grid, instance, monitor, composite container or member, or locked object,\n"
                    "or directly in the prototype collection. Groups cannot have special roles.\n"
                    "Requires updateGeometry() to take effect!";
    //                "After the last element is added, call InitializeStack(StackName, Origin) function. "
    //                "It will automatically calculate x,y and z positions of all elements, keeping user-configured xyz position of the Origin element.";
    //Help["initializeStack"] = "Call this function after the last element has been added to the stack."
    //                          "It will automatically calculate x,y and z positions of all elements, keeping user-configured xyz position of the Origin element.";

    Help["setEnabled"] = "Enable or disable the volume with the providfed name, or,\n"
                         "if the name ends with '*', all volumes with the name starting with the provided string.)\n"
                         "Requires updateGeometry() to take effect!";

    Help["getPassedVoulumes"] = "Go through the defined geometry in a straight line from startXYZ in the direction startVxVyVz\n"
                                "and return array of [X Y Z MaterualIndex VolumeName NodeIndex] for all volumes on the way until final exit to the World\n"
                                "the X Y Z are coordinates of the entrance points";

    Help["setPhotonFunctional"] = "Assign a model and its settings to a geometry template before geo.updateGeometry().";
    Help["getPhotonFunctionalIndices"] = "Global indices in registration order for this template across all Instances or within one named Instance. Call geo.updateGeometry() after geometry edits and before using indices. No match aborts.";
    Help["getConfigObjectForPhotonFunctional"] = "Return effective settings for this index. For OpticalFiber length and active WireGrid dimensions, the numeric value is resolved and the corresponding str field stores the expression.";
    Help["configurePhotonFunctional"] = "Override settings of the same model type. The optional target also establishes a directional link. Use connectPhotonFunctionals alone to inherit settings. "
                                        "For OpticalFiber length and WireGrid dimensions a nonempty expression takes precedence. Clear e.g. strPitchX_mm to assign PitchX_mm directly.";
    Help["connectPhotonFunctionals"] = "Connect source to destination, optionally both ways. Reactivates endpoints. Disconnect conflicting outgoing links first. Fiber self-links are deprecated.";
    Help["disconnectPhotonFunctional"] = "Remove only the outgoing link. Retain the model settings.";
    Help["clearPhotonFunctionalAttribution"] = "Remove all overrides, connections and disabled states.";
    Help["clearPhotonFunctionalConnections"] = "Clear all links and disabled states, retaining overrides.";
    Help["resetPhotonFunctionalModel"] = "Restore inherited settings without changing connections or disabled state.";
    Help["setPhotonFunctionalDisabled"] = "Disable or re-enable a linking model with neither incoming nor outgoing links. Material transport remains active.";
    Help["disableUnconnectedFunctionals"] = "Disable isolated linking models, optionally for one template. Return total disabled in the selection, including those already disabled.";
    Help["getGeoConstValue"] = "Get value of the GeoConstant identified by the provided name";
    Help["setGeoConstValue"] = "Set value of the GeoConstant identified by the provided name to the new value.\n"
                               "Note that if an expression was previously defined for that GeoConstant, it will be cleared.\n"
                               "The modification is preserved if config.updateConfig() is subsequently called but by itself this method does not require it.\n";
}

AGeo_SI::~AGeo_SI()
{
    clearGeoObjects();
}

bool AGeo_SI::beforeRun()
{
    clearGeoObjects();
    return true;
}

/*
void AGeo_SI::box(QString name, double Lx, double Ly, double Lz, int iMat, QString container,
                  double x, double y, double z, double phi, double theta, double psi)
{
    AGeoObject* o = new AGeoObject(name, container, iMat,
                                   new AGeoBox(0.5*Lx, 0.5*Ly, 0.5*Lz),
                                   x,y,z, phi,theta,psi);
    GeoObjects.push_back(o);
}
*/

bool AGeo_SI::checkPosOri(QVariantList position, QVariantList orientation, std::array<double,3> & pos, std::array<double,3> & ori)
{
    if (position.size() != 3)
    {
        abort("position argument should be an array of X, Y and Z");
        return false;
    }
    if (orientation.size() != 3)
    {
        abort("position argument should be an array of phi, theta and psi");
        return false;
    }
    for (size_t i = 0; i < 3; i++)
    {
        pos[i] = position[i].toDouble();
        ori[i] = orientation[i].toDouble();
    }
    return true;
}

void AGeo_SI::box(QString name, QVariantList fullSizes, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    std::array<double,3> pos, ori, L;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    if (fullSizes.size() != 3)
    {
        abort("fullSizes should be an array of full sizes in x, y and z directions");
        return;
    }
    for (size_t i = 0; i < 3; i++) L[i] = fullSizes[i].toDouble();

    AGeoObject * o = new AGeoObject(name, container, iMat, new AGeoBox(0.5 * L[0], 0.5 * L[1], 0.5 * L[2]), pos, ori);

    GeoObjects.push_back(o);
}

/*
void AGeo_SI::parallelepiped(QString name, double Lx, double Ly, double Lz, double Alpha, double Theta, double Phi, int iMat, QString container,
                             double x, double y, double z, double phi, double theta, double psi)
{
    AGeoObject* o = new AGeoObject(name, container, iMat,
                                   new AGeoPara(0.5*Lx, 0.5*Ly, 0.5*Lz, Alpha, Theta, Phi),
                                   x,y,z, phi,theta,psi);
    GeoObjects.push_back(o);
}
*/

void AGeo_SI::parallelepiped(QString name, QVariantList fullSizes, QVariantList angles, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    std::array<double,3> pos, ori, L, A;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    if (fullSizes.size() != 3)
    {
        abort("'fullSizes' should be an array of full sizes in x, y and z directions");
        return;
    }
    if (angles.size() != 3)
    {
        abort("'angles' should be an array of three angles");
        return;
    }
    for (size_t i = 0; i < 3; i++)
    {
        L[i] = fullSizes[i].toDouble();
        A[i] = angles[i].toDouble();
    }

    AGeoObject * o = new AGeoObject(name, container, iMat, new AGeoPara(0.5*L[0], 0.5*L[1], 0.5*L[2], A[0], A[1], A[2]), pos, ori);

    GeoObjects.push_back(o);
}

/*
void AGeo_SI::trap(QString name, double LXlow, double LXup, double Ly, double Lz, int iMat, QString container, double x, double y, double z, double phi, double theta, double psi)
{
    AGeoObject* o = new AGeoObject(name, container, iMat,
                                   new AGeoTrd1(0.5*LXlow, 0.5*LXup, 0.5*Ly, 0.5*Lz),
                                   x,y,z, phi,theta,psi);
    GeoObjects.push_back(o);
}
*/

void AGeo_SI::trap(QString name, double LXlow, double LXup, double Ly, double Lz, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * o = new AGeoObject(name, container, iMat, new AGeoTrd1(0.5*LXlow, 0.5*LXup, 0.5*Ly, 0.5*Lz), pos, ori);

    GeoObjects.push_back(o);
}

/*
void AGeo_SI::trap2(QString name, double LXlow, double LXup, double LYlow, double LYup, double Lz, int iMat, QString container, double x, double y, double z, double phi, double theta, double psi)
{
    AGeoObject* o = new AGeoObject(name, container, iMat,
                                   new AGeoTrd2(0.5*LXlow, 0.5*LXup, 0.5*LYlow, 0.5*LYup, 0.5*Lz),
                                   x,y,z, phi,theta,psi);
    GeoObjects.push_back(o);
}
*/

void AGeo_SI::trap2(QString name, double LXlow, double LXup, double LYlow, double LYup, double Lz, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * o = new AGeoObject(name, container, iMat, new AGeoTrd2(0.5*LXlow, 0.5*LXup, 0.5*LYlow, 0.5*LYup, 0.5*Lz), pos, ori);

    GeoObjects.push_back(o);
}

/*
void AGeo_SI::cylinder(QString name, double outerD, double h, int iMat, QString container, double x, double y, double z, double phi, double theta, double psi)
{
    AGeoObject * o = new AGeoObject(name, container, iMat, new AGeoTube(0, 0.5*outerD, 0.5*h), x,y,z, phi,theta,psi);

    GeoObjects.push_back(o);
}
*/

void AGeo_SI::cylinder(QString name, double outerD, double h, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * o = new AGeoObject(name, container, iMat, new AGeoTube(0, 0.5*outerD, 0.5*h), pos, ori);

    GeoObjects.push_back(o);
}

/*
void AGeo_SI::tube(QString name, double outerD, double innerD, double h, int iMat, QString container, double x, double y, double z, double phi, double theta, double psi)
{
    if (innerD >= outerD)
    {
        abort("Inner diameter should be smaller than the outer one");
        return;
    }
    AGeoObject * o = new AGeoObject(name, container, iMat,
                                   new AGeoTube(0.5*innerD, 0.5*outerD, 0.5*h),
                                   x,y,z, phi,theta,psi);
    GeoObjects.push_back(o);
}
*/

void AGeo_SI::tube(QString name, double outerD, double innerD, double h, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    if (innerD >= outerD)
    {
        abort("Inner diameter should be smaller than the outer one");
        return;
    }

    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * o = new AGeoObject(name, container, iMat, new AGeoTube(0.5*innerD, 0.5*outerD, 0.5*h), pos, ori);

    GeoObjects.push_back(o);
}

/*
void AGeo_SI::tubeSegment(QString name, double outerD, double innerD, double h, double Phi1, double Phi2, int iMat, QString container, double x, double y, double z, double phi, double theta, double psi)
{
    if (innerD >= outerD)
    {
        abort("Inner diameter should be smaller than the outer one");
        return;
    }
    AGeoObject * o = new AGeoObject(name, container, iMat,
                                   new AGeoTubeSeg(0.5*innerD, 0.5*outerD, 0.5*h, Phi1, Phi2),
                                   x,y,z, phi,theta,psi);
    GeoObjects.push_back(o);
}
*/

void AGeo_SI::tubeSegment(QString name, double outerD, double innerD, double h, double Phi1, double Phi2, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    if (innerD >= outerD)
    {
        abort("Inner diameter should be smaller than the outer one");
        return;
    }

    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * o = new AGeoObject(name, container, iMat, new AGeoTubeSeg(0.5*innerD, 0.5*outerD, 0.5*h, Phi1, Phi2), pos, ori);

    GeoObjects.push_back(o);
}

/*
void AGeo_SI::tubeCut(QString name, double outerD, double innerD, double h, double Phi1, double Phi2,
                      QVariantList Nlow, QVariantList Nhigh,
                      int iMat, QString container, double x, double y, double z, double phi, double theta, double psi)
{
    if (innerD >= outerD)
    {
        abort("Inner diameter should be smaller than the outer one");
        return;
    }
    if (Nlow.size() != 3 || Nhigh.size() != 3)
    {
        abort("Nlow and Nhigh should be unitary vectors (size=3) of the normals to the cuts");
        return;
    }

    std::array<double, 3> al, ah;
    for (int i = 0; i < 3; i++)
    {
        al[i] = Nlow[i] .toDouble();
        ah[i] = Nhigh[i].toDouble();
    }

    AGeoObject * o = new AGeoObject(name, container, iMat,
                                   new AGeoCtub(0.5*innerD, 0.5*outerD, 0.5*h, Phi1, Phi2, al[0], al[1], al[2], ah[0], ah[1], ah[2]),
                                   x,y,z, phi,theta,psi);
    GeoObjects.push_back(o);
}
*/

void AGeo_SI::tubeCut(QString name, double outerD, double innerD, double h, double Phi1, double Phi2, QVariantList Nlow, QVariantList Nhigh, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    if (innerD >= outerD)
    {
        abort("Inner diameter should be smaller than the outer one");
        return;
    }
    if (Nlow.size() != 3 || Nhigh.size() != 3)
    {
        abort("Nlow and Nhigh should be unitary vectors (size=3) of the normals to the cuts");
        return;
    }

    std::array<double, 3> al, ah;
    for (int i = 0; i < 3; i++)
    {
        al[i] = Nlow[i] .toDouble();
        ah[i] = Nhigh[i].toDouble();
    }

    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * o = new AGeoObject(name, container, iMat, new AGeoCtub(0.5*innerD, 0.5*outerD, 0.5*h, Phi1, Phi2, al[0], al[1], al[2], ah[0], ah[1], ah[2]), pos, ori);

    GeoObjects.push_back(o);
}

/*
void AGeo_SI::tubeElliptical(QString name, double Dx, double Dy, double height, int iMat, QString container, double x, double y, double z, double phi, double theta, double psi)
{
    AGeoObject* o = new AGeoObject(name, container, iMat,
                                   new AGeoEltu(0.5*Dx, 0.5*Dy, 0.5*height),
                                   x,y,z, phi,theta,psi);
    GeoObjects.push_back(o);
}
*/

void AGeo_SI::tubeElliptical(QString name, double Dx, double Dy, double height, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * o = new AGeoObject(name, container, iMat, new AGeoEltu(0.5*Dx, 0.5*Dy, 0.5*height), pos, ori);

    GeoObjects.push_back(o);
}

/*
void AGeo_SI::polygon(QString name, int edges, double inscribDiameter, double h, int iMat, QString container, double x, double y, double z, double phi, double theta, double psi)
{
    AGeoObject * o = new AGeoObject(name, container, iMat,
                                    new AGeoPolygon(edges, 0.5*h, 0.5*inscribDiameter, 0.5*inscribDiameter),
                                    x,y,z, phi,theta,psi);
    GeoObjects.push_back(o);
}
*/

void AGeo_SI::polygon(QString name, int edges, double inscribDiameter, double h, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * o = new AGeoObject(name, container, iMat, new AGeoPolygon(edges, 0.5*h, 0.5*inscribDiameter, 0.5*inscribDiameter), pos, ori);

    GeoObjects.push_back(o);
}

/*
void AGeo_SI::polygonSegment(QString name, int edges, double DtopOut, double DtopIn, double DbotOut, double DbotIn, double h, double dPhi, int iMat, QString container, double x, double y, double z, double phi, double theta, double psi)
{
    AGeoObject * o = new AGeoObject(name, container, iMat,
                                    new AGeoPolygon(edges, dPhi, 0.5*h, 0.5*DbotIn, 0.5*DbotOut, 0.5*DtopIn, 0.5*DtopOut),
                                    x,y,z, phi,theta,psi);
    GeoObjects.push_back(o);
}
*/

void AGeo_SI::polygonSegment(QString name, int edges, double DtopOut, double DtopIn, double DbotOut, double DbotIn, double h, double dPhi, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * o = new AGeoObject(name, container, iMat, new AGeoPolygon(edges, dPhi, 0.5*h, 0.5*DbotIn, 0.5*DbotOut, 0.5*DtopIn, 0.5*DtopOut), pos, ori);

    GeoObjects.push_back(o);
}

/*
void AGeo_SI::pGon(QString name, int numEdges, QVariantList sections, double Phi, double dPhi, int iMat, QString container, double x, double y, double z, double phi, double theta, double psi)
{
    if (numEdges < 3)
    {
        abort("Number of edges should be at least 3");
        return;
    }
    AGeoPgon * p = new AGeoPgon();
    p->nedges = numEdges;
    p->phi    = Phi;
    p->dphi   = dPhi;
    p->Sections.clear();

    std::vector<std::array<double,3>> vecSections;
    bool ok = getSectionsPoly(sections, vecSections);
    if (!ok) return;

    for (const auto & s : vecSections)
        p->Sections.push_back( APolyCGsection(s[0], 0.5*s[1], 0.5*s[2]) );   //z rmin rmax

    AGeoObject * o = new AGeoObject(name, container, iMat, p,
                                   x,y,z, phi,theta,psi);
    GeoObjects.push_back(o);
}
*/

void AGeo_SI::pGon(QString name, int numEdges, QVariantList sections, double Phi, double dPhi, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    if (numEdges < 3)
    {
        abort("Number of edges should be at least 3");
        return;
    }

    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoPgon * p = new AGeoPgon();
    p->nedges = numEdges;
    p->phi    = Phi;
    p->dphi   = dPhi;
    p->Sections.clear();

    std::vector<std::array<double,3>> vecSections;
    ok = getSectionsPoly(sections, vecSections);
    if (!ok) return;

    for (const auto & s : vecSections)
        p->Sections.push_back( APolyCGsection(s[0], 0.5*s[1], 0.5*s[2]) );   //z rmin rmax

    AGeoObject * o = new AGeoObject(name, container, iMat, p, pos, ori);

    GeoObjects.push_back(o);
}

/*
void AGeo_SI::cone(QString name, double Dtop, double Dbot, double h, int iMat, QString container, double x, double y, double z, double phi, double theta, double psi)
{
    AGeoObject* o = new AGeoObject(name, container, iMat,
                                   new AGeoCone(0.5*h, 0.5*Dbot, 0.5*Dtop),
                                   x,y,z, phi,theta,psi);
    GeoObjects.push_back(o);
}
*/

void AGeo_SI::cone(QString name, double Dtop, double Dbot, double h, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * o = new AGeoObject(name, container, iMat, new AGeoCone(0.5*h, 0.5*Dbot, 0.5*Dtop), pos, ori);

    GeoObjects.push_back(o);
}

/*
void AGeo_SI::conicalTube(QString name, double DtopOut,  double DtopIn, double DbotOut, double DbotIn, double h, int iMat, QString container, double x, double y, double z, double phi, double theta, double psi)
{
    AGeoObject* o = new AGeoObject(name, container, iMat,
                                   new AGeoCone(0.5*h, 0.5*DbotIn, 0.5*DbotOut, 0.5*DtopIn, 0.5*DtopOut),
                                   x,y,z, phi,theta,psi);
    GeoObjects.push_back(o);
}
*/

void AGeo_SI::conicalTube(QString name, double DtopOut, double DtopIn, double DbotOut, double DbotIn, double h, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * o = new AGeoObject(name, container, iMat, new AGeoCone(0.5*h, 0.5*DbotIn, 0.5*DbotOut, 0.5*DtopIn, 0.5*DtopOut), pos, ori);

    GeoObjects.push_back(o);
}

/*
void AGeo_SI::coneSegment(QString name, double DtopOut, double DtopIn, double DbotOut, double DbotIn, double h, double phi1, double phi2, int iMat, QString container, double x, double y, double z, double phi, double theta, double psi)
{
    AGeoObject* o = new AGeoObject(name, container, iMat,
                                   new AGeoConeSeg(0.5*h, 0.5*DbotIn, 0.5*DbotOut, 0.5*DtopIn, 0.5*DtopOut, phi1, phi2),
                                   x,y,z, phi,theta,psi);
    GeoObjects.push_back(o);
}
*/

void AGeo_SI::coneSegment(QString name, double DtopOut, double DtopIn, double DbotOut, double DbotIn, double h, double phi1, double phi2, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * o = new AGeoObject(name, container, iMat, new AGeoConeSeg(0.5*h, 0.5*DbotIn, 0.5*DbotOut, 0.5*DtopIn, 0.5*DtopOut, phi1, phi2), pos, ori);

    GeoObjects.push_back(o);
}

bool AGeo_SI::getSectionsPoly(const QVariantList & sections, std::vector<std::array<double,3>> & vecSections)
{
    if (sections.size() < 2)
    {
        abort("There should be at least 2 sections for pCone and pGon");
        return false;
    }

    for (int iVar = 0; iVar < sections.size(); iVar++)
    {
        QVariantList el = sections[iVar].toList();
        if (el.size() != 3)
        {
            abort("Each section of pCone and pGon should have 3 elements: z,innerDiameter and outerDiameter");
            return false;
        }
        bool ok1, ok2, ok3;
        double z    = el[0].toDouble(&ok1);
        double din  = el[1].toDouble(&ok2);
        double dout = el[2].toDouble(&ok3);
        if (!ok1 || !ok2 || !ok3)
        {
            abort("Error in convertion to double for one of the sections");
            return false;
        }
        if (din >= dout)
        {
            abort("Inner diameter should be smaller than outer diamter!");
            return false;
        }
        vecSections.push_back({z, din, dout});
    }

    double lastZ = vecSections[0][0];
    for (size_t i = 1; i < vecSections.size(); i++)
    {
        if (vecSections[i][0] < lastZ)
        {
            abort("Section z coordinates are not in increasing order");
            return false;
        }
        lastZ = vecSections[i][0];
    }
    return true;
}

/*
void AGeo_SI::pCone(QString name, QVariantList sections, double Phi, double dPhi, int iMat, QString container, double x, double y, double z, double phi, double theta, double psi)
{
    AGeoPcon * p = new AGeoPcon();
    p->phi  = Phi;
    p->dphi = dPhi;
    p->Sections.clear();

    std::vector<std::array<double,3>> vecSections;
    bool ok = getSectionsPoly(sections, vecSections);
    if (!ok) return;

    for (const auto & s : vecSections)
        p->Sections.push_back( APolyCGsection(s[0], 0.5*s[1], 0.5*s[2]) );   //z rmin rmax

    AGeoObject * o = new AGeoObject(name, container, iMat, p,
                                   x,y,z, phi,theta,psi);
    GeoObjects.push_back(o);
}
*/

void AGeo_SI::pCone(QString name, QVariantList sections, double Phi, double dPhi, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoPcon * p = new AGeoPcon();
    p->phi  = Phi;
    p->dphi = dPhi;
    p->Sections.clear();

    std::vector<std::array<double,3>> vecSections;
    ok = getSectionsPoly(sections, vecSections);
    if (!ok) return;

    for (const auto & s : vecSections)
        p->Sections.push_back( APolyCGsection(s[0], 0.5*s[1], 0.5*s[2]) );   //z rmin rmax

    AGeoObject * o = new AGeoObject(name, container, iMat, p, pos, ori);

    GeoObjects.push_back(o);
}

/*
void AGeo_SI::sphere(QString name, double Dout, double Din, int iMat, QString container, double x, double y, double z, double phi, double theta, double psi)
{
    AGeoObject* o = new AGeoObject(name, container, iMat,
                                   new AGeoSphere(0.5*Dout, 0.5*Din),
                                   x,y,z, phi,theta,psi);
    GeoObjects.push_back(o);
}
*/

void AGeo_SI::sphere(QString name, double Dout, double Din, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * o = new AGeoObject(name, container, iMat, new AGeoSphere(0.5*Dout, 0.5*Din), pos, ori);

    GeoObjects.push_back(o);
}

/*
void AGeo_SI::sphereSector(QString name, double Dout, double Din, double Theta1, double Theta2, double Phi1, double Phi2, int iMat, QString container, double x, double y, double z, double phi, double theta, double psi)
{
    AGeoObject * o = new AGeoObject(name, container, iMat,
                                   new AGeoSphere(0.5*Dout, 0.5*Din, Theta1, Theta2, Phi1, Phi2),
                                   x,y,z, phi,theta,psi);
    GeoObjects.push_back(o);
}
*/

void AGeo_SI::sphereSector(QString name, double Dout, double Din, double theta1, double theta2, double phi1, double phi2, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * o = new AGeoObject(name, container, iMat, new AGeoSphere(0.5*Dout, 0.5*Din, theta1, theta2, phi1, phi2), pos, ori);

    GeoObjects.push_back(o);
}

/*
void AGeo_SI::torus(QString name, double D, double Dout, double Din, double Phi, double dPhi, int iMat, QString container, double x, double y, double z, double phi, double theta, double psi)
{
    AGeoObject * o = new AGeoObject(name, container, iMat,
                                   new AGeoTorus(0.5*D, 0.5*Din, 0.5*Dout, Phi, dPhi),
                                   x,y,z, phi,theta,psi);
    GeoObjects.push_back(o);
}
*/

void AGeo_SI::torus(QString name, double D, double Dout, double Din, double Phi, double dPhi, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * o = new AGeoObject(name, container, iMat, new AGeoTorus(0.5*D, 0.5*Din, 0.5*Dout, Phi, dPhi), pos, ori);

    GeoObjects.push_back(o);
}

/*
void AGeo_SI::paraboloid(QString name, double Dbot, double Dup, double h, int iMat, QString container, double x, double y, double z, double phi, double theta, double psi)
{
    AGeoObject * o = new AGeoObject(name, container, iMat,
                                   new AGeoParaboloid(0.5*Dbot, 0.5*Dup, 0.5*h),
                                   x,y,z, phi,theta,psi);
    GeoObjects.push_back(o);
}
*/

void AGeo_SI::paraboloid(QString name, double Dbot, double Dup, double h, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * o = new AGeoObject(name, container, iMat, new AGeoParaboloid(0.5*Dbot, 0.5*Dup, 0.5*h), pos, ori);

    GeoObjects.push_back(o);
}

/*
void AGeo_SI::composite(QString name, QString compositionString, int iMat, QString container, double x, double y, double z, double phi, double theta, double psi)
{
    AGeoObject * o = new AGeoObject(name, container, iMat,
                                    new AGeoBox(),
                                    x,y,z, phi,theta,psi);

    QString s = compositionString.simplified();
    s.remove("(");
    s.remove(")");
    s.remove("+");
    s.remove("*");
    s.remove("-");
    QStringList members = s.split(' ', Qt::SkipEmptyParts);

    //create an empty composite object
    AGeometryHub::getInstance().convertObjToComposite(o);
    o->clearCompositeMembers();

    //attempt to add logicals
    for (int iMem = 0; iMem < members.size(); iMem++)
    {
        int index = -1;
        for (int iObj = 0; iObj < (int)GeoObjects.size(); iObj++)
        {
            if (members[iMem] == GeoObjects[iObj]->Name)
            {
                index = iObj;
                break;
            }
        }
        if (index == -1)
        {
            delete o;
            abort("Error in composite object generation: logical volume "+members[iMem]+" not found!");
            return;
        }
        //found logical, transferring it to logicals container of the compsoite
        o->getContainerWithLogical()->addObjectLast(GeoObjects[index]);
        GeoObjects.erase(GeoObjects.begin() + index);
    }
    o->refreshShapeCompositeMembers();

    bool ok = o->readShapeFromString( QString("TGeoCompositeShape( %0 )").arg(compositionString) );
    if (!ok)
    {
        delete o;
        abort(name + ": failed to create composite shape");
        return;
    }
    GeoObjects.push_back(o);
}
*/

void AGeo_SI::composite(QString name, QString compositionString, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * o = new AGeoObject(name, container, iMat, new AGeoBox(), pos, ori);

    QString s = compositionString.simplified();
    s.remove("(");
    s.remove(")");
    s.remove("+");
    s.remove("*");
    s.remove("-");
    QStringList members = s.split(' ', Qt::SkipEmptyParts);

    //create an empty composite object
    AGeometryHub::getInstance().convertObjToComposite(o);
    o->clearCompositeMembers();

    //attempt to add logicals
    for (int iMem = 0; iMem < members.size(); iMem++)
    {
        int index = -1;
        for (int iObj = 0; iObj < (int)GeoObjects.size(); iObj++)
        {
            if (members[iMem] == GeoObjects[iObj]->Name)
            {
                index = iObj;
                break;
            }
        }
        if (index == -1)
        {
            delete o;
            abort("Error in composite object generation: logical volume "+members[iMem]+" not found!");
            return;
        }
        //found logical, transferring it to logicals container of the compsoite
        o->getContainerWithLogical()->addObjectLast(GeoObjects[index]);
        GeoObjects.erase(GeoObjects.begin() + index);
    }
    o->refreshShapeCompositeMembers();

    ok = o->readShapeFromString( QString("TGeoCompositeShape( %0 )").arg(compositionString) );
    if (!ok)
    {
        delete o;
        abort(name + ": failed to create composite shape");
        return;
    }

    GeoObjects.push_back(o);
}

#include "TGeoShape.h"
#include "TGeoTessellated.h"
void AGeo_SI::tesselated(QString name, QVariantList facetArray, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    const size_t numFacets = facetArray.size();
    std::vector<std::vector<double>> Facet;  // iVertex xyz

    TGeoTessellated * tess = new TGeoTessellated();

    for (size_t iFa = 0; iFa < numFacets; iFa++)
    {
        QVariantList el = facetArray[iFa].toList();
        const int numVert = el.size();
        if (numVert < 3 || numVert > 4)
        {
            delete tess;
            abort("tesselated: facetArray parameter should contain 3 or 4 vertices");
            return;
        }

        Facet.resize(numVert);
        for (int iVe = 0; iVe < numVert; iVe++)
        {
            QVariantList verVL = el[iVe].toList();
            if (verVL.size() != 3)
            {
                delete tess;
                abort("tesselated: each vertex should be defined using an array of [x y z]");
                return;
            }
            Facet[iVe].resize(3);
            for (int i = 0; i < 3; i++)
                Facet[iVe][i] = verVL[i].toDouble();
        }

        if (numVert == 3) tess->AddFacet( {Facet[0][0], Facet[0][1], Facet[0][2]},
                                          {Facet[1][0], Facet[1][1], Facet[1][2]},
                                          {Facet[2][0], Facet[2][1], Facet[2][2]} );
        else              tess->AddFacet( {Facet[0][0], Facet[0][1], Facet[0][2]},
                                          {Facet[1][0], Facet[1][1], Facet[1][2]},
                                          {Facet[2][0], Facet[2][1], Facet[2][2]},
                                          {Facet[3][0], Facet[3][1], Facet[3][2]} );

        bool ok = tess->FacetCheck(tess->GetNfacets()-1);
        if (!ok)
        {
            delete tess;
            abort( QString("tesselated: invalid facet #%0").arg(iFa) );
            return;
        }
    }

    ok = tess->CheckClosure();
    qDebug() << "Check tess closure in SI, ok? -->" << ok;
    if (!ok)
    {
        delete tess;
        abort( "tesselated: failed to close tessellated shape");
        return;
    }
    tess->CloseShape();

    AGeoTesselated * shape = new AGeoTesselated();
    shape->readDataFromShape(static_cast<TGeoTessellated*>(tess));
    delete tess;

    AGeoObject * o = new AGeoObject(name, container, iMat, shape, pos, ori);

    GeoObjects.push_back(o);
}

void AGeo_SI::tesselated(QString name, QVariantList vertexArray, QVariantList facetArray, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoTesselated * shape = new AGeoTesselated();

    const size_t numVertex = vertexArray.size();
    shape->Vertices.resize(numVertex);
    for (size_t iVe = 0; iVe < numVertex; iVe++)
    {
        QVariantList el = vertexArray[iVe].toList();
        const int num = el.size();
        if (num != 3)
        {
            delete shape;
            abort("tesselated: each vertex should be defined using an array of [x y z]");
            return;
        }
        for (int i = 0; i < 3; i++)
        {
            shape->Vertices[iVe].resize(3);
            for (int i = 0; i < 3; i++)
                shape->Vertices[iVe][i] = el[i].toDouble();
        }
    }

    const size_t numFacets = facetArray.size();
    shape->Faces.resize(numFacets);
    for (size_t iFa = 0; iFa < numFacets; iFa++)
    {
        QVariantList el = facetArray[iFa].toList();
        const int num = el.size();
        if (num < 3 || num > 4)
        {
            delete shape;
            abort("tesselated: facetArray parameter should contain 3 or 4 vertex indices (integer values)");
            return;
        }

        shape->Faces[iFa].resize(num);
        for (int i = 0; i < num; i++)
            shape->Faces[iFa][i] = el[i].toInt();
    }

    TGeoShape * geoShape = shape->createGeoShape("dummy");
    QString err = shape->ErrorWhileCreatingShape;
    if (!err.isEmpty())
    {
        delete geoShape;
        delete shape;
        abort("tesselated -->" + err);
        return;
    }

    shape->readDataFromShape(static_cast<TGeoTessellated*>(geoShape));
    delete geoShape;

    AGeoObject * o = new AGeoObject(name, container, iMat, shape, pos, ori);

    GeoObjects.push_back(o);
}

/*
void AGeo_SI::arb8(QString name, QVariantList NodesXY, double h, int iMat, QString container, double x, double y, double z, double phi, double theta, double psi)
{
    if (NodesXY.size() != 8)
    {
        abort("arb8 NodesXY array: should be an array of 8 elements of [x, y] arrays");
        return;
    }

    std::array<std::pair<double, double>, 8> nodes;
    bool ok1, ok2;
    for (int i = 0; i < 8; i++)
    {
        QVariantList el = NodesXY[i].toList();
        if (el.size() != 2)
        {
            abort("arb8 NodesXY array: should be an array of 8 elements of [x, y] arrays");
            return;
        }
        double x = el[0].toDouble(&ok1);
        double y = el[1].toDouble(&ok2);
        if (!ok1 || !ok2)
        {
            abort("arb8 NodesXY array: should be an array of 8 elements of [x, y] arrays");
            return;
        }
        nodes[i] = {x,y};
    }

    if (!AGeoArb8::checkPointsForArb8(nodes))
    {
        abort("Arb8 nodes should be defined clockwise for both planes");
        return;
    }

    AGeoObject* o = new AGeoObject(name, container, iMat,
                                   new AGeoArb8(0.5*h, nodes),
                                   x,y,z, phi,theta,psi);
    GeoObjects.push_back(o);
}
*/

void AGeo_SI::arb8(QString name, QVariantList NodesXY, double h, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    if (NodesXY.size() != 8)
    {
        abort("arb8 NodesXY array: should be an array of 8 elements of [x, y] arrays");
        return;
    }

    std::array<std::pair<double, double>, 8> nodes;
    bool ok1, ok2;
    for (int i = 0; i < 8; i++)
    {
        QVariantList el = NodesXY[i].toList();
        if (el.size() != 2)
        {
            abort("arb8 NodesXY array: should be an array of 8 elements of [x, y] arrays");
            return;
        }
        double x = el[0].toDouble(&ok1);
        double y = el[1].toDouble(&ok2);
        if (!ok1 || !ok2)
        {
            abort("arb8 NodesXY array: should be an array of 8 elements of [x, y] arrays");
            return;
        }
        nodes[i] = {x,y};
    }

    if (!AGeoArb8::checkPointsForArb8(nodes))
    {
        abort("Arb8 nodes should be defined clockwise for both planes");
        return;
    }

    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * o = new AGeoObject(name, container, iMat, new AGeoArb8(0.5*h, nodes), pos, ori);

    GeoObjects.push_back(o);
}

void AGeo_SI::toScaled(QString objectName, double xFactor, double yFactor, double zFactor)
{
    AGeoObject * obj = findObject(objectName);
    if (!obj) return;

    if (obj->Shape->getShapeType() == "TGeoCompositeShape")
    {
        abort("Cannot scale a composite shape!");
        return;
    }

    AGeoScaledShape * scs = dynamic_cast<AGeoScaledShape*>(obj->Shape);
    if (scs)
    {
        scs->scaleX = xFactor;
        scs->scaleY = yFactor;
        scs->scaleZ = zFactor;
    }
    else
    {
        scs = new AGeoScaledShape();
        scs->scaleX = xFactor;
        scs->scaleY = yFactor;
        scs->scaleZ = zFactor;

        scs->BaseShape = obj->Shape;
        obj->Shape = scs;
    }
}

void AGeo_SI::monitor(QString name, int shape, double size1, double size2, QString container, QVariantList position, QVariantList orientation, bool SensitiveTop, bool SensitiveBottom, bool StopsTraking)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * o = new AGeoObject(name, container, 0, nullptr, pos, ori);

    ATypeMonitorObject* mto = new ATypeMonitorObject();
    delete o->Type; o->Type = mto;

    AMonitorConfig & mc = mto->config;
    mc.shape = shape;
    mc.size1 = 0.5 * size1;
    mc.size2 = 0.5 * size2;
    mc.bUpper = SensitiveTop;
    mc.bLower = SensitiveBottom;
    mc.bStopTracking = StopsTraking;

    //o->updateMonitorShape();
    o->color = 1;

    GeoObjects.push_back(o);
}

void AGeo_SI::configurePhotonMonitor(QString monitorName, QVariantList position, QVariantList time, QVariantList angle, QVariantList wave)
{
    AGeoObject * o = findObject(monitorName);
    if (!o) return;

    if (!o->Type || !o->Type->isMonitor())
    {
        abort(monitorName + " is not a monitor!");
        return;
    }

    ATypeMonitorObject * m = static_cast<ATypeMonitorObject*>(o->Type);
    AMonitorConfig & mc = m->config;

    mc.PhotonOrParticle = 0;

    if (!position.isEmpty())
    {
        if (position.size() == 2)
        {
            mc.xbins = position.at(0).toInt();
            mc.ybins = position.at(1).toInt();
        }
        else
        {
            abort("Monitor config: Position argument should be either an empty array for default settings or an array of two integers (binsx and binsy)");
            return;
        }
    }

    if (!time.isEmpty())
    {
        if (time.size() == 3)
        {
            mc.timeBins = time.at(0).toInt();
            mc.timeFrom = time.at(1).toDouble();
            mc.timeTo   = time.at(2).toDouble();
        }
        else
        {
            abort("Monitor config: Time argument should be either an empty array for default settings or an array of [bins, from, to]");
            return;
        }
    }

    if (!angle.isEmpty())
    {
        if (angle.size() == 3)
        {
            mc.angleBins = angle.at(0).toInt();
            mc.angleFrom = angle.at(1).toDouble();
            mc.angleTo   = angle.at(2).toDouble();
        }
        else
        {
            abort("Monitor config: Angle argument should be either an empty array for default settings or an array of [bins, degreesFrom, degreesTo]");
            return;
        }
    }

    if (!wave.isEmpty())
    {
        if (wave.size() == 3)
        {
            mc.waveBins = wave.at(0).toInt();
            mc.waveFrom = wave.at(1).toDouble();
            mc.waveTo   = wave.at(2).toDouble();
        }
        else
        {
            abort("Monitor config: Wave argument should be either an empty array for default settings or an array of [bins, from, to]");
            return;
        }
    }
}

void AGeo_SI::configureParticleMonitor(QString monitorName, QString particle, int both_Primary_Secondary, int both_Direct_Indirect,
                                       QVariantList position, QVariantList time, QVariantList angle, QVariantList energy)
{
    AGeoObject * o = findObject(monitorName);
    if (!o) return;

    if (!o->Type || !o->Type->isMonitor())
    {
        abort(monitorName + " is not a monitor object!");
        return;
    }

    ATypeMonitorObject * m = static_cast<ATypeMonitorObject*>(o->Type);
    AMonitorConfig & mc = m->config;

    mc.PhotonOrParticle = 1;
    mc.Particle = particle;

    switch (both_Primary_Secondary)
    {
    case 0: mc.bPrimary = true;  mc.bSecondary = true;  break;
    case 1: mc.bPrimary = true;  mc.bSecondary = false; break;
    case 2: mc.bPrimary = false; mc.bSecondary = true;  break;
    default: abort("Both_Primary_Secondary: 0 - sensitive to both, 1 - sensetive only to primary, 2 - sensitive only to secondary"); return;
    }
    switch (both_Direct_Indirect)
    {
    case 0: mc.bDirect = true;  mc.bIndirect = true;  break;
    case 1: mc.bDirect = true;  mc.bIndirect = false; break;
    case 2: mc.bDirect = false; mc.bIndirect = true;  break;
    default: abort("Both_Direct_Indirect: 0 - sensitive to both, 1 - sensitive only to direct, 2 - sensitive only to indirect"); return;
    }

    if (!position.isEmpty())
    {
        if (position.size() == 2)
        {
            mc.xbins = position.at(0).toInt();
            mc.ybins = position.at(1).toInt();
        }
        else
        {
            abort("Monitor config: Position argument should be either an empty array for default settings or an array of two integers (binsx and binsy)");
            return;
        }
    }

    if (!time.isEmpty())
    {
        if (time.size() == 4)
        {
            mc.timeBins  = time.at(0).toInt();
            mc.timeFrom  = time.at(1).toDouble();
            mc.timeTo    = time.at(2).toDouble();
            mc.timeUnits = time.at(3).toString();

            if (mc.timeUnits != "ns" && mc.timeUnits != "us" && mc.timeUnits != "ms" && mc.timeUnits != "s")
            {
                abort("Monitor config: Valid options for time units are: ns, us, ms, s");
                return;
            }
        }
        else
        {
            abort("Monitor config: Time argument should be either an empty array for default settings or an array of [bins, from, to, units]"
                  "Options for time units: ns, us, ms, s");
            return;
        }
    }

    if (!angle.isEmpty())
    {
        if (angle.size() == 3)
        {
            mc.angleBins = angle.at(0).toInt();
            mc.angleFrom = angle.at(1).toDouble();
            mc.angleTo   = angle.at(2).toDouble();
        }
        else
        {
            abort("Monitor config: Angle argument should be either an empty array for default settings or an array of [bins, degreesFrom, degreesTo]");
            return;
        }
    }

    if (!energy.isEmpty())
    {
        if (energy.size() == 4 && energy.at(3).toInt() >= 0 && energy.at(3).toInt() < 4)
        {
            mc.energyBins  = energy.at(0).toInt();
            mc.energyFrom  = energy.at(1).toDouble();
            mc.energyTo    = energy.at(2).toDouble();
            mc.energyUnits = energy.at(3).toString();

            if (mc.energyUnits != "meV" && mc.energyUnits != "eV" && mc.energyUnits != "keV" && mc.energyUnits != "MeV")
            {
                abort("Monitor config: Valid options for energy units are: meV, eV, keV, MeV");
                return;
            }
        }
        else
        {
            abort("Monitor config: Energy argument should be either an empty array for default settings or an array of [bins, from, to, units]\n"
                  "Options for energy units: meV, eV, keV, MeV");
            return;
        }
    }
}

/*
void AGeo_SI::customTGeo(QString name, QString GenerationString, int iMat, QString container, double x, double y, double z, double phi, double theta, double psi)
{
    AGeoObject* o = new AGeoObject(name, container, iMat,
                                   0,
                                   x,y,z, phi,theta,psi);

    if (GenerationString.simplified().startsWith("TGeoCompositeShape"))
    {
        //qDebug() << "It is a composite!";
        QString s = GenerationString.simplified();
        s.remove("TGeoCompositeShape");
        s.remove("(");
        s.remove(")");
        s.remove("+");
        s.remove("*");
        s.remove("-");
        QStringList members = s.split(" ", Qt::SkipEmptyParts);
        //qDebug() << "Requested logicals:"<<members;

        //create an empty composite object
        AGeometryHub::getInstance().convertObjToComposite(o);
        o->clearCompositeMembers();

        //attempt to add logicals
        for (int iMem=0; iMem<members.size(); iMem++)
        {
            int index = -1;
            for (size_t iObj = 0; iObj < GeoObjects.size(); iObj++)
            {
                if (members[iMem] == GeoObjects[iObj]->Name)
                {
                    index = iObj;
                    break;
                }
            }
            if (index == -1)
            {
                delete o;
                clearGeoObjects();
                abort("Error in composite object generation: logical volume "+members[iMem]+" not found!");
                return;
            }
            //found logical, transferring it to logicals container of the compsoite
            o->getContainerWithLogical()->addObjectLast(GeoObjects[index]);
            GeoObjects.erase(GeoObjects.begin() + index);
        }
        o->refreshShapeCompositeMembers();
    }

    bool ok = o->readShapeFromString(GenerationString);
    if (!ok)
    {
        delete o;
        clearGeoObjects();
        abort(name+": failed to create shape using generation string: "+GenerationString);
        return;
    }
    GeoObjects.push_back(o);
}
*/

void AGeo_SI::customTGeo(QString name, QString generationString, int iMat, QString container, QVariantList position, QVariantList orientation)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject* o = new AGeoObject(name, container, iMat, nullptr, pos, ori);

    if (generationString.simplified().startsWith("TGeoCompositeShape"))
    {
        //qDebug() << "It is a composite!";
        QString s = generationString.simplified();
        s.remove("TGeoCompositeShape");
        s.remove("(");
        s.remove(")");
        s.remove("+");
        s.remove("*");
        s.remove("-");
        QStringList members = s.split(" ", Qt::SkipEmptyParts);
        //qDebug() << "Requested logicals:"<<members;

        //create an empty composite object
        AGeometryHub::getInstance().convertObjToComposite(o);
        o->clearCompositeMembers();

        //attempt to add logicals
        for (int iMem=0; iMem<members.size(); iMem++)
        {
            int index = -1;
            for (size_t iObj = 0; iObj < GeoObjects.size(); iObj++)
            {
                if (members[iMem] == GeoObjects[iObj]->Name)
                {
                    index = iObj;
                    break;
                }
            }
            if (index == -1)
            {
                delete o;
                clearGeoObjects();
                abort("Error in composite object generation: logical volume "+members[iMem]+" not found!");
                return;
            }
            //found logical, transferring it to logicals container of the compsoite
            o->getContainerWithLogical()->addObjectLast(GeoObjects[index]);
            GeoObjects.erase(GeoObjects.begin() + index);
        }
        o->refreshShapeCompositeMembers();
    }

    ok = o->readShapeFromString(generationString);
    if (!ok)
    {
        delete o;
        clearGeoObjects();
        abort(name+": failed to create shape using generation string: " + generationString);
        return;
    }
    GeoObjects.push_back(o);
}

/*
void AGeo_SI::stack(QString name, QString container, double x, double y, double z, double phi, double theta, double psi)
{
    AGeoObject * o = new AGeoObject(name, container, 0, nullptr, x,y,z, phi,theta,psi);
    delete o->Type;
    o->Type = new ATypeStackContainerObject();
    GeoObjects.push_back(o);
}
*/

void AGeo_SI::stack(QString name, QString container, QVariantList position, QVariantList orientation)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * o = new AGeoObject(name, container, 0, new AGeoBox(), pos[0],pos[1],pos[2], ori[0],ori[1],ori[2]);
    delete o->Type; o->Type = new ATypeStackContainerObject();
    GeoObjects.push_back(o);
}

void AGeo_SI::setStackReference(QString stackName, QString stackReferenceObjectName)
{
    AGeoObject * stackObj = findObject(stackName);
    if (!stackObj) return;

    if (!stackObj->Type || !stackObj->Type->isStack())
    {
        abort("Stack with name " + stackName + " not found!");
        return;
    }

    for (AGeoObject * obj : stackObj->HostedObjects)
    {
        if (obj->Name == stackReferenceObjectName)
        {
            ATypeStackContainerObject * sc = static_cast<ATypeStackContainerObject*>(stackObj->Type);
            sc->ReferenceVolume = stackReferenceObjectName;
            return;
        }
    }

    // stackReferenceObject not found --> looking through objects in GeoObjects
    for (AGeoObject * obj : GeoObjects)
    {
        if (obj->Name == stackReferenceObjectName)
        {
            if (obj->tmpContName != stackName)
            {
                abort(stackReferenceObjectName + " is not included in the stack " + stackName);
                return;
            }
            static_cast<ATypeStackContainerObject*>(stackObj->Type)->ReferenceVolume = stackReferenceObjectName;
            return;
        }
    }

    abort("Stack element with name " + stackReferenceObjectName + " not found!");
}

void AGeo_SI::array(QString name, QVariantList numXYZ, QVariantList stepXYZ, QString container, QVariantList position, QVariantList orientation, bool centerSymmetric, int startIndex)
{
    std::array<double,3> pos, ori, num, step;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    if (numXYZ.size() != 3)
    {
        abort("numXYZ should be an array of number of elements along x, y and z directions");
        return;
    }
    if (stepXYZ.size() != 3)
    {
        abort("stepXYZ should be an array of array step along x, y and z directions");
        return;
    }
    for (size_t i = 0; i < 3; i++)
    {
        num[i] = numXYZ[i].toInt();
        step[i] = stepXYZ[i].toDouble();
    }

    AGeoObject * o = new AGeoObject(name, container, 0, 0, pos[0],pos[1],pos[2], ori[0],ori[1],ori[2]);
    delete o->Shape; o->Shape = new AGeoBox;
    delete o->Type;
    ATypeArrayObject * arType = new ATypeArrayObject(num[0], num[1], num[2], step[0], step[1], step[2], startIndex);
    arType->bCenterSymmetric = centerSymmetric;
    o->Type = arType;
    GeoObjects.push_back(o);
}

void AGeo_SI::circArray(QString name, int num, double angularStep, double radius, QString container, QVariantList position, QVariantList orientation, int startIndex)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * o = new AGeoObject(name, container, 0, 0, pos[0],pos[1],pos[2], ori[0],ori[1],ori[2]);
    delete o->Shape; o->Shape = new AGeoBox;
    delete o->Type;
    o->Type = new ATypeCircularArrayObject(num, angularStep, radius, startIndex);
    GeoObjects.push_back(o);
}

void AGeo_SI::hexArray(QString name, int numRings, double pitch, QString container, QVariantList position, QVariantList orientation, int startIndex)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * o = new AGeoObject(name, container, 0, 0, pos[0],pos[1],pos[2], ori[0],ori[1],ori[2]);
    delete o->Shape; o->Shape = new AGeoBox;
    delete o->Type;
    ATypeHexagonalArrayObject * ar = new ATypeHexagonalArrayObject();
    ar->reconfigure(pitch, ATypeHexagonalArrayObject::Hexagonal, numRings, 1, 1, false, false);
    ar->startIndex = startIndex;
    o->Type = ar;
    GeoObjects.push_back(o);
}

void AGeo_SI::hexArray_rectangular(QString name, int numX, int numY, double pitch, bool skipEvenFirst, bool skipOddLast, QString container, QVariantList position, QVariantList orientation, int startIndex)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * o = new AGeoObject(name, container, 0, 0, pos[0],pos[1],pos[2], ori[0],ori[1],ori[2]);
    delete o->Shape; o->Shape = new AGeoBox;
    delete o->Type;
    ATypeHexagonalArrayObject * ar = new ATypeHexagonalArrayObject();
    ar->reconfigure(pitch, ATypeHexagonalArrayObject::XY, 1, numX, numY, skipEvenFirst, skipOddLast);
    ar->startIndex = startIndex;
    o->Type = ar;
    GeoObjects.push_back(o);
}

void AGeo_SI::prototype(QString name)
{
    AGeoObject * proto = new AGeoObject(name);
    delete proto->Type; proto->Type = new ATypePrototypeObject();
    proto->tmpContName = ProrotypeContainerName;
    GeoObjects.push_back(proto);
}

void AGeo_SI::instance(QString name, QString prototype, QString container, QVariantList position, QVariantList orientation)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * instance = new AGeoObject(name);
    delete instance->Type; instance->Type = new ATypeInstanceObject(prototype);
    instance->tmpContName = container;
    instance->Position[0] = pos[0];
    instance->Position[1] = pos[1];
    instance->Position[2] = pos[2];
    instance->Orientation[0] = ori[0];
    instance->Orientation[1] = ori[1];
    instance->Orientation[2] = ori[2];
    GeoObjects.push_back(instance);
}

void AGeo_SI::group(QString name, QString container, QVariantList position, QVariantList orientation)
{
    std::array<double,3> pos, ori;
    bool ok = checkPosOri(position, orientation, pos, ori);
    if (!ok) return;

    AGeoObject * group = new AGeoObject(name);
    delete group->Type; group->Type = new ATypeGroupObject();
    group->tmpContName = container;
    for (int i = 0; i < 3; i++)
    {
        group->Position[i]    = pos[i];
        group->Orientation[i] = ori[i];
    }
    GeoObjects.push_back(group);
}

void AGeo_SI::setLineProperties(QString objectName, int color, int width, int style)
{
    AGeoObject * obj = findObject(objectName);
    if (!obj) return;

    obj->color = color;
    obj->width = width;
    obj->style = style;
}

void AGeo_SI::clearWorld()
{
    AScriptHub & sh = AScriptHub::getInstance();

    if (sh.abortIfJsonNotApplied(Lang)) return;

    clearGeoObjects();

    GeoHub.clearWorld();

    sh.markHubsModified();
}

void AGeo_SI::clearHosted(QString objectName)
{
    AGeoObject * obj = findObject(objectName);
    if (!obj) return;
    obj->clearContent();
}

void AGeo_SI::removeWithHosted(QString objectName)
{
    AGeoObject * obj = findObject(objectName);
    if (!obj) return;
    obj->recursiveSuicide();
}

#include "ageoconsts.h"
double AGeo_SI::getGeoConstValue(QString name)
{
    if (AScriptHub::getInstance().abortIfJsonNotApplied(Lang)) return 0;

    AGeoConsts & GC = AGeoConsts::getInstance();
    int index = GC.getIndexByName(name);

    if (index == -1)
    {
        abort("GeoConst with name " + name + " not found!");
        return 0;
    }

    return GC.getValue(index);
}

void AGeo_SI::setGeoConstValue(QString name, double value)
{
    if (AScriptHub::getInstance().abortIfJsonNotApplied(Lang)) return;

    AGeoConsts & GC = AGeoConsts::getInstance();
    int index = GC.getIndexByName(name);

    if (index == -1)
    {
        abort("GeoConst with name " + name + " not found!");
        return;
    }

    GC.setNewValue(index, value);

    AScriptHub::getInstance().markHubsModified(); // GC.updateInConfigJson(); it was a crutch before the new json-hubs system implemented
}

AGeoObject * AGeo_SI::findObject(const QString & Object, bool forModification)
{
    AGeoObject * obj = nullptr;

    // First search objects created during the current script.
    for (AGeoObject * o : GeoObjects)
    {
        if (o->Name == Object)
        {
            obj = o;
            break;
        }
    }

    // Temporary objects are not yet part of the configuration hubs.
    if (obj) return obj;

    // Search the geometry hub.
    obj = GeoHub.World->findObjectByName(Object);

    if (!obj)
    {
        abort("Cannot find object " + Object);
        return nullptr;
    }

    AScriptHub & sh = AScriptHub::getInstance();

    // Access to hubs is forbidden while JSON changes are pending.
    if (sh.abortIfJsonNotApplied(Lang)) return nullptr;

    // Register a potential modification only for setters.
    if (forModification) sh.markHubsModified();

    return obj;
}

AGeoObject * AGeo_SI::findObjectForRole(const QString & Object)
{
    AGeoObject * obj = findObject(Object);
    if (!obj) return nullptr;

    if (obj->Type->isGroup())
    {
        abort("Special roles cannot be assigned to a group: " + Object);
        return nullptr;
    }
    return obj;
}

void AGeo_SI::setLightSensor(QString objectName, int iModel)
{
    if (AScriptHub::getInstance().abortIfJsonNotApplied(Lang)) return;
    if (iModel == -1) iModel = 0; // legacy sentinel
    if (!ASensorHub::getConstInstance().model(iModel))
    {
        abort("Invalid sensor model index");
        return;
    }
    AGeoObject * obj = findObjectForRole(objectName);
    if (!obj) return;
    delete obj->Role; obj->Role = new AGeoSensor(iModel);
}

void setLightSensorRecursive(AGeoObject * obj, const QString & objectNameStartsWith, int iModel)
{
    if (obj)
    {
        if (obj->Name.startsWith(objectNameStartsWith, Qt::CaseSensitive) && !obj->Type->isGroup())
        {
            delete obj->Role; obj->Role = new AGeoSensor(iModel);
        }

        for (AGeoObject * hobj : obj->HostedObjects)
            setLightSensorRecursive(hobj, objectNameStartsWith, iModel);
    }
}

void AGeo_SI::setLightSensorByName(QString objectNameStartsWith, int iModel)
{
    if (AScriptHub::getInstance().abortIfJsonNotApplied(Lang)) return;

    if (iModel == -1) iModel = 0; // legacy sentinel
    if (!ASensorHub::getConstInstance().model(iModel))
    {
        abort("Invalid sensor model index");
        return;
    }
    for (AGeoObject * obj : GeoObjects)
        if (obj->Name.startsWith(objectNameStartsWith) && !obj->Type->isGroup())
        {
            delete obj->Role; obj->Role = new AGeoSensor(iModel);
        }

    // assuming there will be some
    setLightSensorRecursive(AGeometryHub::getInstance().World, objectNameStartsWith, iModel);
    AScriptHub::getInstance().markHubsModified();
}

void AGeo_SI::setCalorimeter(QString objectName, QVariantList bins, QVariantList origin, QVariantList step)
{
    AGeoObject * obj = findObjectForRole(objectName);
    if (!obj) return;

    if (bins.size() != 3 || origin.size() != 3 || step.size() != 3)
    {
        abort("setCalorimeter parameters should be XYZ arrays (bins, origin and step)");
        return;
    }

    std::array<double, 3> aOrigin, aStep;
    std::array<int, 3>    aBins;
    bool ok1, ok2, ok3;
    for (int i = 0; i < 3; i++)
    {
        aBins[i]   = bins[i]  .toInt(&ok1);
        aOrigin[i] = origin[i].toDouble(&ok2);
        aStep[i]   = step[i]  .toDouble(&ok3);
        if (!ok1 || !ok2 || !ok3)
        {
            abort("Error during convertion to numerics for parameters of the setCalorimeterer method");
            return;
        }
    }

    delete obj->Role; obj->Role = new AGeoCalorimeter(aOrigin, aStep, aBins);
}

void AGeo_SI::setScintillator(QString objectName)
{
    AGeoObject * obj = findObjectForRole(objectName);
    if (!obj) return;
    delete obj->Role; obj->Role = new AGeoScint();
}

void setScintRecursive(AGeoObject * obj, const QString & objectNameStartsWith)
{
    if (obj)
    {
        if (obj->Name.startsWith(objectNameStartsWith, Qt::CaseSensitive) && !obj->Type->isGroup())
        {
            delete obj->Role; obj->Role = new AGeoScint();
        }

        for (AGeoObject * hobj : obj->HostedObjects)
            setScintRecursive(hobj, objectNameStartsWith);
    }
}

void AGeo_SI::setScintillatorByName(QString objectNameStartsWith)
{
    if (AScriptHub::getInstance().abortIfJsonNotApplied(Lang)) return;

    for (AGeoObject * obj : GeoObjects)
        if (obj->Name.startsWith(objectNameStartsWith) && !obj->Type->isGroup())
        {
            delete obj->Role; obj->Role = new AGeoScint();
        }

    // assuming there will be some
    setScintRecursive(AGeometryHub::getInstance().World, objectNameStartsWith);
    AScriptHub::getInstance().markHubsModified();
}

void AGeo_SI::setSecondaryScintillator(QString objectName)
{
    AGeoObject * obj = findObjectForRole(objectName);
    if (!obj) return;
    delete obj->Role; obj->Role = new AGeoSecScint();
}

#include "asensorhub.h"
int AGeo_SI::countLightSensors()
{
    if (!GeoObjects.empty())
    {
        abort("countLightSensors() method cannot be called: new objects were added by script and geo.updateGeometry() was not yet called");
        return 0;
    }
    if (AScriptHub::getInstance().abortIfJsonNotApplied(Lang)) return 0;

    return ASensorHub::getConstInstance().countSensors();
}

QVariantList AGeo_SI::getLightSensorPositions()
{
    QVariantList vl;

    if (!GeoObjects.empty())
    {
        abort("getLightSensorPositions() method cannot be called: new objects were added by script and geo.updateGeometry() was not yet called");
        return vl;
    }
    if (AScriptHub::getInstance().abortIfJsonNotApplied(Lang)) return vl;

    const ASensorHub & SensHub = ASensorHub::getConstInstance();

    int numSensors = countLightSensors();
    for (int iSens = 0; iSens < numSensors; iSens++)
    {
        QVariantList el;
        AVector3 pos = SensHub.getPositionFast(iSens);
        el << pos[0] << pos[1] << pos[2];
        vl.push_back(el);
    }
    return vl;
}

#include "aphotonfunctionalhub.h"
#include <QJsonObject>
#include <QStringList>

static QString makeFunctionalModel(const QString & name, const QVariantMap & settings,
                                   std::unique_ptr<APhotonFunctionalModel> & model)
{
    if (name == "Dummy") return "Photon functional model \"Dummy\" cannot be assigned.";
    QJsonObject js;
        js["Type"] = name;
        js["Settings"] = QJsonObject::fromVariantMap(settings);
    QString error = APhotonFunctionalModel::validateJson(js);
    if (!error.isEmpty()) return error;
    model.reset(APhotonFunctionalModel::factory(js));
    error = model->checkModel(false);
    if (!error.isEmpty()) return name + ": " + error;
    return "";
}

void AGeo_SI::setPhotonFunctional(QString objectName, QString modelName, QVariantMap settings)
{
    std::unique_ptr<APhotonFunctionalModel> model;
    const QString error = makeFunctionalModel(modelName, settings, model);
    if (!error.isEmpty()) return abort(QString("Cannot assign a photon functional to geometry object \"%1\". %2").arg(objectName, error));

    AGeoObject * obj = findObjectForRole(objectName);
    if (!obj) return;
    if (!obj->Type->isSingle() && !obj->Type->isComposite())
        return abort(QString("Geometry object \"%1\" cannot be a photon functional. A physical volume is required.").arg(objectName));

    delete obj->Role;
    obj->Role = new AGeoPhotonFunctional(*model);
}

QVariantMap AGeo_SI::getDefaultConfigObjectForPhotonFunctionalModel(QString modelName)
{
    if (modelName == "Dummy" || !APhotonFunctionalModel::getKnownModels().contains(modelName))
    {
        if (modelName == "Dummy") abort("Photon functional model \"Dummy\" cannot be assigned.");
        else if (modelName.isEmpty()) abort("Photon functional model type is not specified.");
        else abort(QString("Unknown photon functional model \"%1\".").arg(modelName));
        return {};
    }
    std::unique_ptr<APhotonFunctionalModel> model(APhotonFunctionalModel::factory(modelName));
    QJsonObject js;
    model->writeSettingsToJson(js);
    return js.toVariantMap();
}

bool AGeo_SI::checkRegistration()
{
    if (!GeoObjects.empty())
    {
        abort("New geometry objects have been created. Call geo.updateGeometry() before using photon functional indices.");
        return false;
    }
    return !AScriptHub::getInstance().abortIfJsonNotApplied(Lang);
}

// Called only after a search of the physical copies returned no indices.
QString AGeo_SI::indexLookupError(const QString & name, const QString & instance, EIndexRole role)
{
    const bool sensor = role == EIndexRole::Sensor;
    const QString target = sensor ? "light sensor" : "photon functional";
    const QString operation = QString("Cannot determine %1 indices").arg(target);
    AGeoObject * world = AGeometryHub::getConstInstance().World;
    AGeoObject * obj = world->findObjectByName(name);
    if (!obj) return operation + QString(". Geometry object \"%1\" does not exist.").arg(name);

    if (obj->templateName() != name)
        for (const AGeoObject * parent = obj->Container; parent; parent = parent->Container)
            if (parent->Type->isInstance())
                return operation + QString(". \"%1\" is an expanded Instance member. Use the original object name \"%2\" and Instance name \"%3\".")
                        .arg(name, obj->templateName(), parent->Name);

    const QString object = QString("Geometry object \"%1\"").arg(name);
    if (sensor && !obj->isSensor())
    {
        if (obj->getDefaultPhotonFunctionalModel()) return object + " is a photon functional, but a light sensor was requested.";
        return object + " is not a light sensor.";
    }
    if (!sensor && !obj->getDefaultPhotonFunctionalModel())
    {
        if (obj->isSensor()) return object + " is a light sensor, but a photon functional was requested.";
        return object + " is not a photon functional.";
    }

    const QString label = QString("%1 \"%2\"").arg(sensor ? "Light sensor" : "Photon functional", name);
    if (instance.isEmpty()) return label + " has no active physical copies.";

    const QString context = operation + QString(" for \"%1\". ").arg(name);
    const AGeoObject * section = world->findObjectByName(instance);
    if (!section) return context + QString("Instance \"%1\" does not exist.").arg(instance);
    if (!section->Type->isInstance()) return context + QString("Geometry object \"%1\" is not an Instance.").arg(instance);

    const auto * type = static_cast<const ATypeInstanceObject*>(section->Type);
    for (const AGeoObject * parent = obj->Container; parent; parent = parent->Container)
        if (parent->Type->isPrototype() && parent->Name == type->PrototypeName)
            return label + QString(" has no active physical copies in Instance \"%1\".").arg(instance);
    return label + QString(" does not belong to Instance \"%1\".").arg(instance);
}

QVariantList AGeo_SI::getPhotonFunctionalIndices(QString objectName, QString instanceName)
{
    QVariantList indices;
    if (!checkRegistration()) return indices;
    for (int i = 0; i < int(GeoHub.PhotonFunctionals.size()); ++i)
        if (std::get<0>(GeoHub.PhotonFunctionals[i])->matchesTemplate(objectName, instanceName))
            indices.append(i);

    if (indices.isEmpty())
        abort(indexLookupError(objectName, instanceName, EIndexRole::PhotonFunctional));
    return indices;
}

QVariantMap AGeo_SI::getConfigObjectForPhotonFunctional(int index)
{
    if (!checkRegistration()) return {};
    if (index < 0 || size_t(index) >= GeoHub.PhotonFunctionals.size()) return {};
    auto * model = APhotonFunctionalHub::getInstance().findModel(index);
    if (!model) return {};

    const QString error = model->updateGeoConstRelatedProperties();
    if (!error.isEmpty())
    {
        abort(QString("Cannot resolve settings for photon functional %1: %2").arg(index).arg(error));
        return {};
    }
    QJsonObject js;
    model->writeSettingsToJson(js);
    return js.toVariantMap();
}

int AGeo_SI::countPhotonFunctionals()
{
    if (!checkRegistration()) return 0;
    return int(GeoHub.PhotonFunctionals.size());
}

void AGeo_SI::finishFunctionalEdit(const QString & error)
{
    if (!error.isEmpty()) return abort(error);
    AScriptHub::getInstance().markHubsModified();
}

void AGeo_SI::clearPhotonFunctionalAttribution()
{
    if (AScriptHub::getInstance().abortIfJsonNotApplied(Lang)) return;
    APhotonFunctionalHub::getInstance().clearAllRecords();
    AScriptHub::getInstance().markHubsModified();
}

void AGeo_SI::clearPhotonFunctionalConnections()
{
    if (AScriptHub::getInstance().abortIfJsonNotApplied(Lang)) return;
    APhotonFunctionalHub::getInstance().clearConnections();
    AScriptHub::getInstance().markHubsModified();
}

void AGeo_SI::configureFunctional(const QString & name, const QVariantMap & settings, int index, int to)
{
    if (!checkRegistration()) return;
    std::unique_ptr<APhotonFunctionalModel> model;
    const QString error = makeFunctionalModel(name, settings, model);
    if (!error.isEmpty()) return abort(QString("Photon functional %1: %2").arg(index).arg(error));
    finishFunctionalEdit(APhotonFunctionalHub::getInstance().apply(index, model.get(), to));
}

void AGeo_SI::configurePhotonFunctional(QString modelName, QVariantMap configObject, int index, int linkedIndex)
{
    if (linkedIndex < 0) return abort(QString("Photon functional %1: invalid destination index %2. The index must be nonnegative.").arg(index).arg(linkedIndex));
    configureFunctional(modelName, configObject, index, linkedIndex);
}

void AGeo_SI::configurePhotonFunctional(QString modelName, QVariantMap configObject, int index)
{
    configureFunctional(modelName, configObject, index, -1);
}

void AGeo_SI::connectPhotonFunctionals(int from, int to, bool bidirectional)
{
    if (!checkRegistration()) return;
    finishFunctionalEdit(APhotonFunctionalHub::getInstance().apply(from, nullptr, to, bidirectional));
}

void AGeo_SI::disconnectPhotonFunctional(int from)
{
    if (!checkRegistration()) return;
    finishFunctionalEdit(APhotonFunctionalHub::getInstance().disconnect(from));
}

void AGeo_SI::resetPhotonFunctionalModel(int index)
{
    if (!checkRegistration()) return;
    finishFunctionalEdit(APhotonFunctionalHub::getInstance().resetModel(index));
}

void AGeo_SI::setPhotonFunctionalDisabled(int index, bool disabled)
{
    if (!checkRegistration()) return;
    finishFunctionalEdit(APhotonFunctionalHub::getInstance().setDisabled(index, disabled));
}

int AGeo_SI::disableUnconnectedFunctionals()
{
    if (!checkRegistration()) return 0;
    int count = APhotonFunctionalHub::getInstance().disableUnconnected();
    AScriptHub::getInstance().markHubsModified();
    return count;
}

int AGeo_SI::disableUnconnectedFunctionals(QString objectName)
{
    const QVariantList indices = getPhotonFunctionalIndices(objectName);
    if (indices.isEmpty()) return 0;
    auto & hub = APhotonFunctionalHub::getInstance();
    const auto * model = hub.findModel(indices.first().toInt());
    if (!model || !model->isLink())
    {
        abort(QString("Photon functional \"%1\" cannot be disabled. Its model does not support outgoing connections.").arg(objectName));
        return 0;
    }
    int count = hub.disableUnconnected(objectName);
    AScriptHub::getInstance().markHubsModified();
    return count;
}

void AGeo_SI::setParticleAnalyzer(QString objectName)
{
    AGeoObject * obj = findObjectForRole(objectName);
    if (!obj) return;
    delete obj->Role; obj->Role = new AGeoParticleAnalyzer();
}

QVariantMap AGeo_SI::getDefaultParticleAnalyzerProperties()
{
    AGeoParticleAnalyzer an;

    QJsonObject js;
    an.Properties.writeToJson(js, false);
    return js.toVariantMap();
}

QVariantMap AGeo_SI::getParticleAnalyzerProperties(QString objectName)
{
    AGeoObject * paObj = findObject(objectName, false);
    if (!paObj) return QVariantMap();

    AGeoParticleAnalyzer * pa = dynamic_cast<AGeoParticleAnalyzer*>(paObj->Role);
    if (!pa)
    {
        abort(objectName + " is not a particle analyzer!");
        return QVariantMap();
    }

    QJsonObject js;
    pa->Properties.writeToJson(js, false);
    return js.toVariantMap();
}

#include "aerrorhub.h"
void AGeo_SI::configureParticleAnalyzer(QString objectName, QVariantMap configObject)
{
    AGeoObject * paObj = findObject(objectName);
    if (!paObj) return;

    AGeoParticleAnalyzer * pa = dynamic_cast<AGeoParticleAnalyzer*>(paObj->Role);
    if (!pa)
    {
        abort(objectName + " is not a particle analyzer!");
        return;
    }

    QJsonObject js = QJsonObject::fromVariantMap(configObject);
    AErrorHub::clear();
    pa->Properties.readFromJson(js);
    if (AErrorHub::isError())
    {
        abort("Error while attempting to configure particle analyzer " + objectName + ":\n" + AErrorHub::getQError());
        return;
    }
}

void AGeo_SI::setEnabled(QString objectNameOrWildcard, bool flag)
{
    if (objectNameOrWildcard.endsWith('*'))
    {
        objectNameOrWildcard.chop(1);
        std::vector<AGeoObject*> foundObjs;
        for (AGeoObject * o : GeoObjects)
            if (o->Name.startsWith(objectNameOrWildcard, Qt::CaseSensitive)) foundObjs.push_back(o);

        const size_t num = foundObjs.size();
        AGeometryHub::getInstance().World->findObjectsByWildcard(objectNameOrWildcard, foundObjs);
        if (num != foundObjs.size())
        {
            if (AScriptHub::getInstance().abortIfJsonNotApplied(Lang)) return;
            AScriptHub::getInstance().markHubsModified();
        }

        for (AGeoObject * obj: foundObjs)
            if (!obj->isWorld()) obj->fActive = flag;
    }
    else
    {
        AGeoObject * obj = findObject(objectNameOrWildcard);
        if (!obj) return;
        if (!obj->isWorld()) obj->fActive = flag;
    }
}

#include <QFileInfo>
void AGeo_SI::exportToGDML(QString fileName)
{
    if (!GeoObjects.empty())
    {
        abort("exportToGDML() method cannot be called: new objects were added by script and geo.updateGeometry() was not yet called");
        return;
    }
    if (AScriptHub::getInstance().abortIfJsonNotApplied(Lang)) return;

    if (QFileInfo(fileName).suffix() != "gdml")
        abort("File suffix should be \"gdml\"");
    else
    {
        QString err = GeoHub.exportGeometry(fileName);
        if (!err.isEmpty()) abort(err);
    }
}

void AGeo_SI::exportToROOT(QString fileName)
{
    if (!GeoObjects.empty())
    {
        abort("exportToROOT() method cannot be called: new objects were added by script and geo.updateGeometry() was not yet called");
        return;
    }
    if (AScriptHub::getInstance().abortIfJsonNotApplied(Lang)) return;

    if (QFileInfo(fileName).suffix() != "root")
        abort("File suffix should be \"root\"");
    else
    {
        QString err = GeoHub.exportGeometry(fileName);
        if (!err.isEmpty()) abort(err);
    }
}

/*
QString AGeo_SI::getMaterialName(int materialIndex)
{
    QStringList DefMats = Detector->Sandwich->GetMaterials();
    if (materialIndex < 0 || materialIndex >= DefMats.size()) return "Not defined";

    return DefMats[materialIndex];
}

double AGeo_SI::getMaterialDensity(int materialIndex)
{
    const AMaterialParticleCollection & mc = *Detector->Sandwich->MaterialCollection;
    if (materialIndex < 0 || materialIndex >= mc.countMaterials()) return -1.0;

    return mc[materialIndex]->density;
}

QString AGeo_SI::getMaterialComposition(int materialIndex, bool byWeight)
{
    const AMaterialParticleCollection & mc = *Detector->Sandwich->MaterialCollection;
    if (materialIndex < 0 || materialIndex >= mc.countMaterials()) return "Not defined material";

    return ( byWeight ? mc[materialIndex]->ChemicalComposition.getCompositionByWeightString()
                      : mc[materialIndex]->ChemicalComposition.getCompositionString() );
}
*/

void AGeo_SI::updateGeometry(bool CheckOverlaps)
{
    if (AScriptHub::getInstance().abortIfJsonNotApplied(Lang)) return;

    AGeometryHub & GeoHub = AGeometryHub::getInstance();

    //checkup
    for (size_t i = 0; i < GeoObjects.size(); i++)
    {
        const QString & name = GeoObjects[i]->Name;
        if (GeoHub.World->isNameExists(name))
        {
            abort(QString("Name already exists: %1").arg(name));
            clearGeoObjects();
            return;
        }
        for (size_t j = 0; j < GeoObjects.size(); j++)
        {
            if (i == j) continue;
            if (name == GeoObjects[j]->Name)
            {
                abort(QString("At least two objects have the same name: %1").arg(name));
                clearGeoObjects();
                return;
            }
        }

        int imat = GeoObjects[i]->Material;
        if (imat < 0 || imat >= AMaterialHub::getConstInstance().countMaterials())
        {
            abort(QString("Wrong material index for object %1").arg(name));
            clearGeoObjects();
            return;
        }

        const QString & cont = GeoObjects[i]->tmpContName;

        if (GeoObjects[i]->Type->isGroup() && cont == ProrotypeContainerName)
        {
            abort(QString("Group %1 cannot be placed directly in the prototype collection").arg(name));
            clearGeoObjects();
            return;
        }

        if (cont != ProrotypeContainerName)
        {
            bool fFound = AGeometryHub::getInstance().World->isNameExists(cont);
            if (!fFound)
            {
                //maybe it will be inside one of the GeoObjects defined ABOVE this one?
                for (size_t j = 0; j < i; j++)
                {
                    if (cont == GeoObjects[j]->Name)
                    {
                        fFound = true;
                        break;
                    }
                }
                if (!fFound)
                {
                    abort(QString("Container does not exist: %1").arg(cont));
                    clearGeoObjects();
                    return;
                }
            }

            if (GeoObjects[i]->Type->isGroup())
            {
                const AGeoObject * contObj = GeoHub.World->findObjectByName(cont);
                if (!contObj)
                    for (size_t j = 0; j < i; j++)
                        if (cont == GeoObjects[j]->Name)
                        {
                            contObj = GeoObjects[j];
                            break;
                        }
                /*
                if (contObj && contObj->Type->isStack())
                {
                    abort(QString("Group cannot be a member of a stack: %1").arg(name));
                    clearGeoObjects();
                    return;
                }
                */
                if (contObj &&
                    (contObj->Type->isStack() ||
                     contObj->Type->isCompositeContainer() ||
                     contObj->isCompositeMemeber() ||
                     contObj->Type->isGrid() ||
                     contObj->Type->isMonitor() ||
                     contObj->fLocked ||
                     contObj->Type->isInstance()))
                {
                    abort(QString("Group %1 cannot be placed inside container %2").arg(name, cont));
                    clearGeoObjects();
                    return;
                }
            }
        }
    }

    // The following operations transfer temporary objects into the
    // configuration hub. Register the modification before starting,
    // because an error may interrupt the transfer.
    if (!GeoObjects.empty()) AScriptHub::getInstance().markHubsModified();

    //adding objects
    for (size_t i = 0; i < GeoObjects.size(); i++)
    {
        AGeoObject * obj = GeoObjects[i];
        const QString & name     = obj->Name;
        const QString & contName = obj->tmpContName;

        if (contName == ProrotypeContainerName)
            GeoHub.Prototypes->addObjectLast(obj);
        else
        {
            AGeoObject * contObj = GeoHub.World->findObjectByName(contName);
            if (!contObj)
            {
                abort(QString("Failed to add object %1 to container %2").arg(name).arg(contName));
                clearGeoObjects();
                return;
            }
            contObj->addObjectLast(obj);
        }
        GeoObjects[i] = nullptr;
    }
    clearGeoObjects();

    GeoHub.populateGeoManager(false);
    //GeoHub.ScriptUpdatedGeoManager = true;

    if (CheckOverlaps)
    {
        int overlaps = GeoHub.checkGeometryForConflicts();
        if (overlaps > 0)
        {
            abort( QString("%0 overlap%1 detected in the geometry!").arg(overlaps).arg(overlaps > 1 ? "s" : ""));
            return;
        }
    }
}

void AGeo_SI::clearGeoObjects()
{
    for (AGeoObject * obj : GeoObjects) delete obj;
    GeoObjects.clear();
}

#include "TGeoManager.h"
QVariantList AGeo_SI::trackAndGetPassedVoulumes(QVariantList startXYZ, QVariantList startVxVyVz)
{
    QVariantList vl;

    if (!GeoObjects.empty())
    {
        abort("trackAndGetPassedVoulumes() method cannot be called: new objects were added by script and geo.updateGeometry() was not yet called");
        return vl;
    }
    if (AScriptHub::getInstance().abortIfJsonNotApplied(Lang)) return vl;

    if (startXYZ.length() != 3 || startVxVyVz.length() != 3)
    {
        abort("input arguments should be arrays of 3 numbers");
        return vl;
    }

    double r[3], v[3];
    for (int i=0; i<3; i++)
    {
        r[i] = startXYZ[i].toDouble();
        v[i] = startVxVyVz[i].toDouble();
    }

    TGeoNavigator * navigator = AGeometryHub::getInstance().GeoManager->GetCurrentNavigator();
    if (!navigator)
    {
        qDebug() << "Tracking: Current navigator does not exist, creating new";
        navigator = AGeometryHub::getInstance().GeoManager->AddNavigator();
    }

    navigator->SetCurrentPoint(r);
    navigator->SetCurrentDirection(v);
    navigator->FindNode();

    if (navigator->IsOutside())
    {
        abort("The starting point is outside the defined geometry");
        return vl;
    }

    do
    {
        QVariantList el;

        for (int i=0; i<3; i++)
            el << navigator->GetCurrentPoint()[i];
        TGeoNode * node = navigator->GetCurrentNode();
        TGeoVolume * vol = node->GetVolume();
        el << vol->GetMaterial()->GetIndex();
        el << vol->GetName();
        el << node->GetNumber();

        vl.push_back(el);

        navigator->FindNextBoundaryAndStep();
    }
    while (!navigator->IsOutside());

    return vl;
}

QVariantList AGeo_SI::getScintillatorProperties()
{
    QVariantList vl;

    if (!GeoObjects.empty())
    {
        abort("getScintillatorProperties() method cannot be called: new objects were added by script and geo.updateGeometry() was not yet called");
        return vl;
    }
    if (AScriptHub::getInstance().abortIfJsonNotApplied(Lang)) return vl;

    std::vector<QString> name;
    GeoHub.getScintillatorVolumeNames(name);
    std::vector<AVector3> pos;
    GeoHub.getScintillatorPositions(pos);
    std::vector<AVector3> ori;
    GeoHub.getScintillatorOrientations(ori);

    for (int iScint = 0; iScint < (int)pos.size(); iScint++)
    {
        QVariantList rec;

        rec.push_back(iScint);
        rec.push_back(name[iScint]);
        QVariantList vlPos;
            for (size_t i = 0; i < 3; i++) vlPos << pos[iScint][i];
        rec.push_back(vlPos);
        QVariantList vlOri;
            for (size_t i = 0; i < 3; i++) vlOri << ori[iScint][i];
        rec.push_back(vlOri);

        vl.push_back(rec);
    }
    return vl;
}
