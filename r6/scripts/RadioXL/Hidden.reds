// ======================================================================================
// Mod Name: RadioXL
// Author: Spuddeh
// Description: Hidden stations, which never play. The switch is per station, in the Stations tab and
//              in the script API. The station list, the dial walk, the random picks and the traffic
//              lists each leave a hidden station out; this file holds the check they share, swaps it
//              out of world radios and jukeboxes, and moves a radio that lands on one anyway
//              (the car's own station keys, a save, a quest).
// File Version: 1.2.0
// ======================================================================================

module RadioXL

public abstract class RadioXLHidden {

  public final static func IsHiddenName(station: CName) -> Bool {
    let controls = RadioXLControls.Get();
    return IsDefined(controls) && IsNameValid(station) && controls.IsStationHidden(station);
  }

  // A shards-only station: its manifest gives its songs to shards and All songs, and no radio tunes it.
  public final static func IsShardsOnly(station: CName) -> Bool {
    return IsNameValid(station) && RadioXL_StationShardsOnly(station);
  }

  // No radio plays the station: the player hid it, or it is shards-only. A hidden station's songs leave
  // the shards as well; a shards-only station's songs are there to be played from them.
  public final static func IsOffDial(station: CName) -> Bool {
    return RadioXLHidden.IsHiddenName(station) || RadioXLHidden.IsShardsOnly(station);
  }

  public final static func IsHidden(station: Int32) -> Bool {
    return RadioXLHidden.IsOffDial(RadioStationDataProvider.GetStationName(IntEnum<ERadioStationList>(station)));
  }

  // The first station along the dial from `station`, in the direction given, that is not hidden;
  // `station` itself when every other one is.
  public final static func Visible(station: Int32, forward: Bool) -> Int32 {
    if !RadioXLHidden.IsHidden(station) { return station; }
    let total: Int32 = RadioXLDial.Total();
    let at: Int32 = station;
    let tried: Int32 = 0;
    while tried < total {
      at = EnumInt(forward ? RadioStationDataProvider.GetNextStationTo(at) : RadioStationDataProvider.GetPreviousStationTo(at));
      if !RadioXLHidden.IsHidden(at) { return at; }
      tried += 1;
    }
    return station;
  }

  // The switch changed. `announce` is false while RCF restores saved values at load.
  public final static func Changed(station: CName, hidden: Bool, announce: Bool) -> Void {
    let traffic = RadioXLTraffic.Get();
    if IsDefined(traffic) { traffic.Refresh(); }
    let shards = RadioXLShards.Get();
    if IsDefined(shards) { shards.HiddenChanged(); }
    if !announce { return; }
    RadioXLEvents.StationHiddenChanged(station, hidden);
    if hidden {
      let radios = RadioXLWorldRadios.Get();
      if IsDefined(radios) { radios.Refresh(); }
      let gi: GameInstance = GetGameInstance();
      let deck = RadioXLDeck.Get();
      let r = IsDefined(deck) ? deck.Receiver(gi) : null;
      let chosen = RadioXLChosen.Get();
      let questOwned: Bool = IsDefined(chosen) && chosen.IsQuestStation(station);
      if IsDefined(r) && IsDefined(r.station) && Equals(r.station.name, station) && !questOwned {
        RadioXLLog(s"hidden: \(station) is playing, moving to the next station");
        deck.StepStation(gi, true);
      }
    }
  }

  // A receiver has just tuned to `station`. On a hidden one it moves on, in the direction it came
  // from when the step was to a neighbour on the dial, else forwards.
  public final static func LeaveIfHidden(gi: GameInstance, station: CName, previous: CName) -> Void {
    let chosen = RadioXLChosen.Get();
    if IsDefined(chosen) && chosen.KeepsQuestStation(station) { return; }
    if !RadioXLHidden.IsOffDial(station) { return; }
    let deck = RadioXLDeck.Get();
    if !IsDefined(deck) { return; }
    let total: Int32 = RadioXLDial.Total();
    let now: Int32 = RadioXLHidden.Position(station);
    let was: Int32 = RadioXLHidden.Position(previous);
    let forward: Bool = !(now >= 0 && was >= 0 && total > 0 && was == (now + 1) % total);
    RadioXLLog(s"hidden: a radio tuned to \(station), moving \(forward ? "forwards" : "backwards")");
    deck.StepStation(gi, forward);
  }

  private final static func Position(station: CName) -> Int32 {
    if !IsNameValid(station) { return -1; }
    let total: Int32 = RadioXLDial.Total();
    let position: Int32 = 0;
    while position < total {
      if Equals(RadioStationDataProvider.GetStationName(RadioStationDataProvider.GetRadioStationByUIIndex(position)), station) {
        return position;
      }
      position += 1;
    }
    return -1;
  }
}

// A lift's speaker is left alone: it plays the music its building was set up with, which happens to be a
// station, and is not a radio the player tunes.

