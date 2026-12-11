#include "alutinterfacerule.h"
#include "ageomeshhandler.h"
#include "arandomhub.h"
#include "aphoton.h"
#include "ajsontools.h"
#include "aerrorhub.h"

#include "TVector3.h"
#include <QJsonObject>
#include <QJsonArray>
#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
constexpr double Pi = 3.14159265358979323846;

bool validWeight(double w) {return std::isfinite(w) && w >= 0;}

// The array length determines the schema-1 mesh exactly (not an approximate target).
bool validMeshSize(size_t n)
{
    if (n > static_cast<size_t>(std::numeric_limits<int>::max())) return false;
    const size_t v = static_cast<size_t>(std::round(std::sqrt(n / 10.0)));
    return v >= 2 && v % 2 == 0 && n == 10 * v * v;
}
}

ALutInterfaceRule::ALutInterfaceRule(int MatFrom, int MatTo) : AInterfaceRule(MatFrom, MatTo)
{
    SurfaceSettings.Model = ASurfaceSettings::Polished;
}
ALutInterfaceRule::~ALutInterfaceRule() = default;

AInterfaceRule::EInterfaceRuleResult ALutInterfaceRule::calculate(APhoton * Photon, const double * NormalVector)
{
    const double cosTheta = Photon->v[0]*NormalVector[0] + Photon->v[1]*NormalVector[1] + Photon->v[2]*NormalVector[2];
    const double theta = std::acos(std::clamp(cosTheta, 0.0, 1.0)) * 180.0 / Pi;
    const Bracket b = getBracket(theta);
    const size_t i = (b.Lower != b.Upper && RandomHub.uniform() < b.Fraction) ? b.Upper : b.Lower;
    const Row & row = Rows[i];
    const double val = RandomHub.uniform();
    if (val < row.Probabilities[0])
    {
        Status = Absorption;
        return Absorbed;
    }

    // Explicitly exclude zero-weight branches, including at a rounded CDF endpoint.
    const bool reflection = row.TransmissionCdf.empty() ||
                            (!row.ReflectionCdf.empty() && val < row.Probabilities[0] + row.Probabilities[1]);
    const auto & cdf = reflection ? row.ReflectionCdf : row.TransmissionCdf;
    const auto & mesh = reflection ? *MeshReflection : *MeshTransmission;
    const double target = std::min(RandomHub.uniform() * cdf.back(), std::nextafter(cdf.back(), 0.0));
    const size_t cell = std::upper_bound(cdf.begin(), cdf.end(), target) - cdf.begin();
    const auto & tri = mesh.triangles[cell];
    const auto & A = mesh.vertices[tri[0]];
    const auto & B = mesh.vertices[tri[1]];
    const auto & C = mesh.vertices[tri[2]];
    double u = RandomHub.uniform(), v = RandomHub.uniform();
    if (u + v > 1.0) {u = 1.0 - u; v = 1.0 - v;}
    const auto direction = AGeoMeshHandler::vNormalize(AGeoMeshHandler::vAdd(A, AGeoMeshHandler::vAdd(
        AGeoMeshHandler::vScale(AGeoMeshHandler::vSub(B,A),u),
        AGeoMeshHandler::vScale(AGeoMeshHandler::vSub(C,A),v))));

    const TVector3 normal(-NormalVector[0], -NormalVector[1], -NormalVector[2]);
    const TVector3 incident(Photon->v[0], Photon->v[1], Photon->v[2]);
    // Transmission is stored on the upper hemisphere: undo the pi rotation about local X.
    const double sign = reflection ? 1.0 : -1.0;
    const TVector3 local(direction[0], sign*direction[1], sign*direction[2]);
    TVector3 global;
    reflectedLocalToGlobal(normal, incident, local, global);
    global = global.Unit();
    for (int k = 0; k < 3; ++k) Photon->v[k] = global[k];
    Status = reflection ? LobeReflection : Transmission;
    return reflection ? Back : Forward;
}

QString ALutInterfaceRule::getReportLine() const
{
    return QString("LUT\nIncident-angle nodes: %1").arg(static_cast<qulonglong>(Angles.size()));
}

