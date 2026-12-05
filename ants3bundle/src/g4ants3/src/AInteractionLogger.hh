#ifndef AINTERACTIONLOGGER_H
#define AINTERACTIONLOGGER_H

#include <fstream>
#include <string>
#include <unordered_set>

class AInteractionLoggerSettings;
class G4LogicalVolume;
class G4Step;

class AInteractionLogger
{
public:
    std::string initialize(const AInteractionLoggerSettings & settings, const std::string & workingDir, bool binary, int precision);
    void newEvent(int event);
    void record(const G4Step * step);
    bool finish();
private:
    std::ofstream Stream;
    bool Binary = false;
    bool Primary = true;
    bool Secondary = true;
    std::unordered_set<std::string> Particles, ProcessNames;
    std::unordered_set<int> Subtypes;
    std::unordered_set<const G4LogicalVolume*> SelectedVolumes, SelectedSubtreeRoots;
};

#endif