// The world radios and jukeboxes in the world, kept as each attaches, so a station hidden while one
// plays it moves that device at once rather than the next time it starts to play.
public class RadioXLWorldRadios extends ScriptableService {
  private let m_radios: array<wref<RadioControllerPS>>;
  private let m_jukeboxes: array<wref<JukeboxControllerPS>>;
  // The world radios a quest last tuned. Kept here and never as a field on the device: World Builder
  // exports every field of a device's state, and WolvenKit refuses one the game does not have.
  private let m_questTuned: array<wref<RadioControllerPS>>;

  public final static func Get() -> ref<RadioXLWorldRadios> {
    return GameInstance.GetScriptableServiceContainer()
      .GetService(n"RadioXL.RadioXLWorldRadios") as RadioXLWorldRadios;
  }

  public func Seen(radio: ref<RadioControllerPS>) -> Void {
    let i: Int32 = 0;
    while i < ArraySize(this.m_radios) {
      if !IsDefined(this.m_radios[i]) {
        ArrayErase(this.m_radios, i);
      } else {
        if this.m_radios[i] == radio { return; }
        i += 1;
      }
    }
    ArrayPush(this.m_radios, radio);
  }

  public func SeenJukebox(jukebox: ref<JukeboxControllerPS>) -> Void {
    let i: Int32 = 0;
    while i < ArraySize(this.m_jukeboxes) {
      if !IsDefined(this.m_jukeboxes[i]) {
        ArrayErase(this.m_jukeboxes, i);
      } else {
        if this.m_jukeboxes[i] == jukebox { return; }
        i += 1;
      }
    }
    ArrayPush(this.m_jukeboxes, jukebox);
  }

  public func SetQuestTuned(radio: ref<RadioControllerPS>, tuned: Bool) -> Void {
    if !IsDefined(radio) { return; }
    let i: Int32 = 0;
    while i < ArraySize(this.m_questTuned) {
      if !IsDefined(this.m_questTuned[i]) || this.m_questTuned[i] == radio {
        ArrayErase(this.m_questTuned, i);
      } else {
        i += 1;
      }
    }
    if tuned { ArrayPush(this.m_questTuned, radio); }
  }

  public func IsQuestTuned(radio: ref<RadioControllerPS>) -> Bool {
    for tuned in this.m_questTuned {
      if IsDefined(tuned) && tuned == radio { return true; }
    }
    return false;
  }

  // Reading a device's station moves it off a hidden one.
  public func Refresh() -> Void {
    let radios: array<wref<RadioControllerPS>> = this.m_radios;
    for radio in radios {
      if IsDefined(radio) { radio.GetActiveRadioStation(); }
    }
    let jukeboxes: array<wref<JukeboxControllerPS>> = this.m_jukeboxes;
    for jukebox in jukeboxes {
      if IsDefined(jukebox) { jukebox.GetRadioStationEventName(); }
    }
  }
}

@wrapMethod(RadioControllerPS)
protected func GameAttached() -> Void {
  wrappedMethod();
  let radios = RadioXLWorldRadios.Get();
  if IsDefined(radios) { radios.Seen(this); }
}

@wrapMethod(JukeboxControllerPS)
protected func GameAttached() -> Void {
  wrappedMethod();
  let radios = RadioXLWorldRadios.Get();
  if IsDefined(radios) { radios.SeenJukebox(this); }
}

// A world radio's station, read whenever it plays or draws: a hidden one is replaced by the next
// station along the dial, as the radio's own next-station does it: the station, the name its screen
// shows, and, while it is on, the radio plays the new station and redraws its screen.
@wrapMethod(RadioControllerPS)
public final func GetActiveRadioStation() -> ERadioStationList {
  let station: ERadioStationList = wrappedMethod();
  let radios = RadioXLWorldRadios.Get();
  if IsDefined(radios) { radios.Seen(this); }
  // A station a quest set, or the one the radio was placed with, is left alone.
  let questTuned: Bool = IsDefined(radios) && radios.IsQuestTuned(this);
  if questTuned || (!this.m_radioSetup.m_randomizeStartingStation && Equals(station, this.m_radioSetup.m_startingStation)) {
    return station;
  }
  let visible: Int32 = RadioXLHidden.Visible(EnumInt(station), true);
  if visible == EnumInt(station) { return station; }
  let moved: ERadioStationList = IntEnum<ERadioStationList>(visible);
  this.m_activeStation = visible;
  this.m_activeChannelName = RadioStationDataProvider.GetChannelName(moved);
  if this.IsON() { this.QueueEntityEvent(this.GetMyEntityID(), new QuestSetChannel()); }
  return moved;
}

