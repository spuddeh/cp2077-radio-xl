// ======================================================================================
// Mod Name: RadioXL
// Author: Spuddeh
// Description: Next, previous, and the automatic skip past a switched-off track. One call changes
//              the track: AudioSystem.RequestSongOnRadioStation(stationEvent, trackEvent).
//              Everything else here decides which track to name.
//
//              A RECEIVER REPORTS THE PLAYING TRACK AS A CNAME BUILT FROM THE TRACK'S
//              primaryLocKey, so the catalog's key is matched through NameToHash. The report
//              lags a request by a moment, so the key just asked for stands in as "current" until
//              the receiver catches up or a short window passes. Presses can outrun the reports,
//              so every key requested in the last two seconds is remembered, and a late report of
//              one of them is a request answered, not a song the station chose.
//
//              NEXT DRAWS FROM THE STATION'S OWN LIST. The engine keeps a remaining list per
//              station, draws from it, and refills it only when it is empty, so every song plays
//              once before any repeats. A requested song never leaves that list by itself, so the
//              deck reads the list through the plugin, draws among the songs in it that the player
//              has left on, and takes what it plays out of the list, counting a key press as a
//              pick toward the next ident. The automatic skip past a switched-off song draws and
//              consumes the same way without counting: the engine counted the song it skipped
//              past. When the list is empty, or holds nothing the player has left on, the draw is
//              among every song and the request refills the list first, the way the engine
//              refills it when it runs dry. There is no list of the deck's own.
//
//              PREVIOUS AND NEXT WALK A HISTORY WITH A CURSOR. Every song that played on the
//              station, by key or by the station itself, is on the history in order. Previous
//              moves the cursor back and plays that song; next moves it forward again through the
//              songs already seen, and only past the end draws a fresh one. A song the station
//              picks by itself while the cursor is back drops the forward part, the way a new page
//              does in a browser.
//
//              THE EMPTY-STATION RULE. A station whose tracks are ALL switched off ignores the
//              setting: a user press picks among the switched-off set, and the automatic skip
//              leaves the track alone. A station with one song left on is not that station - a
//              press there has nowhere to go and stays put. Streamer mode drops every track
//              flagged as not streaming-friendly, and the two Kerry USC songs stay hidden until
//              the quest fact that unlocks them is set, the same two filters the game applies to
//              its own picks.
// File Version: 1.2.0
// Credits: psiberx (Codeware)
// ======================================================================================

module RadioXL

// What the player is listening through, resolved fresh on every call. The vehicle receiver wins
// while the player is in a car with the radio on; otherwise the Radioport whenever it is on.
//
// THE METRO IS NOT A SPECIAL CASE. Its radio is the mounted `ncartMetroObject`'s vehicle receiver:
// the game switches the Radioport off on `MetroRide` and sends the radio key to the train, so the
// vehicle branch below serves it. No guard on `PocketRadio.m_isInMetro` belongs here.
public class RadioXLReceiver {
  public let vehicle: wref<VehicleObject>;
  public let pocket: wref<PocketRadio>;
  public let stationIndex: Int32;
  public let station: ref<RadioXLCatalogStation>;
  public let reported: CName;

  public func IsValid() -> Bool {
    return IsDefined(this.station);
  }
}

public class RadioXLDeck extends ScriptableService {
  // The keys requested in the last two seconds, oldest first; the newest is what counts as
  // playing until the receiver reports it.
  private let m_pending: array<Uint64>;
  private let m_pendingAt: Float;

  // The history of the current station, oldest first, capped; `m_cursor` is the song playing
  // now, as an index into it, or -1 when the history is empty.
  private let m_historyStation: CName;
  private let m_history: array<Int32>;
  private let m_cursor: Int32;

  // Set by `Draw` when the station's list had nothing to give, so the request that follows
  // refills it.
  private let m_refill: Bool;

  public final static func Get() -> ref<RadioXLDeck> {
    return GameInstance.GetScriptableServiceContainer()
      .GetService(n"RadioXL.RadioXLDeck") as RadioXLDeck;
  }

