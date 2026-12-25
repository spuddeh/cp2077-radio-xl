// ======================================================================================
// Mod Name: RadioXL
// Author: Spuddeh
// Description: The keys. With RCF installed every key is a real input action from r6/input/radioxl.xml,
//              rebound by RCF through its overridableUI name, and heard here by an input listener on
//              the player, the way the game's own popups hear theirs. Without RCF no key can be rebound,
//              and the two song keys keep their defaults through Codeware's Input/Key event.
//
//              A HELD MODIFIER WINS OVER THE BARE KEY. When two binds share a key and one of
//              them carries a modifier that is held, that one runs; otherwise the bare one does.
//              Modifiers are read only while the panel's modifier switch is on. An input action is one
//              physical key, so the held modifiers are always tracked from Input/Key.
// File Version: 1.2.0
// Credits: psiberx (Codeware)
// ======================================================================================

module RadioXL

@if(ModuleExists("RedscriptConfigFramework"))
public func RadioXL_KeysAreActions() -> Bool { return true; }

@if(!ModuleExists("RedscriptConfigFramework"))
public func RadioXL_KeysAreActions() -> Bool { return false; }

// The input action a bind answers to: its id, which is also its RCF row key and overridableUI name.
public func RadioXL_BindAction(bind: ref<RadioXLBind>) -> CName {
  return StringToName(bind.id);
}

public class RadioXLKeyListener extends IScriptable {
  protected cb func OnAction(action: ListenerAction, consumer: ListenerActionConsumer) -> Bool {
    let input = RadioXLInput.Get();
    if IsDefined(input) { input.OnBindAction(ListenerAction.GetName(action), ListenerAction.GetType(action)); }
    return false;
  }
}

public class RadioXLInput extends ScriptableService {
  private let m_registered: Bool;
  private let m_held: array<EInputKey>;

  public final static func Get() -> ref<RadioXLInput> {
    return GameInstance.GetScriptableServiceContainer()
      .GetService(n"RadioXL.RadioXLInput") as RadioXLInput;
  }

  private cb func OnLoad() {
    GameInstance.GetCallbackSystem()
      .RegisterCallback(n"Session/Ready", this, n"OnSessionReady");
  }

  private cb func OnSessionReady(event: ref<GameSessionEvent>) {
    if !this.m_registered {
      this.m_registered = true;
      GameInstance.GetCallbackSystem()
        .RegisterCallback(n"Input/Key", this, n"OnKey", true);
    }
  }

  // A player's input listener for every bind's action, registered once per player as it attaches.
  public final static func Listen(player: ref<PlayerPuppet>) -> Void {
    if !RadioXL_KeysAreActions() || !IsDefined(player) || IsDefined(player.m_radioXLKeys) { return; }
    let controls = RadioXLControls.Get();
    if !IsDefined(controls) { return; }
    player.m_radioXLKeys = new RadioXLKeyListener();
    let binds = controls.Binds();
    let i: Int32 = 0;
    while i < ArraySize(binds) {
      player.RegisterInputListener(player.m_radioXLKeys, RadioXL_BindAction(binds[i]));
      i += 1;
    }
  }

  // An input action from radioxl.xml.
  public func OnBindAction(name: CName, type: gameinputActionType) -> Void {
    let controls = RadioXLControls.Get();
    if !IsDefined(controls) { return; }
    let bind = controls.Bind(NameToString(name));
    if !IsDefined(bind) || Equals(bind.key, EInputKey.IK_None) { return; }
    if Equals(bind.set, RadioXLBindSet.Popup) {
      // The popup's own keys answer on press or release as the game action each stands for does.
      let popup = RadioXLPopupKeys.Open();
      if IsDefined(popup) && this.Wins(controls, bind) { popup.RadioXLKeyCommand(bind.action, type); }
      return;
    }
    if !Equals(type, gameinputActionType.BUTTON_PRESSED) { return; }
    let gi = GetGameInstance();
    let player = GameInstance.GetPlayerSystem(gi).GetLocalPlayerMainGameObject() as PlayerPuppet;
    if !IsDefined(player) { return; }
    if NotEquals(bind.set, controls.SetFor(!IsDefined(player.GetMountedVehicle()))) { return; }
    if !this.Wins(controls, bind) { return; }
    this.Run(gi, bind.action);
  }

  // Whether this bind is the one its key means right now: a bind whose modifier is held beats a bare
  // bind on the same key.
  private func Wins(controls: ref<RadioXLControls>, bind: ref<RadioXLBind>) -> Bool {
    let best = this.Match(controls, bind.key, bind.set);
    return IsDefined(best) && Equals(best.id, bind.id);
  }