@wrapMethod(JukeboxControllerPS)
public final func GetRadioStationEventName() -> CName {
  let radios = RadioXLWorldRadios.Get();
  if IsDefined(radios) { radios.SeenJukebox(this); }
  // The station the jukebox was placed with is left alone.
  if !this.m_jukeboxSetup.m_randomizeStartingStation && this.m_activeStation == EnumInt(this.m_jukeboxSetup.m_startingStation) {
    return wrappedMethod();
  }
  let visible: Int32 = RadioXLHidden.Visible(this.m_activeStation, true);
  if visible != this.m_activeStation {
    // As the jukebox's own next-station: the station, then, while it plays, the jukebox plays it.
    this.m_activeStation = visible;
    if this.IsPlaying() { this.QueueEntityEvent(this.GetMyEntityID(), new NextStation()); }
  }
  return wrappedMethod();
}

// --- stations chosen on purpose ------------------------------------------------------------------
// The rule covers what the player tunes and what a random pick lands on. A station a quest sets plays
// even when hidden: on the player's radios until they change station, on a world radio until the player
// steps it.

public class RadioXLChosen extends ScriptableService {
  // The station a quest last tuned the player's radios to.
  private let m_quest: CName;
  // The station the player last chose, and when: a VehicleRadioEvent that matches it is the player's.
  private let m_player: Int32;
  private let m_playerAt: Float;

  public final static func Get() -> ref<RadioXLChosen> {
    return GameInstance.GetScriptableServiceContainer()
      .GetService(n"RadioXL.RadioXLChosen") as RadioXLChosen;
  }

  private cb func OnLoad() {
    this.m_player = -1;
  }

  private final static func Now() -> Float {
    return EngineTime.ToFloat(GameInstance.GetEngineTime(GetGameInstance()));
  }

  public func PlayerTuned(station: Int32) -> Void {
    this.m_player = station;
    this.m_playerAt = RadioXLChosen.Now();
    this.m_quest = n"None";
  }

  // A VehicleRadioEvent that sets a station, from the player's choice or from a quest.
  public func Tuned(station: Int32) -> Void {
    if station < 0 { return; }
    if station == this.m_player && RadioXLChosen.Now() - this.m_playerAt < 1.0 { return; }
    this.m_quest = RadioStationDataProvider.GetStationName(IntEnum<ERadioStationList>(station));
    RadioXLLog(s"hidden: a quest tuned the radio to \(this.m_quest); it plays even when hidden");
  }

  public func IsQuestStation(station: CName) -> Bool {
    return IsNameValid(this.m_quest) && Equals(this.m_quest, station);
  }

  // The player's radio is on this station now: true when it is the quest's, else the quest's claim ends.
  public func KeepsQuestStation(station: CName) -> Bool {
    if this.IsQuestStation(station) { return true; }
    this.m_quest = n"None";
    return false;
  }
}

@wrapMethod(QuickSlotsManager)
public final func SendRadioEvent(toggle: Bool, setStation: Bool, stationIndex: Int32) -> Void {
  let chosen = RadioXLChosen.Get();
  if setStation && stationIndex >= 0 && IsDefined(chosen) {
    chosen.PlayerTuned(EnumInt(RadioStationDataProvider.GetRadioStationByUIIndex(stationIndex)));
  }
  wrappedMethod(toggle, setStation, stationIndex);
}

@wrapMethod(VehicleComponent)
protected cb func OnVehicleRadioEvent(evt: ref<VehicleRadioEvent>) -> Bool {
  let chosen = RadioXLChosen.Get();
  if evt.setStation && IsDefined(chosen) { chosen.Tuned(evt.station); }
  return wrappedMethod(evt);
}

@wrapMethod(PocketRadio)
public final func HandleVehicleRadioEvent(evt: ref<VehicleRadioEvent>) -> Void {
  let chosen = RadioXLChosen.Get();
  if evt.setStation && IsDefined(chosen) { chosen.Tuned(evt.station); }
  wrappedMethod(evt);
}

@wrapMethod(MediaDeviceControllerPS)
public final func OnQuestSetChannel(evt: ref<QuestSetChannel>) -> EntityNotificationType {
  let radios = RadioXLWorldRadios.Get();
  if IsDefined(radios) { radios.SetQuestTuned(this as RadioControllerPS, true); }
  return wrappedMethod(evt);
}

@wrapMethod(RadioControllerPS)
public func OnQuestDefaultStation(evt: ref<QuestDefaultStation>) -> EntityNotificationType {
  let radios = RadioXLWorldRadios.Get();
  if IsDefined(radios) { radios.SetQuestTuned(this, true); }
  return wrappedMethod(evt);
}

@wrapMethod(RadioControllerPS)
public func OnNextStation(evt: ref<NextStation>) -> EntityNotificationType {
  let radios = RadioXLWorldRadios.Get();
  if IsDefined(radios) { radios.SetQuestTuned(this, false); }
  return wrappedMethod(evt);
}

@wrapMethod(RadioControllerPS)
public func OnPreviousStation(evt: ref<PreviousStation>) -> EntityNotificationType {
  let radios = RadioXLWorldRadios.Get();
  if IsDefined(radios) { radios.SetQuestTuned(this, false); }
  return wrappedMethod(evt);
}
