#ifndef AGRIDHUB_H
#define AGRIDHUB_H

#include <QString>
#include <vector>

class AGeoObject;
class AGridElementRecord;
class AGeoShape;

struct AGridDimensions
{
    double size1, size2, thickness; // full pitch/length or hex widths, wire diameter or wall height
    QString expr1, expr2, exprThickness;
};

class AGridHub
{
public:
    static AGridHub & getInstance();
    static const AGridHub & getConstInstance();

private:
    AGridHub(){}
    ~AGridHub();

    AGridHub(const AGridHub&)            = delete;
    AGridHub(AGridHub&&)                 = delete;
    AGridHub& operator=(const AGridHub&) = delete;
    AGridHub& operator=(AGridHub&&)      = delete;

public:
    std::vector<AGridElementRecord*> GridRecords;

    void clear();

    static constexpr double Clearance = 0.001; // mm on each face, independent of photon navigation
    static QString checkBulkShape(const AGeoObject * grid);
    static void setBulkHeight(AGeoShape * shape, double halfHeight, const QString & expression);
    static QString contentThickness(AGeoShape * bulk);
    static void setContentThickness(AGeoShape * bulk, double thickness, const QString & expression);
    static QString checkCellDimensions(int shape, double size1, double size2, double dz);
    static QString checkGeneration(int shape, double p0, double p1, double p2);
    QString checkReadyForRun() const;

    AGridElementRecord * createGridRecord(AGeoObject * obj);
    void                 convertObjToGrid(AGeoObject * obj);
    void                 shapeGrid(AGeoObject * obj, int shape, const AGridDimensions & dimensions, int wireMat);
    //parallel - 0, pitch, length, wireDiameter
    //mesh - 1, pitchX, pitchY, wireDiameter
    //hexa - 2, outer circle diameter, inner circle diameter, full height

};

#endif // AGRIDHUB_H
