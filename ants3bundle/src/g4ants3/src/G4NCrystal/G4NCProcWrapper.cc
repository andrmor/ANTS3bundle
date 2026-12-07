#include "G4NCProcWrapper.hh"
#include "G4NCManager.hh"

#include "G4Step.hh"
#include "G4VParticleChange.hh"
#include "G4Material.hh"
#include "G4HadronicProcess.hh"
#include "G4ParticleChange.hh"

namespace NC = NCrystal;
namespace NCG4 = G4NCrystal;

NCG4::ProcWrapper::ProcWrapper(G4HadronicProcess * procToWrap,
    const G4String& processName)
: G4VDiscreteProcess(processName.empty()?procToWrap->GetProcessName():processName,
                     procToWrap->GetProcessType()),
  m_wrappedProc(procToWrap), m_mgr(Manager::getInstance())
{
  //Same type and subtype as the wrapped process (normally fHadronic and
  //fHadronElastic), so code identifying processes by them treats the
  //scatterings of NCrystal like those of Geant4:
  SetProcessSubType(procToWrap->GetProcessSubType());
  if (verboseLevel>1)
    G4cout << "G4NCrystal ProcWrapper named "<<GetProcessName() << " is created"<< G4endl;
}

NCG4::ProcWrapper::~ProcWrapper()
{
}

G4VParticleChange* NCG4::ProcWrapper::PostStepDoIt(const G4Track& trk, const G4Step& step)
{
  assert(trk.GetParticleDefinition()->GetPDGEncoding()==2112);

  const double ekin = trk.GetKineticEnergy();

  //Important to always clear the interaction lengths here, even when we pass on
  //the call to the wrapped process below (since G4 does not directly interact
  //with the now disabled wrapped process):
  ClearNumberOfInteractionLengthLeft();

  //TODO: Revisit the 5eV global threshold. Issue is perhaps tungsten
  //which has resonances below 5eV. If possible, auto-detect the threshold by
  //comparing G4 and NCrystal xsects around the threshold. Otherwise allow
  //per-material specifications.

  Manager::ProcAndCache procandcache;
  if ( !(ekin>0.0)
       || ekin > ncrystalMaxEkin
       || ( procandcache = m_mgr->getScatterPropertyWithThreadSafeCache( trk.GetMaterial() ) ).first == nullptr )
    return m_wrappedProc->PostStepDoIt(trk,step);

  ncrystalScatter( procandcache, trk, step, m_particleChange,
                   "G4NCrystal::ProcWrapper::PostStepDoIt" );
  return &m_particleChange;
}

G4double NCG4::ProcWrapper::GetMeanFreePath(const G4Track& trk, G4double p, G4ForceCondition* f)
{
  assert(trk.GetParticleDefinition()->GetPDGEncoding()==2112);
  const double ekin = trk.GetKineticEnergy();

  Manager::ProcAndCache procandcache;
  if ( !(ekin>0.0)
       || ekin > ncrystalMaxEkin
       || ( procandcache = m_mgr->getScatterPropertyWithThreadSafeCache( trk.GetMaterial() ) ).first == nullptr )
    return m_wrappedProc->GetMeanFreePath(trk,p,f);

  return ncrystalMeanFreePath( procandcache, trk, "G4NCrystal::ProcWrapper::GetMeanFreePath" );
}

void NCG4::ProcWrapper::BuildPhysicsTable(const G4ParticleDefinition&)
{
}

G4bool NCG4::ProcWrapper::IsApplicable(const G4ParticleDefinition& pd)
{
  return pd.GetPDGEncoding()==2112;
}

