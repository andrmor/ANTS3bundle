#ifndef SESSIONMANAGER_H
#define SESSIONMANAGER_H

#include "aparticlesimsettings.h"
#include "aanalyzeruniqueinstance.h"

#include "json11.hh" //https://github.com/dropbox/json11

#include <string>
#include <vector>
#include <unordered_set>
#include <map>

#include "G4ThreeVector.hh"
#include "G4Material.hh"

class G4ParticleDefinition;
class G4StepPoint;
class G4Step;
class G4Track;
class AInteractionLogger;
class MonitorSensitiveDetectorWrapper;
class CalorimeterSensitiveDetectorWrapper;
class AnalyzerSensitiveDetector;
class G4LogicalVolume;
class G4VPhysicalVolume;
class AParticleGun;
class PrimaryGeneratorAction;
class G4VModularPhysicsList;

struct ParticleRecord
{
    G4ParticleDefinition * Particle = 0;
    G4double Energy = 0;
    G4ThreeVector Position  = {0, 0, 0};
    G4ThreeVector Direction = {0, 0, 0};
    G4double Time = 0;
};

struct TmpDepositionBuffer
{
    std::string Name;
    int    iMat;
    double EDep;
    double Pos[3];
    double Time;
    int    iCopyNumber;
};

class SessionManager
{
    public:
        static SessionManager& getInstance();

    private:
        SessionManager();
        ~SessionManager();

    public:
        SessionManager(SessionManager const&) = delete;
        void operator=(SessionManager const&) = delete;

        void readConfig(const std::string & workingDir, const std::string & ConfigFileName, int ID);

        void startSession();
        void terminateSession(const std::string & ReturnMessage); //calls exit()!
        void endSession();

        void runSimulation();

        void onEventFinished();
        // ants3 material index of the Geant4 material: one vector access; terminates the session if the material is unknown
        int  findMaterial(const G4Material * material)
        {
            const size_t iG4 = material->GetIndex();
            const int iMat = (iG4 < G4IndexToAntsIndex.size() ? G4IndexToAntsIndex[iG4] : -1);
            if (iMat < 0) reportUnknownMaterial(material);
            return iMat;
        }

        bool activateNeutronThermalScatteringPhysics();
        void restoreVolumeNames(); // call right after the GDML is loaded: logical volumes renamed for GDML export get their original ants3 names back
        void setupMaterials(); // call after the GDML is loaded: creates/configures the final Geant4 materials for all ants3 materials
        G4Material * findMaterialByAntsName(const std::string & antsName) const; // returns nullptr if not found

        void writeNewEventMarker();
        void logInteraction(const G4Step * step);
        void logCreation(const G4Track * track);

        void saveDepoRecord(const std::string & pName, int iMat, double edep, double * pos, double time, int copyNumber);

        void saveCalorimeterLogEntry();

        void saveTrackStart(int trackID, int parentTrackID,
                            const G4String & particleName,
                            const G4ThreeVector & pos, double time, double kinE,
                            int iMat, const std::string &volName, int volIndex);
        void saveTrackRecord(const std::string & procName,
                             const G4ThreeVector & pos, double time,
                             double kinE, double depoE,
                             const std::vector<int> *secondaries = nullptr,
                             int iMatTo = -1, const std::string &volNameTo = "", int volIndexTo = -1);

        void resetPredictedTrackID();
        void incrementPredictedTrackID();
        int  getPredictedTrackID() const;

        void findExitVolume();
        G4ParticleDefinition * findGeant4Particle(const std::string & particleName);

        void saveParticle(const G4String & particle, double energy, double time, double * PosDir);

        bool isEnergyDepoLogger(G4LogicalVolume * vol);

        void configureAcolinearitySimulation(G4VModularPhysicsList * physicsList);

public:
        std::string          WorkingDir;
        AParticleSimSettings Settings;

        bool   bMonitorsRequireSteppingAction = false;
        bool   bStoppedOnMonitor = false; // bug fix for Geant4? used in (Monitor)SensitiveDetector and SteppingAction

        PrimaryGeneratorAction * PrimGenAction     = nullptr;
        G4LogicalVolume        * ExitVolume        = nullptr;
        AParticleGun           * ParticleGenerator = nullptr;

        G4VPhysicalVolume * WorldPV = nullptr;

        int CurrentEvent = 0;

        std::vector<MonitorSensitiveDetectorWrapper*>     Monitors;      // can contain nullptr!
        std::vector<CalorimeterSensitiveDetectorWrapper*> Calorimeters;  // can contain nullptr!
        std::vector<AAnalyzerUniqueInstance>              Analyzers;

        const G4String DepoLoggerSDName = "SD_Depo";

        std::vector<TmpDepositionBuffer> DirectDepositionBuffer;

private:
        void prepareParticleGun();
        void prepareMonitors();
        void prepareAnalyzers();
        void prepareOutputDepoStream();
        void prepareOutputCalorimeterLogStream();
        void prepareOutputHistoryStream();
        void prepareOutputExitStream();
        void executeAdditionalCommands();
        void generateReceipt();
        void storeMonitorsData();
        void storeCalorimeterData();
        void storeAnalyzerData();
        bool extractIonInfo(const std::string & text, int & Z, int & A, double & E);
        void reportUnknownMaterial(const G4Material * material); // terminates the session

    private:
        AInteractionLogger * InteractionLogger = nullptr;
        std::ofstream * outStreamDeposition     = nullptr;
        std::ofstream * outStreamCalorimeterLog = nullptr;
        std::ofstream * outStreamHistory        = nullptr;
        std::ofstream * outStreamExit           = nullptr;

        std::map<std::string, int> ElementToZ;
        std::vector<G4Material*>   MaterialsByIndex;   // ants3 material index -> Geant4 material; filled in setupMaterials()
        std::vector<int>           G4IndexToAntsIndex; // G4Material::GetIndex() -> ants3 material index (-1: not an ants3 material); filled in setupMaterials()

        bool bExitBinary = false;
        bool bBinaryOutput = false;

        //to report back to ants2
        bool bError;
        std::string ErrorMessage;
};

#endif // SESSIONMANAGER_H
