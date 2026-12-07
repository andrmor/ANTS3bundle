
#include "G4NCrystal/G4NCBias.hh"
#include "G4NCManager.hh"


#include "G4VDiscreteProcess.hh"
#include "G4Step.hh"
#include "G4VParticleChange.hh"
#include "G4ParticleChange.hh"
#include "G4Material.hh"
#include "G4BOptnChangeCrossSection.hh"
#include "G4BiasingProcessInterface.hh"
#include "G4HadronicProcessType.hh"

namespace NC = NCrystal;
namespace NCG4 = G4NCrystal;

class NCG4::NCrystalBiasingOperator::NCrystalProcess final
  : public G4VDiscreteProcess
{
  // Process which delivers NCrystal physics for any materials with the
  // appropriate NCrystal property. It can for instance used with a
  // G4VBiasingOperation.

public:
  NCrystalProcess( const G4String& processName = "NCrystalProcess" );
  virtual ~NCrystalProcess();

  G4VParticleChange* PostStepDoIt(const G4Track&, const G4Step& ) override;
  G4double GetMeanFreePath(const G4Track&, G4double, G4ForceCondition*) override;
  void BuildPhysicsTable(const G4ParticleDefinition&) override;
  G4bool IsApplicable(const G4ParticleDefinition&) override;

  //custom method used by biasing wrapper:
  G4bool passThrough( const G4Track& ) const;

private:
  G4ParticleChange m_particleChange;
  Manager * m_mgr;
};


NCG4::NCrystalBiasingOperator::
NCrystalProcess::~NCrystalProcess() = default;

NCG4::NCrystalBiasingOperator::
NCrystalProcess::NCrystalProcess( const G4String& processName)
  : G4VDiscreteProcess( processName ), m_mgr( Manager::getInstance() )
{
}

void NCG4::NCrystalBiasingOperator::
NCrystalProcess::BuildPhysicsTable(const G4ParticleDefinition&)
{
}

G4bool NCG4::NCrystalBiasingOperator::
NCrystalProcess::IsApplicable( const G4ParticleDefinition& pd )
{
  return pd.GetPDGEncoding() == 2112;
}

G4bool NCG4::NCrystalBiasingOperator::
NCrystalProcess::passThrough( const G4Track& trk ) const {

  if ( trk.GetParticleDefinition()->GetPDGEncoding() != 2112 )
    G4Exception( "G4NCrystal::Process::passThrough", "Error",
                 FatalException, "Only deals with neutrons" );

  if ( trk.GetKineticEnergy() > ncrystalMaxEkin )
    return true;

  if ( !m_mgr->getScatterProperty( trk.GetMaterial() ) )
    return true;

  return false;//we will handle this!
}

G4double NCG4::NCrystalBiasingOperator::
NCrystalProcess::GetMeanFreePath(const G4Track& trk, G4double, G4ForceCondition*)
{
  if ( trk.GetParticleDefinition()->GetPDGEncoding() != 2112 )
    G4Exception( "G4NCrystal::NCrystalBiasingOperator::GetMeanFreePath", "Error",
                 FatalException, "Only deals with neutrons" );

  Manager::ProcAndCache procandcache =
    m_mgr->getScatterPropertyWithThreadSafeCache( trk.GetMaterial() );
  if ( !procandcache.first )
    G4Exception( "G4NCrystal::NCrystalBiasingOperator::GetMeanFreePath", "Error",
                 FatalException, "Could not get NCrystal Scatter process" );

  return ncrystalMeanFreePath( procandcache, trk,
                               "G4NCrystal::NCrystalBiasingOperator::GetMeanFreePath" );
}

G4VParticleChange* NCG4::NCrystalBiasingOperator::
NCrystalProcess::PostStepDoIt( const G4Track& trk, const G4Step& step )
{
  ClearNumberOfInteractionLengthLeft();

  if ( trk.GetParticleDefinition()->GetPDGEncoding() != 2112 )
    G4Exception( "G4NCrystal::NCrystalBiasingOperator::PostStepDoIt", "Error",
                 FatalException, "Only deals with neutrons" );

  Manager::ProcAndCache procandcache =
    m_mgr->getScatterPropertyWithThreadSafeCache( trk.GetMaterial() );
  if ( !procandcache.first )
    G4Exception( "G4NCrystal::NCrystalBiasingOperator::PostStepDoIt", "Error",
                 FatalException, "Could not get NCrystal Scatter process" );

  ncrystalScatter( procandcache, trk, step, m_particleChange,
                   "G4NCrystal::NCrystalBiasingOperator::PostStepDoIt" );
  return &m_particleChange;
}