  // --- what is playing -----------------------------------------------------------------------

  public func Receiver(gi: GameInstance) -> ref<RadioXLReceiver> {
    let r = new RadioXLReceiver();
    r.stationIndex = -1;
    let player = GameInstance.GetPlayerSystem(gi).GetLocalPlayerMainGameObject() as PlayerPuppet;
    if !IsDefined(player) { return r; }
    let catalog = RadioXLCatalog.Get();
    if !IsDefined(catalog) || !catalog.IsBuilt() { return r; }
    let vehicle = player.GetMountedVehicle();
    let pocket = player.GetPocketRadio();
    if IsDefined(vehicle) && vehicle.IsRadioReceiverActive() {
      r.vehicle = vehicle;
      r.stationIndex = Cast<Int32>(vehicle.GetCurrentRadioIndex());
      r.reported = vehicle.GetRadioReceiverTrackName();
    } else if IsDefined(pocket) && pocket.IsActive() {
      r.pocket = pocket;
      r.stationIndex = pocket.GetStation();
      r.reported = pocket.GetTrackName();
    } else {
      return r;
    }
    if r.stationIndex < 0 { return r; }
    r.station = catalog.Station(RadioStationDataProvider.GetStationNameByIndex(r.stationIndex));
    return r;
  }

  // The index of the playing track in its station's list, or -1. A request made within the last
  // two seconds counts as playing even if the receiver still reports the old track.
  private func CurrentIndex(gi: GameInstance, r: ref<RadioXLReceiver>) -> Int32 {
    let catalog = RadioXLCatalog.Get();
    let now = this.Now(gi);
    let n: Int32 = ArraySize(this.m_pending);
    if n > 0 && now - this.m_pendingAt < 2.0 {
      let pending = catalog.IndexOf(r.station, this.m_pending[n - 1]);
      if pending >= 0 { return pending; }
    }
    ArrayClear(this.m_pending);
    return catalog.IndexOf(r.station, NameToHash(r.reported));
  }

  // --- the filters --------------------------------------------------------------------------

  private func IsStreamerMode(gi: GameInstance) -> Bool {
    let settings = GameInstance.GetSettingsSystem(gi);
    if !IsDefined(settings) { return false; }
    let variable = settings.GetVar(n"/audio/misc", n"StreamerMode") as ConfigVarBool;
    return IsDefined(variable) && variable.GetValue();
  }

  // The two Kerry USC songs, hidden by the game until the quest that unlocks them sets its fact.
  private func IsLockedByQuest(gi: GameInstance, track: ref<RadioXLCatalogTrack>) -> Bool {
    if track.key != 52893ul && track.key != 52892ul { return false; }
    return GameInstance.GetQuestsSystem(gi).GetFact(n"sq017_enable_kerry_usc_radio_songs") != 1;
  }

  // Whether the game would play this track at all, before the player's own switch is consulted.
  private func IsPlayable(gi: GameInstance, track: ref<RadioXLCatalogTrack>, streamer: Bool) -> Bool {
    let controls = RadioXLControls.Get();
    if streamer && IsDefined(controls) && controls.IsStreamerHidden(track.event) { return false; }
    return !this.IsLockedByQuest(gi, track);
  }

  // --- stepping -------------------------------------------------------------------------------

