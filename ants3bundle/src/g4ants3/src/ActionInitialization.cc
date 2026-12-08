#include "ActionInitialization.hh"
#include "SessionManager.hh"
#include "PrimaryGeneratorAction.hh"
#include "EventAction.hh"
#include "TrackingAction.hh"
#include "SteppingAction.hh"
//#include "StackingAction.hh"

ActionInitialization::ActionInitialization()
    : G4VUserActionInitialization() {}

ActionInitialization::~ActionInitialization() {}

void ActionInitialization::Build() const
{
    SessionManager & SM = SessionManager::getInstance();

    SM.PrimGenAction = new PrimaryGeneratorAction();
    SetUserAction(SM.PrimGenAction);

    SetUserAction(new EventAction);

    //SetUserAction(new StackingAction);

    if (SM.Settings.RunSet.SaveTrackingHistory || SM.bMonitorsRequireSteppingAction || SM.Settings.RunSet.SaveSettings.Enabled || SM.Settings.RunSet.InteractionLogger.Enabled)
        SetUserAction(new SteppingAction);

    if (SM.Settings.RunSet.SaveTrackingHistory || SM.Settings.RunSet.InteractionLogger.selectsCreation())
        SetUserAction(new TrackingAction);
}