  private cb func OnKey(event: ref<KeyInputEvent>) {
    let controls = RadioXLControls.Get();
    if !IsDefined(controls) { return; }
    let key = event.GetKey();
    if Equals(key, EInputKey.IK_None) { return; }
    this.TrackModifier(controls, key, event.GetAction());
    if RadioXL_KeysAreActions() { return; }
    if NotEquals(event.GetAction(), EInputAction.IACT_Press) { return; }
    let gi = GetGameInstance();
    let player = GameInstance.GetPlayerSystem(gi).GetLocalPlayerMainGameObject() as PlayerPuppet;
    if !IsDefined(player) { return; }
    let bind = this.Match(controls, key, controls.SetFor(!IsDefined(player.GetMountedVehicle())));
    if !IsDefined(bind) { return; }
    this.Run(gi, bind.action);
  }

  private func Run(gi: GameInstance, action: RadioXLAction) -> Void {
    if this.IsInMenu(gi) { return; }
    let deck = RadioXLDeck.Get();
    if !IsDefined(deck) { return; }
    if Equals(action, RadioXLAction.NextSong) { deck.Step(gi, true); }
    else if Equals(action, RadioXLAction.PreviousSong) { deck.Step(gi, false); }
    else if Equals(action, RadioXLAction.NextStation) { deck.StepStation(gi, true); }
    else if Equals(action, RadioXLAction.PreviousStation) { deck.StepStation(gi, false); }
    else if Equals(action, RadioXLAction.ShowPopup) { deck.ShowPopup(gi); }
    else if Equals(action, RadioXLAction.NeverAgain) { deck.NeverAgain(gi); }
    else if Equals(action, RadioXLAction.MyStation) { deck.JumpToMyStation(gi); }
    else if Equals(action, RadioXLAction.RepeatSong) { RadioXLRepeat.Get().Key(gi); }
  }

  private func Match(controls: ref<RadioXLControls>, key: EInputKey, set: RadioXLBindSet) -> ref<RadioXLBind> {
    let binds = controls.Binds();
    let best: ref<RadioXLBind>;
    let bestScore: Int32 = -1;
    let i: Int32 = 0;
    while i < ArraySize(binds) {
      let bind = binds[i];
      i += 1;
      if Equals(bind.set, set) && Equals(bind.key, key) && NotEquals(bind.key, EInputKey.IK_None) {
        let modifier: EInputKey = controls.ModifierOf(bind);
        let chord: Bool = NotEquals(modifier, EInputKey.IK_None);
        if !chord || ArrayContains(this.m_held, modifier) {
          let score: Int32 = chord ? 1 : 0;
          if score > bestScore {
            bestScore = score;
            best = bind;
          }
        }
      }
    }
    return best;
  }

  private func TrackModifier(controls: ref<RadioXLControls>, key: EInputKey, action: EInputAction) -> Void {
    if Equals(action, EInputAction.IACT_Press) {
      if controls.IsModifier(key) && !ArrayContains(this.m_held, key) {
        ArrayPush(this.m_held, key);
      }
    } else if Equals(action, EInputAction.IACT_Release) {
      ArrayRemove(this.m_held, key);
    }
  }

  private func IsInMenu(gi: GameInstance) -> Bool {
    let defs = GetAllBlackboardDefs();
    let boards = GameInstance.GetBlackboardSystem(gi);
    let ui = boards.Get(defs.UI_System);
    if IsDefined(ui) && ui.GetBool(defs.UI_System.IsInMenu) { return true; }
    let photo = boards.Get(defs.PhotoMode);
    if IsDefined(photo) && photo.GetBool(defs.PhotoMode.IsActive) { return true; }
    return false;
  }
}

@addField(PlayerPuppet)
public let m_radioXLKeys: ref<RadioXLKeyListener>;

// OnGameAttached can run more than once for one player, so the listener is added only once.
@wrapMethod(PlayerPuppet)
protected cb func OnGameAttached() -> Bool {
  let result: Bool = wrappedMethod();
  RadioXLInput.Listen(this);
  return result;
}

@wrapMethod(PlayerPuppet)
protected cb func OnDetach() -> Bool {
  let result: Bool = wrappedMethod();
  if IsDefined(this.m_radioXLKeys) {
    this.UnregisterInputListener(this.m_radioXLKeys);
    this.m_radioXLKeys = null;
  }
  return result;
}
