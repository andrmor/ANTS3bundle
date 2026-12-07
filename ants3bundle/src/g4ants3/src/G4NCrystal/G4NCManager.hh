#ifndef G4NCrystal_Manager_hh
#define G4NCrystal_Manager_hh

#include "G4Material.hh"
#include <limits>
#include "G4MaterialPropertiesTable.hh"
#include "G4SystemOfUnits.hh"
#include "NCrystal/interfaces/NCProcImpl.hh"

#include <map>
#include <vector>

//Manager class tracking indices of NCrystal::Scatter instances associated to
//G4Materials, via entries in the G4MaterialPropertiesTable's on the materials.

class G4Material;
class G4Track;
class G4Step;
class G4ParticleChange;

namespace G4NCrystal {

  //Removes the time limit of the G4NeutronKiller process of neutrons (unless
  //disabled with enableNeutronTimeLimitRemoval). Used by install() and the
  //biasing operator (see G4NCInstall.hh):
  void removeNeutronTimeLimitIfEnabled();

  class Manager {
  public:

    //Methods needed to add NCrystal::Scatter* properties to G4Materials (via
    //the property tables):
    static Manager * getInstance();//Get the singleton
    void addScatterProperty(G4Material*, NCrystal::ProcImpl::ProcPtr&&);

    //Methods for framework implementers:
    const NCrystal::ProcImpl::Process* getScatterProperty(const G4Material*) const;//returns nullptr when absent.
    NCrystal::ProcImpl::OptionalProcPtr getScatterPropertyPtr(const G4Material*) const;//returns nullptr when absent.

    //Same but with per-thread per-scatter CachePtr:
    using ProcAndCache = std::pair<const NCrystal::ProcImpl::Process*,NCrystal::CachePtr*>;
    ProcAndCache getScatterPropertyWithThreadSafeCache(const G4Material*) const;

    //Thoroughly clear caches, manager singleton, and possibly NCrystal
    //factories. It is NOT safe to use the Scatter properties of already created
    //G4Materials after this.
    static void cleanup();

    //Safer cleanup which should only remove objects with no current usage:
    static void clearCaches();

    unsigned nMaterialsWithProperties() const { return m_scatters.size(); }

    //Translate thrown NCrystal exceptions to G4Exception(..) calls (id should
    //be unique and fixed for each call location):
    static void handleError( const char*origin, unsigned id,
                             NCrystal::Error::Exception& );

  private:
    Manager( const Manager & );
    Manager & operator= ( const Manager & );
    Manager();
    ~Manager();
    static Manager * s_mgr;
    std::vector<NCrystal::ProcImpl::ProcPtr> m_scatters;
    std::map<uint64_t,unsigned> m_scat2idx;
    G4String m_key;
    NCrystal::CachePtr& getCachePtrForCurrentThreadAndProcess( unsigned scatter_idx ) const;
    //Returns numeric_limits<unsigned>::max() if not available:
    unsigned lookupScatterPropertyIndex(const G4Material*) const;

  };

  //NCrystal provides the scattering of neutrons below this energy (above it,
  //the hadron elastic process of the physics list does):
  constexpr double ncrystalMaxEkin = 5.0 * CLHEP::eV;

  //The mean free path of the track for scattering in NCrystal, and the sampling
  //of a scattering into the particle change. The first argument comes from
  //Manager::getScatterPropertyWithThreadSafeCache for the material of the
  //track, and must not be empty. Errors are reported with the origin:
  G4double ncrystalMeanFreePath( const Manager::ProcAndCache&, const G4Track&,
                                 const char* origin );
  void ncrystalScatter( const Manager::ProcAndCache&, const G4Track&, const G4Step&,
                        G4ParticleChange&, const char* origin );

  ///////////////////////////////////////////////
  // Inline for fast access during event loop: //
  ///////////////////////////////////////////////

  inline std::pair<const NCrystal::ProcImpl::Process*, NCrystal::CachePtr*>
  Manager::getScatterPropertyWithThreadSafeCache(const G4Material* mat) const
  {
    //Returns numeric_limits<unsigned>::max() if not available:
    unsigned scatidx = lookupScatterPropertyIndex(mat);
    if ( scatidx == std::numeric_limits<unsigned>::max() )
      return {nullptr,nullptr};
    assert(scatidx<m_scatters.size());
    const NCrystal::ProcImpl::Process* sp = m_scatters[scatidx].get();
    return { sp, &getCachePtrForCurrentThreadAndProcess( scatidx ) };
  }

  inline unsigned Manager::lookupScatterPropertyIndex(const G4Material*mat) const
  {
    G4MaterialPropertiesTable* matprop = mat->GetMaterialPropertiesTable();
    constexpr unsigned not_found = std::numeric_limits<unsigned>::max();
    if (!matprop)
      return not_found;
    //GetConstProperty triggers a G4 exception in case the key is not present,
    //so for safety we have to trigger one extra map search via
    //ConstPropertyExists:
    if ( matprop->GetMaterialConstPropertyNames().empty() || !matprop->ConstPropertyExists(m_key) )
      return not_found;
    return static_cast<unsigned>(matprop->GetConstProperty(m_key));
  }

  inline const NCrystal::ProcImpl::Process* Manager::getScatterProperty(const G4Material*mat) const
  {
    //Returns numeric_limits<unsigned>::max() if not available:
    unsigned scatidx = lookupScatterPropertyIndex(mat);
    if ( scatidx == std::numeric_limits<unsigned>::max() )
      return nullptr;
    return m_scatters.at(scatidx).get();
  }

}

#endif
