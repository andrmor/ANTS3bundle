#ifndef AINTERACTIONLOGGER_H
#define AINTERACTIONLOGGER_H

#include <fstream>
#include <string>
#include <unordered_set>

#include "G4TouchableHandle.hh"

class AInteractionLoggerSettings;
class G4LogicalVolume;
class G4Step;
class G4Track;
class G4VPhysicalVolume;

class AInteractionLogger
{
public:
    std::string initialize(const AInteractionLoggerSettings & settings, const std::string & workingDir, bool binary, int precision);
    void newEvent(int event);
    void record(const G4Step * step);
    void recordCreation(const G4Track * track);
    bool finish();
private:
    bool passesFilters(const G4Track * track, const G4VPhysicalVolume * pv,
                       const G4TouchableHandle & touch) const;
    void writeRecord(const G4Track * track, const std::string & process, int subtype,
                     const double (&values)[8]);

    std::ofstream Stream;
    bool Creation = false;
    bool Binary = false;
    bool Primary = true;
    bool Secondary = true;
    std::unordered_set<std::string> Particles, ProcessNames;
    std::unordered_set<int> Subtypes;
    std::unordered_set<const G4LogicalVolume*> SelectedVolumes, SelectedSubtreeRoots;
};

#endif
