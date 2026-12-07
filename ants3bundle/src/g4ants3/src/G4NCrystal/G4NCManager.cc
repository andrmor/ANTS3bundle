
#include "G4NCManager.hh"
#include "G4Material.hh"
#include "Randomize.hh"
#include "G4Track.hh"
#include "G4Step.hh"
#include "G4StepPoint.hh"
#include "G4ParticleChange.hh"
#include "G4VTouchable.hh"
#include "G4NavigationHistory.hh"
#include "NCrystal/interfaces/NCRNG.hh"
#include "globals.hh"
#include <sstream>
#include <iomanip>
#include <cassert>
#include <algorithm>

namespace NC = NCrystal;
namespace NCG4 = G4NCrystal;

NCG4::Manager::Manager()
  : m_key("NCScat")
{}

NCG4::Manager::~Manager() = default;

NCG4::Manager * NCG4::Manager::s_mgr = 0;

namespace G4NCrystal {
  namespace {
    struct NCG4MgrDB {
      std::mutex mtx;
      NCG4::Manager * mgr = nullptr;
    };
    NCG4MgrDB& getNCG4MgrDB()
    {
      static NCG4MgrDB db;
      return db;
    }

    //Random numbers from Geant4 for NCrystal. Since G4Random::getTheEngine()
    //returns the engine of the current thread, this is MT-safe when created
    //just before use:
    class RNG_G4Wrapper : public NC::RNGStream {
      CLHEP::HepRandomEngine * m_engine;
    public:
      constexpr RNG_G4Wrapper(CLHEP::HepRandomEngine * e) noexcept : m_engine(e) {}
    protected:
      double actualGenerate() override { return m_engine->flat(); }
    };

    //The direction of the track in the frame of the volume of its pre-step
    //point (for oriented materials like single crystals):
    G4ThreeVector localDirection( const G4Track& trk, const G4ThreeVector& globaldir )
    {
      return trk.GetStep()->GetPreStepPoint()->GetTouchable()->GetHistory()
        ->GetTopTransform().TransformAxis( globaldir );
    }

  }
}

NCG4::Manager * NCG4::Manager::getInstance()
{
  auto& db = getNCG4MgrDB();
  std::lock_guard<std::mutex> guard(db.mtx);
  if (!db.mgr)
    db.mgr = new Manager;
  return db.mgr;
}

NC::CachePtr& NCG4::Manager::getCachePtrForCurrentThreadAndProcess( unsigned scatter_idx ) const {
  static
#ifdef G4MULTITHREADED //protect thread_local keyword to avoid potential headaches in ST builds
 thread_local
#endif
    std::unique_ptr<std::vector<NCrystal::CachePtr>> cacheptrs;
  if ( cacheptrs == nullptr )
    cacheptrs = std::make_unique<decltype(cacheptrs)::element_type>();
  //Grow when needed, since materials can be added after the first use (for
  //instance between runs):
  if ( scatter_idx >= cacheptrs->size() )
    cacheptrs->resize( std::max<std::size_t>( scatter_idx + 1, m_scatters.size() ) );
  return (*cacheptrs)[scatter_idx];
}

NCrystal::ProcImpl::OptionalProcPtr NCG4::Manager::getScatterPropertyPtr(const G4Material*mat) const
{
  //Returns numeric_limits<unsigned>::max() if not available:
  unsigned scatidx = lookupScatterPropertyIndex(mat);
  if ( scatidx == std::numeric_limits<unsigned>::max() )
    return nullptr;
  return m_scatters.at(scatidx);
}

void NCG4::Manager::addScatterProperty(G4Material* mat,NCrystal::ProcImpl::ProcPtr&&scat)
{
  if ( mat == nullptr || scat == nullptr ) {
    G4Exception ("G4NCrystal::addScatterProperty", "NCAddingNull",
                 FatalException, "Got nullptr argument (no material or no NCrystal process).");
    return;
  }

  if ( scat->processType() != NC::ProcessType::Scatter ) {
    G4Exception ("G4NCrystal::addScatterProperty", "NCAddNonScatter",
                 FatalException, "Can only add scattering process (processType() is not NCrystal::ProcessType::Scatter).");
    return;
  }

  auto matprop = mat->GetMaterialPropertiesTable();
  if (matprop) {
    if (matprop->ConstPropertyExists(m_key.c_str())) {
      std::stringstream ss;
      ss<<"Setting property on material "<<mat->GetName()<<" more than once overrides previous content!";
      G4Exception ("G4NCrystal::addScatterProperty", "NCAddTwice",
                   JustWarning, ss.str().c_str());
    }
  } else {
    matprop = new G4MaterialPropertiesTable();
    mat->SetMaterialPropertiesTable(matprop);
  }

  unsigned idx = std::numeric_limits<unsigned>::max();
  uint64_t scatuid = scat->getUniqueID().value;
  auto it = m_scat2idx.find(scatuid);
  if ( it == m_scat2idx.end() ) {
    idx = m_scatters.size();
    m_scat2idx[scatuid] = idx;
    m_scatters.push_back(std::move(scat));
  } else {
    //already known:
    idx = it->second;
  }
  assert( unsigned(double(idx)) == idx );//make sure we can get the idx back out
  matprop->AddConstProperty(m_key.c_str(), idx, true/*createNewKey*/);
}

