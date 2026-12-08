#include "AInteractionLogger.hh"
#include "aparticlerunsettings.h"
#include "G4LogicalVolumeStore.hh"
#include "G4LogicalVolume.hh"
#include "G4VPhysicalVolume.hh"
#include "G4Step.hh"
#include "G4StepPoint.hh"
#include "G4Track.hh"
#include "G4ParticleDefinition.hh"
#include "G4VProcess.hh"
#include "G4SystemOfUnits.hh"
#include "G4TouchableHandle.hh"

std::string AInteractionLogger::initialize(const AInteractionLoggerSettings & settings, const std::string & workingDir, bool binary, int precision)
{
    const std::string error = settings.validate();
    if (!error.empty()) return error;
    Binary = binary;
    Primary = settings.Primary;
    Secondary = settings.Secondary;
    Particles.insert(settings.Particles.begin(), settings.Particles.end());
    Creation = settings.selectsCreation();
    for (const auto & p : settings.Processes)
        if (p.isCreation()) continue;
        else if (p.Mode == AInteractionLoggerSettings::ProcessSelection::ByType) Subtypes.insert(p.Subtype);
        else ProcessNames.insert(p.Name);
    for (const auto & selector : settings.Volumes)
    {
        const bool recursive = selector.front() == '+';
        std::string name = recursive ? selector.substr(1) : selector;
        const bool wildcard = name.back() == '*';
        if (wildcard) name.pop_back();
        bool found = false;
        for (const auto * lv : *G4LogicalVolumeStore::GetInstance())
        {
            const std::string & volName = lv->GetName();
            if (wildcard ? volName.compare(0, name.size(), name) == 0 : volName == name)
            {
                found = true;
                SelectedVolumes.insert(lv);
                if (recursive) SelectedSubtreeRoots.insert(lv);
            }
        }
        if (!found) return "Interaction Logger: unmatched volume selector: " + selector;
    }
    Stream.open(workingDir + "/" + settings.FileName, std::ios::out | (Binary ? std::ios::binary : std::ios::openmode(0)));
    if (!Stream.is_open()) return "Interaction Logger: cannot open output file";
    Stream.precision(precision);
    return "";
}

void AInteractionLogger::newEvent(int event)
{
    if (Binary)
    {
        Stream.put(char(0xEE));
        Stream.write(reinterpret_cast<const char*>(&event), sizeof(event));
    }
    else Stream << '#' << event << '\n';
}

void AInteractionLogger::record(const G4Step * step)
{
    const auto * post = step->GetPostStepPoint();
    const auto * proc = post->GetProcessDefinedStep();
    if (!proc) return;
    const int subtype = proc->GetProcessSubType();
    const std::string & process = proc->GetProcessName();
    if (!Subtypes.count(subtype) && !ProcessNames.count(process)) return;
    const auto * track = step->GetTrack();
    const auto * pre = step->GetPreStepPoint();
    if (!passesFilters(track, pre->GetPhysicalVolume(), pre->GetTouchableHandle())) return;
    const auto & pos = post->GetPosition();
    const auto & dir = pre->GetMomentumDirection();
    const double values[] = {pos.x()/mm, pos.y()/mm, pos.z()/mm, post->GetGlobalTime()/ns,
                             pre->GetKineticEnergy()/keV, dir.x(), dir.y(), dir.z()};
    writeRecord(track, process, subtype, values);
}

void AInteractionLogger::recordCreation(const G4Track * track)
{
    // A resumed track may enter PreUserTrackingAction again.
    if (!Creation || track->GetCurrentStepNumber() != 0) return;
    if (!passesFilters(track, track->GetVolume(), track->GetTouchableHandle())) return;
    const auto & pos = track->GetPosition();
    const auto & dir = track->GetMomentumDirection();
    const double values[] = {pos.x()/mm, pos.y()/mm, pos.z()/mm, track->GetGlobalTime()/ns,
                             track->GetKineticEnergy()/keV, dir.x(), dir.y(), dir.z()};
    writeRecord(track, AInteractionLoggerSettings::CreationName, AInteractionLoggerSettings::CreationSubtype, values);
}

bool AInteractionLogger::passesFilters(const G4Track * track, const G4VPhysicalVolume * pv,
                                       const G4TouchableHandle & touch) const
{
    const int parent = track->GetParentID();
    if (parent == 0 ? !Primary : !Secondary) return false;
    const std::string & particle = track->GetParticleDefinition()->GetParticleName();
    if (!Particles.empty() && !Particles.count(particle)) return false;
    if (SelectedVolumes.empty()) return true;
    if (!pv) return false;
    if (SelectedVolumes.count(pv->GetLogicalVolume())) return true;
    if (SelectedSubtreeRoots.empty()) return false;
    for (int d = 1; d <= touch->GetHistoryDepth(); ++d)
        if (SelectedSubtreeRoots.count(touch->GetVolume(d)->GetLogicalVolume())) return true;
    return false;
}

void AInteractionLogger::writeRecord(const G4Track * track, const std::string & process, int subtype,
                                     const double (&values)[8])
{
    const int id = track->GetTrackID();
    const int parent = track->GetParentID();
    const std::string & particle = track->GetParticleDefinition()->GetParticleName();
    if (Binary)
    {
        Stream.put(char(0xFF));
        Stream << particle << char(0);
        Stream.write(reinterpret_cast<const char*>(&id), sizeof(id));
        Stream.write(reinterpret_cast<const char*>(&parent), sizeof(parent));
        Stream << process << char(0);
        Stream.write(reinterpret_cast<const char*>(&subtype), sizeof(subtype));
        Stream.write(reinterpret_cast<const char*>(values), sizeof(values));
    }
    else
    {
        Stream << particle << ' ' << id << ' ' << parent << ' ' << process << ' ' << subtype;
        for (double v : values) Stream << ' ' << v;
        Stream << '\n';
    }
}

bool AInteractionLogger::finish()
{
    Stream.close();
    return !Stream.fail();
}