namespace G4NCrystal {
  class NCrystalBiasingOperator::NCrystalFinalStateBiasOp final
    : public G4VBiasingOperation {
  public:
    NCrystalFinalStateBiasOp( const G4String name, NCrystalProcess* ncrystalProcess );
    virtual ~NCrystalFinalStateBiasOp() {};
    virtual G4VParticleChange*
    ApplyFinalStateBiasing( const G4BiasingProcessInterface* ,
                            const G4Track* , const G4Step* , G4bool& ) override;

    virtual const G4VBiasingInteractionLaw*
    ProvideOccurenceBiasingInteractionLaw( const G4BiasingProcessInterface* ,
                                           G4ForceCondition& ) override
    {
      return nullptr;
    }

    virtual G4double DistanceToApplyOperation( const G4Track* ,
                                               G4double ,
                                               G4ForceCondition* ) override
    {
      return DBL_MAX;
    }

    virtual G4VParticleChange* GenerateBiasingFinalState( const G4Track* ,
                                                          const G4Step* ) override
    {
      return nullptr;
    }
  private:
    NCrystalProcess* fNCrystalProcess = nullptr;
  };
}

NCG4::NCrystalBiasingOperator::NCrystalFinalStateBiasOp::
NCrystalFinalStateBiasOp( const G4String name,
                          NCrystalProcess* ncrystalProcess ) :
  G4VBiasingOperation( name ),
  fNCrystalProcess( ncrystalProcess )
{
}

G4VParticleChange* NCG4::NCrystalBiasingOperator::NCrystalFinalStateBiasOp::
ApplyFinalStateBiasing( const G4BiasingProcessInterface*,
                        const G4Track* track,
                        const G4Step* step,
                        G4bool& ) {
  return fNCrystalProcess->PostStepDoIt( *track, *step );
}

NCG4::NCrystalBiasingOperator::NCrystalBiasingOperator()
  : G4VBiasingOperator( "NCrystalBiasingOperator" )
{
  fNCrystalProcess = new NCrystalProcess;
  fCrossSectionBiasOp = new G4BOptnChangeCrossSection( "NCrystalCrossSection" );
  fNCrystalFinalStateBiasOp = new NCrystalFinalStateBiasOp( "NCrystalFinalState",
                                                            fNCrystalProcess );
}

NCG4::NCrystalBiasingOperator::~NCrystalBiasingOperator()
{
  delete fNCrystalFinalStateBiasOp;
  delete fCrossSectionBiasOp;
  delete fNCrystalProcess;
}

bool NCG4::NCrystalBiasingOperator::applies( const G4Track* trk,
                                             const G4BiasingProcessInterface* bpi ) const
{
  return ( fNCrystalProcess
           && bpi
           && bpi->GetWrappedProcess()
           && bpi->GetWrappedProcess()->GetProcessType() == fHadronic
           && bpi->GetWrappedProcess()->GetProcessSubType() == fHadronElastic
           && ! fNCrystalProcess->passThrough( *trk ) );
}

G4VBiasingOperation* NCG4::NCrystalBiasingOperator::
ProposeOccurenceBiasingOperation(  const G4Track* trk,
                                   const G4BiasingProcessInterface* bpi )
{
  assert( fNCrystalProcess );
  if ( ! applies( trk, bpi ) )
    return nullptr;
  double mfp = fNCrystalProcess->GetMeanFreePath( *trk, 0.0, nullptr );
  if ( !(mfp > 0.0) ) {
    G4Exception( "G4NCrystal::NCrystalBiasingOperator"
                 "::ProposeOccurenceBiasingOperation", "Error",
                 FatalException, "NCrystal returned non-finite cross section" );
  }
  fCrossSectionBiasOp->SetBiasedCrossSection( 1.0 / mfp );
  fCrossSectionBiasOp->Sample();
  return fCrossSectionBiasOp;
}

G4VBiasingOperation* NCG4::NCrystalBiasingOperator::
ProposeFinalStateBiasingOperation( const G4Track* trk,
                                   const G4BiasingProcessInterface* bpi )
{
  return applies( trk, bpi ) ? fNCrystalFinalStateBiasOp : nullptr;
}

void NCG4::NCrystalBiasingOperator::StartRun()
{
  removeNeutronTimeLimitIfEnabled();
}

G4VBiasingOperation* NCG4::NCrystalBiasingOperator::
ProposeNonPhysicsBiasingOperation( const G4Track* ,
                                   const G4BiasingProcessInterface* )
{
  return nullptr;
}