G4double NCG4::ncrystalMeanFreePath( const Manager::ProcAndCache& procandcache,
                                     const G4Track& trk, const char* origin )
{
  assert( procandcache.first != nullptr && procandcache.second != nullptr );
  auto& ncscat = *procandcache.first;
  auto& cacheptr = *procandcache.second;
  double xs(0.0);
  try {
    const NC::NeutronEnergy nc_ekin_in{ trk.GetKineticEnergy() / CLHEP::eV };//NCrystal unit is eV
    G4ThreeVector dir = trk.GetMomentumDirection();
    if ( ncscat.isOriented() )
      dir = localDirection( trk, dir );
    xs = ncscat.crossSection( cacheptr, nc_ekin_in,
                              NC::NeutronDirection{ dir.x(), dir.y(), dir.z() } ).get() * CLHEP::barn;
  } catch ( NC::Error::Exception& e ) {
    Manager::handleError( origin, 102, e );
  }
  return xs
    ? 1.0 / ( trk.GetMaterial()->GetTotNbOfAtomsPerVolume() * xs )
    : NC::kInfinity;
}

void NCG4::ncrystalScatter( const Manager::ProcAndCache& procandcache, const G4Track& trk,
                            const G4Step& step, G4ParticleChange& particleChange,
                            const char* origin )
{
  assert( procandcache.first != nullptr && procandcache.second != nullptr );
  auto& ncscat = *procandcache.first;
  auto& cacheptr = *procandcache.second;
  G4ThreeVector g4outcome_dir;
  double g4outcome_ekin;
  try {
    auto random_engine = G4Random::getTheEngine();
    nc_assert( random_engine != nullptr );
    RNG_G4Wrapper rng( random_engine );
    const NC::NeutronEnergy nc_ekin_in{ trk.GetKineticEnergy() / CLHEP::eV };//NCrystal unit is eV
    const G4ThreeVector& indir = trk.GetMomentumDirection();
    if ( !ncscat.isOriented() ) {
      //Orientation of material does not matter:
      auto outcome = ncscat.sampleScatter( cacheptr, rng, nc_ekin_in,
                                           NC::NeutronDirection{ indir.x(), indir.y(), indir.z() } );
      g4outcome_ekin = outcome.ekin.get() * CLHEP::eV;
      g4outcome_dir.set( outcome.direction[0], outcome.direction[1], outcome.direction[2] );
    } else {
      //Orientation of material matters, need to transform to-and-from the frame
      //of the volume (touchable):
      const G4AffineTransform& trf = step.GetPreStepPoint()->GetTouchable()->GetHistory()->GetTopTransform();
      const G4ThreeVector indir_local = trf.TransformAxis( indir );
      auto outcome = ncscat.sampleScatter( cacheptr, rng, nc_ekin_in,
                                           NC::NeutronDirection{ indir_local.x(), indir_local.y(),
                                                                 indir_local.z() } );
      g4outcome_ekin = outcome.ekin.get() * CLHEP::eV;
      g4outcome_dir = trf.Inverse().TransformAxis( G4ThreeVector{ outcome.direction[0],
                                                                  outcome.direction[1],
                                                                  outcome.direction[2] } );
    }
  } catch ( NC::Error::Exception& e ) {
    Manager::handleError( origin, 101, e );
    //Avoid "may be used uninitialised" warnings from compilers that think we
    //continue here:
    g4outcome_ekin = 0.0;
    g4outcome_dir.set( 0.0, 0.0, 0.0 );
  }
  particleChange.Clear();
  particleChange.Initialize( trk );
  particleChange.ProposeWeight( trk.GetWeight() );
  particleChange.ProposeMomentumDirection( g4outcome_dir );
  particleChange.ProposeEnergy( g4outcome_ekin );
}

void NCG4::Manager::cleanup()
{
  auto& db = getNCG4MgrDB();
  std::lock_guard<std::mutex> guard(db.mtx);
  delete db.mgr;
  db.mgr = nullptr;
  NC::clearCaches();
}

void NCG4::Manager::clearCaches()
{
  NC::clearCaches();
}

void NCG4::Manager::handleError(const char* origin, unsigned id, NC::Error::Exception& e)
{
  std::ostringstream s_code;
  s_code << "G4NCrystal::"<<e.getTypeName()<<std::setfill('0') << std::setw(3)<<id;
  G4Exception(origin, s_code.str().c_str(),FatalException, e.what());
}
