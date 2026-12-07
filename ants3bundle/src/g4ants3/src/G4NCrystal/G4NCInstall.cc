#include "G4NCrystal/G4NCInstall.hh"
#include "G4NCManager.hh"
#include "G4NCProcWrapper.hh"

#include "G4Material.hh"
#include "G4ProcessManager.hh"
#include "G4Neutron.hh"
#include "G4NistManager.hh"
#include "G4SystemOfUnits.hh"
#include "G4HadronicProcess.hh"
#include "G4HadronicProcessType.hh"
#include "G4NeutronKiller.hh"
#include "G4RegionStore.hh"
#include "G4Region.hh"
#include "globals.hh"
#include <atomic>
#include <cfloat>

#ifdef G4MULTITHREADED
#  include "G4MTRunManager.hh"
#endif

namespace G4NCrystal {
  class ProcWrapper;

  static ProcWrapper * s_proc = 0;
  static std::atomic<bool> s_removeNeutronTimeLimit( true );
  static std::atomic<bool> s_neutronTimeLimitMessagePrinted( false );

  void enableNeutronTimeLimitRemoval( bool flag )
  {
    s_removeNeutronTimeLimit = flag;
  }

  void removeNeutronTimeLimitIfEnabled()
  {
    if ( !s_removeNeutronTimeLimit )
      return;
    G4ProcessManager* pmanager = G4Neutron::Neutron()->GetProcessManager();
    if ( !pmanager )
      return;
    const G4ProcessVector* pl = pmanager->GetProcessList();
    for ( std::size_t i = 0; i < pl->size(); ++i ) {
      auto killer = dynamic_cast<G4NeutronKiller*>( (*pl)[i] );
      if ( !killer )
        continue;
      killer->SetTimeLimit( DBL_MAX );
      if ( !s_neutronTimeLimitMessagePrinted.exchange( true ) )
        G4cout << "G4NCrystal :: Removing the time limit of the \"" << killer->GetProcessName()
               << "\" process for neutrons, since thermal neutrons need much more time. To keep"
               << " it, call G4NCrystal::enableNeutronTimeLimitRemoval(false) before"
               << " G4NCrystal::install() or the start of the run." << G4endl;
    }
  }
  void doInstall(bool onDemand) {
    if (s_proc)
      return;

    Manager * mgr = Manager::getInstance();
    if (onDemand) {
      bool foundany (false);
      if (mgr->nMaterialsWithProperties()) {
        //NB: This includes base materials, i.e. might turn up materials only
        //indirectly in the geometry.
        const G4RegionStore* region_store = G4RegionStore::GetInstance();
        for (std::vector<G4Region*>::const_iterator itRegion = region_store->begin();itRegion!=region_store->end();++itRegion) {
          (*itRegion)->UpdateMaterialList();
          std::vector<G4Material*>::const_iterator itMat = (*itRegion)->GetMaterialIterator();
          const unsigned nmat = (*itRegion)->GetNumberOfMaterials();
          for (unsigned imat=0;imat<nmat;++itMat,++imat) {
            assert(*itMat);
            if (mgr->getScatterProperty(*itMat)) {
              foundany = true;
              break;
            }
          }
          if (foundany)
            break;
        }
      }
      if (!foundany) {
        G4cout<<"G4NCInstall :: No materials with \"NCrystal\" property found in active geometry."<<G4endl;
        G4cout<<"G4NCInstall :: Will not touch existing processes for neutrons"<<G4endl;
        return;
      }
    }

#ifdef G4MULTITHREADED
    //The process is only added on the master thread, so the worker threads
    //would end up with different processes (which Geant4 refuses):
    if (dynamic_cast<G4MTRunManager*>(G4RunManager::GetRunManager())) {
      G4Exception("G4NCrystal::install","NCMultiThreaded",FatalException,
                  "G4NCrystal::install() and G4NCrystal::installOnDemand() do not support"
                  " multi-threaded runs (G4MTRunManager, G4TaskRunManager, or derived"
                  " classes). Use G4NCrystal::NCrystalBiasingOperator instead, as shown in"
                  " example_bias/ of ncrystal-geant4.");
      return;
    }
#endif

    removeNeutronTimeLimitIfEnabled();

    G4ProcessManager* pmanager = G4Neutron::Neutron()->GetProcessManager();
    if (!pmanager) {
      G4Exception("G4NCrystal::doInstall","Error",FatalException,
                  "Could not get process manager for neutron");
      return;//for static analysis code that do not consider G4Exception non-returning
    }

    const G4ProcessVector* pl = pmanager->GetProcessList();
    //The hadron elastic process, found like Geant4 does it (since Geant4 11.3,
    //all reference physics lists create it with this subtype):
    G4HadronicProcess* pHadElastic(nullptr);

    auto nprocs = pl->size();
    for ( decltype(nprocs) i = 0; i < nprocs; ++i ) {
      if (!pmanager->GetProcessActivation(i))
        continue;
      G4HadronicProcess* pHadElasticTest = dynamic_cast<G4HadronicProcess*>((*pl)[i]);
      if (pHadElasticTest && pHadElasticTest->GetProcessSubType() == fHadronElastic) {
        if (pHadElastic) {
          G4Exception("G4NCrystal::doInstall","Error",FatalException,
                      "More than one hadronic process with subtype fHadronElastic"
                      " found in active process list for Neutrons");
        } else {
          pHadElastic = pHadElasticTest;
        }
      }
    }
    if (!pHadElastic) {
      G4Exception("G4NCrystal::doInstall","Error",FatalException,
                  "No hadronic process with subtype fHadronElastic found in active process list for Neutrons");
    } else {
      G4cout<<"G4NCrystal :: Wrapping and replacing existing "<<
        pHadElastic->GetProcessName()<<" process for neutrons"<<G4endl;
      pmanager->AddDiscreteProcess(s_proc = new G4NCrystal::ProcWrapper(pHadElastic));
      if(!pmanager->SetProcessActivation(pHadElastic,false))
        G4Exception("G4NCrystal::doInstall","Error",FatalException,
                    "Encountered error when deactivating the neutron elastic hadronic process");
    }
  }
}

void G4NCrystal::install()
{
  doInstall(false);
}

void G4NCrystal::installOnDemand()
{
  doInstall(true);
}