  // A key press. Previous moves the cursor back through the history; next moves it forward
  // again, and past the end draws a fresh song from the bag. With nothing enabled the draw is
  // among the switched-off set, so a station is never left with no way to skip.
  public func Step(gi: GameInstance, forward: Bool) -> Void {
    let r = this.Receiver(gi);
    if !r.IsValid() {
      RadioXLLog(s"song key: no station in the catalog (receiver index \(r.stationIndex))");
      return;
    }
    let count = ArraySize(r.station.tracks);
    if count < 2 { return; }
    this.KeepHistoryFor(r.station.name);
    let current = this.CurrentIndex(gi, r);
    let streamer = this.IsStreamerMode(gi);
    let target: Int32 = this.Seek(gi, r.station, current, streamer, forward);
    if target >= 0 {
      this.Play(gi, r, target, true, false);
      return;
    }
    if !forward {
      RadioXLLog(s"\(r.station.name): nothing before this in the history");
      return;
    }
    let picked: Int32 = this.Draw(gi, r.station, current, streamer, true);
    if picked < 0 {
      // Nothing else qualifies, and that is two different situations. The station may have one
      // song left on and it is the one already playing, in which case a press has nowhere to go;
      // or it may have none at all, which is the only case that draws among the switched-off
      // songs. Reading the first as the second sends the press to a song the player switched off,
      // and the automatic skip then takes it back half a second later - heard as a snippet.
      if this.PlayableCount(gi, r.station, streamer) > 0 {
        RadioXLLog(s"\(r.station.name): nothing else is switched on, staying put");
        return;
      }
      picked = this.Draw(gi, r.station, current, streamer, false);
    }
    if picked < 0 || picked == current { return; }
    this.Record(picked);
    this.Play(gi, r, picked, true, this.m_refill);
  }

  // A station key press. Moves the receiver one place along the dial, through the game's own
  // cycle, so the dial order and the skipped stations are honoured with no list of this file's
  // own. Tuning goes through the quick slots, the way My station does, so the in-car display
  // follows.
  public func StepStation(gi: GameInstance, forward: Bool) -> Void {
    let controls = RadioXLControls.Get();
    if !IsDefined(controls) { return; }
    let r = this.Receiver(gi);
    if r.stationIndex < 0 {
      RadioXLLog("station key: nothing is playing, or the station has no index");
      return;
    }
    if !IsDefined(r.vehicle) && !IsDefined(r.pocket) {
      RadioXLLog("station key: no receiver resolved");
      return;
    }
    // A station past the provider's count is one the game cannot name: a RadioExt station, which
    // plays through its own player. Its receiver is switched off by then, so this guard is rarely
    // reached; it stands for a station that is named but off the dial.
    if r.stationIndex >= RadioXLDial.EnumEnd() {
      RadioXLLog(s"radio is on station \(r.stationIndex), outside the dial - not stepped");
      return;
    }
    let player = GameInstance.GetPlayerSystem(gi).GetLocalPlayerMainGameObject() as PlayerPuppet;
    if !IsDefined(player) { return; }
    let picked: ERadioStationList = forward
      ? RadioStationDataProvider.GetNextStationTo(r.stationIndex)
      : RadioStationDataProvider.GetPreviousStationTo(r.stationIndex);
    // A station the player has set aside is stepped over. The walk is bounded by the size of the
    // dial, so setting every station aside leaves the receiver where it is rather than looping.
    let tried: Int32 = 0;
    let total: Int32 = RadioStationDataProvider.GetStationsCount();
    while controls.IsStationSkipped(RadioStationDataProvider.GetStationName(picked)) && tried < total {
      picked = forward
        ? RadioStationDataProvider.GetNextStationTo(EnumInt(picked))
        : RadioStationDataProvider.GetPreviousStationTo(EnumInt(picked));
      tried += 1;
    }
    if EnumInt(picked) == r.stationIndex {
      RadioXLLog("station key: every other station is set aside");
      return;
    }
    let position: Int32 = RadioStationDataProvider.GetRadioStationUIIndex(EnumInt(picked));
    player.GetQuickSlotsManager().SendRadioEvent(true, true, position);
    RadioXLLog(s"station stepped to \(RadioStationDataProvider.GetStationName(picked)) (enum \(EnumInt(picked)), dial \(position))");
  }

  // Puts the radio popup on screen for whatever is playing now. The controller's own show
  // method is private, so the way in is the song-changed event the game raises itself;
  // RadioXLPopup marks that event as this mod's, so it shows the popup without also being read
  // as a new song.
  public func ShowPopup(gi: GameInstance) -> Void {
    let player = GameInstance.GetPlayerSystem(gi).GetLocalPlayerMainGameObject() as PlayerPuppet;
    if !IsDefined(player) { return; }
    let popup = RadioXLPopup.Get();
    if !IsDefined(popup) { return; }
    let vehicle = player.GetMountedVehicle();
    if IsDefined(vehicle) && vehicle.IsRadioReceiverActive() {
      popup.Show(gi, vehicle.GetRadioReceiverTrackName());
      return;
    }
    let pocket = player.GetPocketRadio();
    if IsDefined(pocket) && pocket.IsActive() {
      popup.Show(gi, pocket.GetTrackName());
    }
  }

