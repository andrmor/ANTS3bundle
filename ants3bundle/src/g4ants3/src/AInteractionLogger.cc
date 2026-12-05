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
    for (const auto & p : settings.Processes)
        if (p.Mode == AInteractionLoggerSettings::ProcessSelection::ByType) Subtypes.insert(p.Subtype);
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
    const int parent = track->GetParentID();
    if (parent == 0 ? !Primary : !Secondary) return;
    const std::string & particle = track->GetParticleDefinition()->GetParticleName();
    if (!Particles.empty() && !Particles.count(particle)) return;
    const auto * pre = step->GetPreStepPoint();
    if (!SelectedVolumes.empty())
    {
        const auto * pv = pre->GetPhysicalVolume();
        if (!pv) return;
        if (!SelectedVolumes.count(pv->GetLogicalVolume()))
        {
            if (SelectedSubtreeRoots.empty()) return;
            const auto & touch = pre->GetTouchableHandle();
            bool found = false;
            for (int d = 1; d <= touch->GetHistoryDepth(); ++d)
                if (SelectedSubtreeRoots.count(touch->GetVolume(d)->GetLogicalVolume())) { found = true; break; }
            if (!found) return;
        }
    }
    const int id = track->GetTrackID();
    const auto & pos = post->GetPosition();
    const auto & dir = pre->GetMomentumDirection();
    const double values[] = {pos.x()/mm, pos.y()/mm, pos.z()/mm, post->GetGlobalTime()/ns,
                             pre->GetKineticEnergy()/keV, dir.x(), dir.y(), dir.z()};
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
