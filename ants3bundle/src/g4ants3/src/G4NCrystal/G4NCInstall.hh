#ifndef G4NCrystal_Install_hh
#define G4NCrystal_Install_hh

namespace G4NCrystal {

  //////////////////////////////////////////////////////////////////////////////
  //                                                                          //
  // Call just after initialising the G4 run manager, in order to modify the  //
  // physics processes of neutrons and let any "NCrystal" properties          //
  // associated to the G4Materials take over the elastic hadronic physics     //
  // below 2eV (this is thus a run-time physics-list modification, and is an  //
  // alternative to the usual approach of hard-coded physics lists):          //
  //                                                                          //
  // NB: For this to work, your physics list must have installed exactly one  //
  //    active hadronic process with subtype fHadronElastic for neutrons, as  //
  //    all reference physics lists do.                                       //
  //    This does not work in multi-threaded runs, for which there is         //
  //    NCrystalBiasingOperator instead (see G4NCBias.hh).                    //
  //                                                                          //
  //////////////////////////////////////////////////////////////////////////////

  void install();

  //Second version of install() which does nothing if no materials in the active
  //geometry has an "NCrystal" property (useful for framework implementers):

  void installOnDemand();

  //Physics lists with G4NeutronTrackingCut (physics lists without HP in their
  //name, like QGSP_BIC and FTFP_BERT) kill neutrons after 10 microseconds,
  //which is far too short for thermal neutrons. Therefore install(),
  //installOnDemand(), and NCrystalBiasingOperator remove this time limit when
  //used with such a physics list (and print a message when they do). To keep
  //the time limit, call enableNeutronTimeLimitRemoval(false) before install()
  //or installOnDemand(), or, with NCrystalBiasingOperator, before
  //runManager->BeamOn(..):

  void enableNeutronTimeLimitRemoval( bool = true );

}

#endif