  // Switches the song that is playing off and moves on, so a song can be retired without opening
  // the panel and finding it among the rest.
  public func NeverAgain(gi: GameInstance) -> Void {
    let controls = RadioXLControls.Get();
    if !IsDefined(controls) { return; }
    let r = this.Receiver(gi);
    if !r.IsValid() { return; }
    let catalog = RadioXLCatalog.Get();
    let index: Int32 = catalog.IndexOf(r.station, NameToHash(r.reported));
    if index < 0 && catalog.Refresh(r.station.name) {
      index = catalog.IndexOf(r.station, NameToHash(r.reported));
    }
    if index < 0 {
      RadioXLLog("never again: the playing track is not in the catalog");
      return;
    }
    let track = r.station.tracks[index];
    if controls.SetSongState(track.event, RadioXL_SongOff()) {
      RadioXLConfig.Persist();
      RadioXLEvents.SongStateChanged(track.event, RadioXL_SongOff());
    }
    RadioXLLog(s"\(r.station.name): \(track.event) switched off from the key");
    // The key gives no other sign it worked, so the song's name goes on screen.
    RadioXLNotify.Line(gi, RadioXLText("RadioXL.noteNeverAgain") + " " + catalog.TitleOf(track));
    this.Step(gi, true);
  }

  // Tunes to the station held in My station, whether or not the automatic tuning is switched on:
  // a press is the player asking for it.
  public func JumpToMyStation(gi: GameInstance) -> Void {
    let memory = RadioXLMyStation.Get();
    let state = RadioXLState.Get();
    if !IsDefined(memory) || !IsDefined(state) { return; }
    if !IsNameValid(state.rememberStation) {
      RadioXLLog("my station key: no station is set");
      return;
    }
    let station: Int32 = memory.StationIndex();
    if station < 0 {
      RadioXLLog(s"my station key: \(state.rememberStation) is not installed");
      return;
    }
    this.Tune(gi, station, "my station key");
  }

  // Tunes the receiver that is playing to a station, by its enum value, through the quick slots so
  // the in-car display follows. False when nothing is playing or it is already there.
  public func Tune(gi: GameInstance, station: Int32, source: String) -> Bool {
    let player = GameInstance.GetPlayerSystem(gi).GetLocalPlayerMainGameObject() as PlayerPuppet;
    if !IsDefined(player) { return false; }
    // With no radio on, the event switches one on, as picking a station in the popup does.
    let r = this.Receiver(gi);
    let on: Bool = IsDefined(r.vehicle) || IsDefined(r.pocket);
    let name: CName = RadioStationDataProvider.GetStationName(IntEnum<ERadioStationList>(station));
    if on && r.stationIndex == station {
      RadioXLLog(s"\(source): already on \(name)");
      return false;
    }
    let position: Int32 = RadioStationDataProvider.GetRadioStationUIIndex(station);
    player.GetQuickSlotsManager().SendRadioEvent(true, true, position);
    RadioXLLog(s"\(source): tuned to \(name) (enum \(station), dial \(position))");
    return true;
  }

