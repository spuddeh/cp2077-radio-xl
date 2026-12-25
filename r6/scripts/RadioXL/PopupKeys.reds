// ======================================================================================
// Mod Name: RadioXL
// Author: Spuddeh
// Description: The station selection UI's own key rows. Each RadioXL command in the popup (tabs,
//              columns, play, mode, add, rename, delete, repeat, back) answers to a game action, which only
//              the game's keybind menu changes. A key bound to one of these rows is an input action of
//              its own (r6/input/radioxl.xml) that runs the same handler, with the same press or
//              release, as the game action it stands for, and the hints show it.
// File Version: 1.2.0
// ======================================================================================

module RadioXL

public class RadioXLPopupKeys extends ScriptableService {
  private let m_popup: wref<VehicleRadioPopupGameController>;

  public final static func Get() -> ref<RadioXLPopupKeys> {
    return GameInstance.GetScriptableServiceContainer()
      .GetService(n"RadioXL.RadioXLPopupKeys") as RadioXLPopupKeys;
  }

  public final static func Opened(popup: ref<VehicleRadioPopupGameController>) -> Void {
    let self = RadioXLPopupKeys.Get();
    if IsDefined(self) { self.m_popup = popup; }
  }

  public final static func Closed() -> Void {
    let self = RadioXLPopupKeys.Get();
    if IsDefined(self) { self.m_popup = null; }
  }

  public final static func Open() -> wref<VehicleRadioPopupGameController> {
    let self = RadioXLPopupKeys.Get();
    return IsDefined(self) ? self.m_popup : null;
  }


  // The key row a game action stands for, as the hints' input display controllers name it.
  public final static func ActionFor(name: CName, out action: RadioXLAction) -> Bool {
    switch name {
      case n"prior_menu": action = RadioXLAction.UiPreviousTab; return true;
      case n"next_menu": action = RadioXLAction.UiNextTab; return true;
      case n"radio_volume_down": action = RadioXLAction.UiPreviousColumn; return true;
      case n"radio_volume_up": action = RadioXLAction.UiNextColumn; return true;
      case n"proceed": action = RadioXLAction.UiPlay; return true;
      case n"showAll": action = RadioXLAction.UiMode; return true;
      case n"secondaryAction": action = RadioXLAction.UiAdd; return true;
      case n"call": action = RadioXLAction.UiRename; return true;
      case n"mod_notification_confirm": action = RadioXLAction.UiDelete; return true;
      case n"context_help": action = RadioXLAction.UiRepeat; return true;
      case n"cancel": action = RadioXLAction.UiBack; return true;
    }
    return false;
  }

  // Every hint under root whose game action has a bound key row names that row's input action instead,
  // so the game draws the bound key. On a pad the hints keep the game's buttons: the rows are keys.
  public final static func ShowKeys(root: wref<inkWidget>, pad: Bool) -> Void {
    if pad || !IsDefined(root) || !RadioXL_KeysAreActions() { return; }
    let controls = RadioXLControls.Get();
    if !IsDefined(controls) { return; }
    RadioXLPopupKeys.ShowKeysIn(root, controls);
  }

  private final static func ShowKeysIn(widget: wref<inkWidget>, controls: ref<RadioXLControls>) -> Void {
    let logic = widget.GetControllers();
    let c: Int32 = 0;
    while c < ArraySize(logic) {
      let display = logic[c] as inkInputDisplayController;
      if IsDefined(display) {
        let action: RadioXLAction;
        if RadioXLPopupKeys.ActionFor(display.GetInputAction(), action) {
          let bind = RadioXLPopupKeys.BindFor(controls, action);
          if IsDefined(bind) && NotEquals(bind.key, EInputKey.IK_None) {
            display.SetInputAction(RadioXL_BindAction(bind));
          }
        }
      }
      c += 1;
    }
    let compound = widget as inkCompoundWidget;
    if !IsDefined(compound) { return; }
    let i: Int32 = 0;
    while i < compound.GetNumChildren() {
      RadioXLPopupKeys.ShowKeysIn(compound.GetWidgetByIndex(i), controls);
      i += 1;
    }
  }

  private final static func BindFor(controls: ref<RadioXLControls>, action: RadioXLAction) -> ref<RadioXLBind> {
    let binds = controls.Binds();
    let i: Int32 = 0;
    while i < ArraySize(binds) {
      if Equals(binds[i].set, RadioXLBindSet.Popup) && Equals(binds[i].action, action) { return binds[i]; }
      i += 1;
    }
    return null;
  }
}

// A key row's input action. Each command is sent as the game action it stands for, with the action's own
// press or release, so each handler answers exactly as it does to the game's key.
@addMethod(VehicleRadioPopupGameController)
public func RadioXLKeyCommand(action: RadioXLAction, type: gameinputActionType) -> Void {
  switch action {
    case RadioXLAction.UiPreviousTab: this.RadioXLDispatch(n"prior_menu", type); break;
    case RadioXLAction.UiNextTab: this.RadioXLDispatch(n"next_menu", type); break;
    case RadioXLAction.UiPreviousColumn: this.RadioXLDispatch(n"radio_volume_down", type); break;
    case RadioXLAction.UiNextColumn: this.RadioXLDispatch(n"radio_volume_up", type); break;
    case RadioXLAction.UiPlay: this.RadioXLDispatch(n"proceed", type); break;
    case RadioXLAction.UiMode: this.RadioXLDispatch(n"showAll", type); break;
    case RadioXLAction.UiAdd: this.RadioXLDispatch(n"secondaryAction", type); break;
    case RadioXLAction.UiRename: this.RadioXLDispatch(n"call", type); break;
    case RadioXLAction.UiDelete: this.RadioXLDispatch(n"mod_notification_confirm", type); break;
    case RadioXLAction.UiRepeat: this.RadioXLDispatch(n"context_help", type); break;
    case RadioXLAction.UiBack: this.RadioXLDispatch(n"cancel", type); break;
  }
}

// In the order the popup's own OnAction wrap takes them: the shard builder, then the tab ring, the
// Library and the Equalizer, then the game's own popup.
@addMethod(VehicleRadioPopupGameController)
private func RadioXLDispatch(name: CName, type: gameinputActionType) -> Void {
  if IsDefined(this.m_radioXLBuilder) && this.m_radioXLBuilder.Shown() {
    this.m_radioXLBuilder.ActNamed(name, type, 0.0);
    return;
  }
  if IsDefined(this.m_radioXLLibrary) && this.m_radioXLLibrary.Typing() { return; }
  if this.RadioXLRingNamed(name, type) { return; }
  if IsDefined(this.m_radioXLLibrary) && this.m_radioXLLibrary.Act(name, type) { return; }
  if IsDefined(this.m_radioXLEq) && this.m_radioXLEq.Act(name, type) { return; }
  if !Equals(type, gameinputActionType.BUTTON_PRESSED) { return; }
  if Equals(name, n"proceed") { this.Activate(); }
  else if Equals(name, n"cancel") { this.Close(); }
  else if Equals(name, n"radio_volume_down") || Equals(name, n"radio_volume_up") {
    this.AdjustRadioVolumeWithAction(name, type);
  }
}