QString ALutInterfaceRule::getDescription() const
{
    return "LUT: tabulated statistical response of a complete optical boundary (no additional Fresnel/Snell calculation). "
           "The response is wavelength-independent and assumes rotational symmetry of the interface about its normal.\n\n"
           "JSON file example (pure absorption):\n"
           "{\"FileSchema\":1, \"MeshSchema\":1, \"Absorption\":[[0,1]]}\n\n"
           "Absorption rows are [angle_deg, weight]. Reflection and Transmission rows are objects "
           "{\"Value\":angle_deg, \"Array\":[cell weights in mesh order]}. Missing components and empty directional rows have zero weight. "
           "All supplied components must use the same strictly increasing angles in [0,90]. "
           "Each directional component must use a consistent mesh size in its nonempty rows; reflection and transmission sizes may differ. "
           "All weights must be finite and nonnegative. At each angle all weights are normalized together; the sum must be positive. "
           "Use photon counts or integrated cell probabilities, not density per steradian (multiply density by cell solid angle). "
           "Omission does not infer absorption or another unmeasured outcome.\n\n"
           "In the physical local frame +Z points into the incident medium, +X along the incident tangential direction, +Y = Z cross X. "
           "Reflected directions are stored directly; transmitted physical directions (x,y,z) are stored as (x,-y,-z). "
           "At normal incidence the tangent azimuth is randomized. Both meshes are positive hemispheres. "
           "MeshSchema 1 uses the ANTS3 subdivided icosahedral hemisphere in fixed triangle order, with 10*v*v cells (even v >= 2). "
           "Use lsim.mesh_build and mesh_findIndex, or export mesh centres and solid angles.\n\n"
           "Between nodes the complete normalized distributions are mixed linearly in incident polar angle; "
           "outside the grid the nearest endpoint is used. A single node applies to all angles. "
           "Use denser angular nodes where the response changes rapidly. Inside each chosen cell the planar triangle is sampled uniformly "
           "and projected onto the sphere (approximately uniform in solid angle). Both schema identifiers are written on export. "
           "Legacy files without either identifier are interpreted as schema 1/1; unsupported or incomplete identifiers are rejected.";
}

void ALutInterfaceRule::writeLUT(QJsonObject & json) const
{
    json["FileSchema"] = FileSchema;
    json["MeshSchema"] = AGeoMeshHandler::Schema;
    QJsonArray a, r, t;
    jstools::writeDPairVectorToArray(DataAbsorption, a);
    jstools::writeDVectorOfDPairVectorToArray(DataReflection, r);
    jstools::writeDVectorOfDPairVectorToArray(DataTransmission, t);
    json["Absorption"] = a;
    json["Reflection"] = r;
    json["Transmission"] = t;
}

QString ALutInterfaceRule::parseLUT(const QJsonObject & json, QString & warning)
{
    if (!json.contains("FileSchema") && !json.contains("MeshSchema"))
        warning = "LUT: unversioned data interpreted as FileSchema 1 and MeshSchema 1; identifiers will be written on save.";
    else
    {
        const auto f = json.value("FileSchema"), m = json.value("MeshSchema");
        if (!f.isDouble() || f.toDouble() != FileSchema) return "LUT: missing or unsupported FileSchema (expected 1)";
        if (!m.isDouble() || m.toDouble() != AGeoMeshHandler::Schema) return "LUT: missing or unsupported MeshSchema (expected 1)";
    }
    const auto abs = json.value("Absorption");
    if (!abs.isUndefined() && !abs.isArray()) return "LUT: Absorption must be an array";
    for (const auto & item : abs.toArray())
    {
        const auto pair = item.toArray();
        if (!item.isArray() || pair.size() != 2 || !pair[0].isDouble() || !pair[1].isDouble())
            return "LUT: Absorption rows must be [angle, weight] with numeric values";
        DataAbsorption.emplace_back(pair[0].toDouble(), pair[1].toDouble());
    }
    auto readDirections = [&](const QString & name, DirectionTable & table) -> QString
    {
        const auto value = json.value(name);
        if (!value.isUndefined() && !value.isArray()) return "LUT: " + name + " must be an array";
        for (const auto & item : value.toArray())
        {
            const auto obj = item.toObject();
            if (!item.isObject() || !obj.value("Value").isDouble() || !obj.value("Array").isArray())
                return "LUT: " + name + " rows require numeric Value and Array";
            const auto ar = obj.value("Array").toArray();
            std::vector<double> weights;
            weights.reserve(ar.size());
            for (const auto & w : ar)
            {
                if (!w.isDouble()) return "LUT: " + name + " weights must be numeric";
                weights.push_back(w.toDouble());
            }
            table.emplace_back(obj.value("Value").toDouble(), std::move(weights));
        }
        return {};
    };
    QString err = readDirections("Reflection", DataReflection);
    if (!err.isEmpty()) return err;
    return readDirections("Transmission", DataTransmission);
}