  // A named song on a named station, for the script API. It goes through the station's schedule
  // like a key press: out of the remaining list, counted toward the next ident, and onto the
  // history when the player is listening to that station. A song the player switched off, or one
  // the game would not play now, is refused.
  public func Request(gi: GameInstance, station: CName, event: CName) -> Bool {
    let catalog = RadioXLCatalog.Get();
    if !IsDefined(catalog) || !catalog.IsBuilt() { return false; }
    let s = catalog.Station(station);
    if !IsDefined(s) { return false; }
    let index: Int32 = this.IndexOfEvent(s, event);
    if index < 0 && catalog.Refresh(station) {
      index = this.IndexOfEvent(s, event);
    }
    if index < 0 || !this.CanPlay(gi, s.tracks[index]) { return false; }
    let r = this.Receiver(gi);
    if r.IsValid() && Equals(r.station.name, station) {
      this.KeepHistoryFor(station);
      this.Record(index);
      this.Play(gi, r, index, true, false);
      return true;
    }
    GameInstance.GetAudioSystem(gi).RequestSongOnRadioStation(station, event);
    RadioXL_StationConsume(station, event, true, false);
    this.Repeated(station, event, false);
    RadioXLLog(s"\(station): requested \(event) through the script API, no receiver on it");
    return true;
  }

  private func IndexOfEvent(station: ref<RadioXLCatalogStation>, event: CName) -> Int32 {
    let i: Int32 = 0;
    while i < ArraySize(station.tracks) {
      if Equals(station.tracks[i].event, event) { return i; }
      i += 1;
    }
    return -1;
  }

  // Whether the deck itself would play this song now: the game would play it, and the player has
  // not switched it off.
  public func CanPlay(gi: GameInstance, track: ref<RadioXLCatalogTrack>) -> Bool {
    if !IsDefined(track) { return false; }
    let controls = RadioXLControls.Get();
    if IsDefined(controls) && !controls.IsTrackEnabled(track.event) { return false; }
    return this.IsPlayable(gi, track, this.IsStreamerMode(gi));
  }

  public func IsPending(key: Uint64) -> Bool {
    return ArrayContains(this.m_pending, key);
  }

  // The songs played on the station the history belongs to, oldest first, and where the cursor is.
  public func HistoryStation() -> CName {
    return this.m_historyStation;
  }

  public func History() -> array<CName> {
    let out: array<CName>;
    let catalog = RadioXLCatalog.Get();
    let station = IsDefined(catalog) ? catalog.Station(this.m_historyStation) : null;
    if !IsDefined(station) { return out; }
    for index in this.m_history {
      if index >= 0 && index < ArraySize(station.tracks) { ArrayPush(out, station.tracks[index].event); }
    }
    return out;
  }

  public func HistoryCursor() -> Int32 {
    return this.m_cursor;
  }

  // The engine has just started `key` on the receiver. If the player switched that track off and
  // the station still has one enabled, move on. Called from the vehicle popup's song-changed
  // handler and from the Radioport poll.
  public func Arrived(gi: GameInstance, key: Uint64) -> Void {
    let controls = RadioXLControls.Get();
    if !IsDefined(controls) { return; }
    let r = this.Receiver(gi);
    if !r.IsValid() { return; }
    let catalog = RadioXLCatalog.Get();
    let index = catalog.IndexOf(r.station, key);
    if index < 0 && catalog.Refresh(r.station.name) {
      index = catalog.IndexOf(r.station, key);
    }
    if index < 0 { return; }
    // A request is answered by the receiver a moment later, and until then the game still
    // reports the old track. A second report of that old track is the lag, not a new arrival.
    // Reports come in the order the requests were made, so the newest request's report means
    // nothing older is still on its way; an older request's report is one overtaken by a newer
    // press, and is a request answered all the same.
    let requested: Bool = false;
    let n: Int32 = ArraySize(this.m_pending);
    if n > 0 {
      if key == this.m_pending[n - 1] {
        ArrayClear(this.m_pending);
        requested = true;
      } else if ArrayContains(this.m_pending, key) {
        ArrayRemove(this.m_pending, key);
        requested = true;
      } else if this.Now(gi) - this.m_pendingAt < 2.0 {
        return;
      }
    }
    this.KeepHistoryFor(r.station.name);
    if controls.IsTrackEnabled(r.station.tracks[index].event) {
      // A song the station picked by itself is a new page: it goes on the history at the cursor
      // and out of the bag. A requested one is already there.
      if !requested { this.Record(index); }
      return;
    }
    let picked = this.Draw(gi, r.station, index, this.IsStreamerMode(gi), true);
    if picked < 0 || picked == index { return; }
    RadioXLLog(s"\(r.station.name): \(r.station.tracks[index].event) is switched off, moving on");
    this.Record(picked);
    this.Play(gi, r, picked, false, this.m_refill);
  }