QString ALutInterfaceRule::loadLUT(const QJsonObject & json, QString * warning)
{
    ALutInterfaceRule candidate(MatFrom, MatTo);
    QString migration;
    QString err = candidate.parseLUT(json, migration);
    if (err.isEmpty()) err = candidate.doCheckOverrideData();
    if (!err.isEmpty()) return err;
    DataAbsorption.swap(candidate.DataAbsorption);
    DataReflection.swap(candidate.DataReflection);
    DataTransmission.swap(candidate.DataTransmission);
    Rows.swap(candidate.Rows);
    Angles.swap(candidate.Angles);
    MeshReflection.swap(candidate.MeshReflection);
    MeshTransmission.swap(candidate.MeshTransmission);
    if (warning) *warning = migration;
    return {};
}

bool ALutInterfaceRule::doReadFromJson(const QJsonObject & json)
{
    QString warning;
    const QString err = loadLUT(json, &warning);
    if (!err.isEmpty()) {AErrorHub::addQError(err); return false;}
    if (!warning.isEmpty()) AErrorHub::addQWarning(warning);
    return true;
}

QString ALutInterfaceRule::doCheckOverrideData()
{
    // Imported data are private and can only be replaced by a validated transaction.
    // Build runtime data once; subsequent readiness checks need no reconstruction.
    if (!Rows.empty()) return {};
    std::vector<double> angles;
    auto appendAngles = [&](const auto & table)
    {
        if (table.empty()) return true;
        if (angles.empty())
        {
            for (const auto & entry : table)
            {
                const double a = entry.first;
                if (!std::isfinite(a) || a < 0 || a > 90 || (!angles.empty() && a <= angles.back())) return false;
                angles.push_back(a);
            }
            return true;
        }
        if (table.size() != angles.size()) return false;
        for (size_t i = 0; i < angles.size(); ++i) if (table[i].first != angles[i]) return false;
        return true;
    };
    if (!appendAngles(DataAbsorption) || !appendAngles(DataReflection) || !appendAngles(DataTransmission))
        return "LUT: component angle grids must match and be finite, strictly increasing in [0,90] degrees";
    if (angles.empty()) return "LUT: no incident-angle nodes";

    size_t nr = 0, nt = 0;
    auto checkTable = [](const DirectionTable & table, size_t & n)
    {
        for (const auto & entry : table)
        {
            const auto & w = entry.second;
            if (w.empty()) continue;
            if (!n) n = w.size();
            if (w.size() != n || !validMeshSize(n)) return false;
            for (double value : w) if (!validWeight(value)) return false;
        }
        return true;
    };
    if (!checkTable(DataReflection,nr)) return "LUT: invalid Reflection weights or inconsistent/unsupported mesh size";
    if (!checkTable(DataTransmission,nt)) return "LUT: invalid Transmission weights or inconsistent/unsupported mesh size";

    std::vector<Row> rows(angles.size());
    const std::vector<double> empty;
    for (size_t i = 0; i < angles.size(); ++i)
    {
        const double a = DataAbsorption.empty() ? 0 : DataAbsorption[i].second;
        if (!validWeight(a)) return "LUT: Absorption weights must be finite and nonnegative";
        const auto & r = DataReflection.empty() ? empty : DataReflection[i].second;
        const auto & t = DataTransmission.empty() ? empty : DataTransmission[i].second;
        Row & row = rows[i];
        row.Scale = a;
        for (double w : r) row.Scale = std::max(row.Scale,w);
        for (double w : t) row.Scale = std::max(row.Scale,w);
        if (row.Scale == 0) return QString("LUT: zero total weight at angle %1").arg(angles[i],0,'g',17);
        // Scale first to avoid overflow of sums for large but finite input weights.
        auto buildCdf = [&](const std::vector<double> & weights, std::vector<double> & cdf)
        {
            double sum = 0;
            cdf.reserve(weights.size());
            for (double w : weights) {sum += w / row.Scale; cdf.push_back(sum);}
            if (sum == 0) cdf.clear();
            return sum;
        };
        const double ar = a / row.Scale;
        const double rr = buildCdf(r,row.ReflectionCdf);
        const double tr = buildCdf(t,row.TransmissionCdf);
        row.Total = ar + rr + tr;
        row.Probabilities = {ar/row.Total, rr/row.Total, tr/row.Total};
    }
    auto buildMesh = [](size_t n) -> std::unique_ptr<AGeoMeshHandler>
    {
        if (!n) return nullptr;
        auto mesh = std::make_unique<AGeoMeshHandler>();
        mesh->buildHemisphereMesh(n);
        return mesh;
    };
    auto mr = buildMesh(nr), mt = buildMesh(nt);
    if ((mr && mr->triangles.size() != nr) || (mt && mt->triangles.size() != nt))
        return "LUT: mesh size does not match reconstructed mesh";
    Rows.swap(rows);
    Angles.swap(angles);
    MeshReflection.swap(mr);
    MeshTransmission.swap(mt);
    return {};
}

AGeoMeshHandler * ALutInterfaceRule::getMesh(bool reflection) const
{
    return reflection ? MeshReflection.get() : MeshTransmission.get();
}

ALutInterfaceRule::Bracket ALutInterfaceRule::getBracket(double theta) const
{
    const auto it = std::lower_bound(Angles.begin(), Angles.end(), theta);
    if (it == Angles.begin()) return {0,0,0};
    if (it == Angles.end()) return {Angles.size()-1,Angles.size()-1,0};
    const size_t i = it - Angles.begin();
    if (*it == theta) return {i,i,0};
    return {i-1,i,(theta-Angles[i-1])/(Angles[i]-Angles[i-1])};
}

std::array<double,3> ALutInterfaceRule::getProbabilities(double theta) const
{
    const Bracket b = getBracket(theta);
    std::array<double,3> p;
    for (int k=0; k<3; ++k) p[k] = (1-b.Fraction)*Rows[b.Lower].Probabilities[k] + b.Fraction*Rows[b.Upper].Probabilities[k];
    return p;
}

std::vector<double> ALutInterfaceRule::getAngularWeights(double theta, bool reflection) const
{
    const auto * mesh = getMesh(reflection);
    if (!mesh) return {};
    std::vector<double> weights(mesh->triangles.size(),0);
    const auto & table = reflection ? DataReflection : DataTransmission;
    const Bracket b = getBracket(theta);
    auto addRow = [&](size_t i, double fraction)
    {
        if (fraction == 0 || table[i].second.empty()) return;
        const auto & w = table[i].second;
        for (size_t j=0; j<w.size(); ++j) weights[j] += fraction*(w[j]/Rows[i].Scale)/Rows[i].Total;
    };
    addRow(b.Lower,1-b.Fraction);
    addRow(b.Upper,b.Fraction);
    return weights;
}

void ALutInterfaceRule::reflectedLocalToGlobal(const TVector3 & nHat, const TVector3 & aHat, const TVector3 & local, TVector3 & global)
{
    TVector3 tangent = aHat - nHat*aHat.Dot(nHat);
    if (tangent.Mag() < 1e-12)
    {
        const TVector3 arbitrary = std::fabs(nHat[0]) < 0.9 ? TVector3(1,0,0) : TVector3(0,1,0);
        tangent = (arbitrary - nHat*arbitrary.Dot(nHat)).Unit();
        const double phi = 2*Pi*ARandomHub::getInstance().uniform();
        tangent = std::cos(phi)*tangent + std::sin(phi)*nHat.Cross(tangent);
    }
    const TVector3 x = tangent.Unit(), y = nHat.Cross(x);
    global = x*local[0] + y*local[1] + nHat*local[2];
}