  // --- the history and the bag ------------------------------------------------------------------

  // A station change starts fresh; the history of another dial is worthless here.
  private func KeepHistoryFor(station: CName) -> Void {
    if Equals(station, this.m_historyStation) { return; }
    this.m_historyStation = station;
    ArrayClear(this.m_history);
    this.m_cursor = -1;
  }

  // A song is playing that was not reached by moving the cursor: it goes on the history after
  // the cursor, and the forward part is dropped.
  private func Record(index: Int32) -> Void {
    if this.m_cursor >= 0 && this.m_cursor < ArraySize(this.m_history) && this.m_history[this.m_cursor] == index {
      return;
    }
    while ArraySize(this.m_history) > this.m_cursor + 1 {
      ArrayErase(this.m_history, ArraySize(this.m_history) - 1);
    }
    ArrayPush(this.m_history, index);
    while ArraySize(this.m_history) > 32 { ArrayErase(this.m_history, 0); }
    this.m_cursor = ArraySize(this.m_history) - 1;
  }

  // The song the cursor lands on one step back or forward, skipping any it can no longer play;
  // -1 when the history has nothing that way. The cursor moves with the answer.
  private func Seek(gi: GameInstance, station: ref<RadioXLCatalogStation>, current: Int32, streamer: Bool, forward: Bool) -> Int32 {
    let controls = RadioXLControls.Get();
    let at: Int32 = this.m_cursor;
    while true {
      at += forward ? 1 : -1;
      if at < 0 || at >= ArraySize(this.m_history) { return -1; }
      let index: Int32 = this.m_history[at];
      if index != current && index < ArraySize(station.tracks)
        && this.IsPlayable(gi, station.tracks[index], streamer)
        && (!IsDefined(controls) || controls.IsTrackEnabled(station.tracks[index].event)) {
        this.m_cursor = at;
        return index;
      }
    }
    return -1;
  }

  // A fresh song, the way the station picks one: at random among the entries of the station's
  // own remaining list other than `current` that are playable and, when `enabledOnly`, switched
  // on. When the list is empty, or nothing in it qualifies, the pool is every such song and
  // `m_refill` is set so the request that follows refills the list, as the engine refills it when
  // it runs dry. Returns -1 when no other track qualifies at all.
  private func Draw(gi: GameInstance, station: ref<RadioXLCatalogStation>, current: Int32,
                    streamer: Bool, enabledOnly: Bool) -> Int32 {
    let controls = RadioXLControls.Get();
    let remaining: array<CName> = RadioXLRepeat.Remaining(station.name);
    let listed: Int32 = ArraySize(remaining);
    let unknown: Bool = false;
    let pool: array<Int32> = this.PoolFrom(gi, station, remaining, current, streamer, enabledOnly, controls, unknown);
    // A name the catalog does not know is a track the engine added since the catalog was built;
    // the catalog catches up and the pool is built again.
    if unknown && RadioXLCatalog.Get().Refresh(station.name) {
      pool = this.PoolFrom(gi, station, remaining, current, streamer, enabledOnly, controls, unknown);
    }
    this.m_refill = false;
    if ArraySize(pool) == 0 {
      this.m_refill = true;
      let count: Int32 = ArraySize(station.tracks);
      let i: Int32 = 0;
      while i < count {
        if this.Qualifies(gi, station, i, current, streamer, enabledOnly, controls) { ArrayPush(pool, i); }
        i += 1;
      }
    }
    let n: Int32 = ArraySize(pool);
    if n == 0 { return -1; }
    // RandRange's upper bound is exclusive, as the game's own scripts use it.
    let j: Int32 = RandRange(0, n);
    if j >= n { j = n - 1; }
    if this.m_refill {
      RadioXLLog(s"\(station.name): \(listed) on the station's list, nothing to play there; drawing from all \(n), the list refills");
    } else {
      RadioXLLog(s"\(station.name): drew from the station's list (\(n) of \(listed) qualify)");
    }
    return pool[j];
  }

  // The catalog indices of the named tracks that a draw may land on. `unknown` is set when a name
  // matched no catalog track.
  private func PoolFrom(gi: GameInstance, station: ref<RadioXLCatalogStation>, names: array<CName>, current: Int32,
                        streamer: Bool, enabledOnly: Bool, controls: ref<RadioXLControls>, out unknown: Bool) -> array<Int32> {
    let pool: array<Int32>;
    let count: Int32 = ArraySize(station.tracks);
    unknown = false;
    for event in names {
      let index: Int32 = 0;
      while index < count && NotEquals(station.tracks[index].event, event) { index += 1; }
      if index >= count {
        unknown = true;
      } else if this.Qualifies(gi, station, index, current, streamer, enabledOnly, controls) {
        ArrayPush(pool, index);
      }
    }
    return pool;
  }

  // Whether a draw may land on this track: not the one playing, one the game would play, and,
  // when `enabledOnly`, one the player has left on.
  private func Qualifies(gi: GameInstance, station: ref<RadioXLCatalogStation>, index: Int32, current: Int32,
                         streamer: Bool, enabledOnly: Bool, controls: ref<RadioXLControls>) -> Bool {
    if index == current { return false; }
    let track = station.tracks[index];
    if !this.IsPlayable(gi, track, streamer) { return false; }
    return !enabledOnly || !IsDefined(controls) || controls.IsTrackEnabled(track.event);
  }

  // The same check against whatever the receiver reports right now.
  public func ArrivedCurrent(gi: GameInstance) -> Void {
    let r = this.Receiver(gi);
    if !r.IsValid() || !IsNameValid(r.reported) { return; }
    this.Arrived(gi, NameToHash(r.reported));
  }

  // How many of the station's tracks the game would play and the player has left on. Zero is the
  // empty station, and it is the only number that changes what a key press does.
  private func PlayableCount(gi: GameInstance, station: ref<RadioXLCatalogStation>, streamer: Bool) -> Int32 {
    let controls = RadioXLControls.Get();
    if !IsDefined(controls) { return 0; }
    let count: Int32 = 0;
    let i: Int32 = 0;
    while i < ArraySize(station.tracks) {
      let track = station.tracks[i];
      if this.IsPlayable(gi, track, streamer) && controls.IsTrackEnabled(track.event) {
        count += 1;
      }
      i += 1;
    }
    return count;
  }

  // Requests the track and tells the station's schedule, so the song leaves the station's own
  // remaining list. A key press counts as a pick toward the next ident; the automatic skip does
  // not, because the engine counted the song it is skipping past.
  private func Play(gi: GameInstance, r: ref<RadioXLReceiver>, index: Int32, countPick: Bool, refill: Bool) -> Void {
    let track = r.station.tracks[index];
    GameInstance.GetAudioSystem(gi).RequestSongOnRadioStation(r.station.name, track.event);
    ArrayPush(this.m_pending, track.key);
    while ArraySize(this.m_pending) > 8 { ArrayErase(this.m_pending, 0); }
    this.m_pendingAt = this.Now(gi);
    let told: Int32 = RadioXL_StationConsume(r.station.name, track.event, countPick, refill);
    this.Repeated(r.station.name, track.event, refill);
    let note: String = "the station's list is out of reach";
    if told == 2 { note = "list refilled, then off it"; }
    if told == 1 { note = "off the station's list"; }
    if told == 0 { note = "not on the station's list"; }
    if told >= 0 && countPick { note += ", counted"; }
    RadioXLLog(s"\(r.station.name): requested track \(index) \(track.event) (\(note))");
  }

  // Repeat, when it is on for the station, moves to the song just asked for.
  private func Repeated(station: CName, event: CName, refill: Bool) -> Void {
    let repeat = RadioXLRepeat.Get();
    if IsDefined(repeat) { repeat.Played(station, event, refill); }
  }

  private func Now(gi: GameInstance) -> Float {
    return EngineTime.ToFloat(GameInstance.GetSimTime(gi));
  }
}
