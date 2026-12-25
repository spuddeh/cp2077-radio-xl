// ======================================================================================
// Mod Name: RadioXL
// Author: Spuddeh
// Description: Repeats one song on the station V is hearing. The engine picks a station's next song
//              from its remaining list, so while a song repeats that list holds the song alone and
//              the engine's own pick lands on it, with no cut and no other song heard. The list as it
//              stood is kept here and put back when repeat ends, so the songs already played this
//              cycle stay played. While repeat is on, every reader and writer of that station's
//              remaining list goes through Remaining and SetRemaining here.
//              Repeat follows a song the player picks on the same station, and ends when the radio
//              moves to another station, when a shard is slotted and at a load. It is never saved.
// File Version: 1.2.0
// ======================================================================================

module RadioXL

public class RadioXLRepeatTick extends DelayCallback {
  public let repeat: wref<RadioXLRepeat>;
  public let generation: Int32;

  public func Call() -> Void {
    if IsDefined(this.repeat) { this.repeat.Tick(this.generation); }
  }
}

public class RadioXLRepeat extends ScriptableService {
  // The station and song repeating; None when repeat is off.
  private let m_station: CName;
  private let m_song: CName;
  // The station's remaining list without repeat.
  private let m_kept: array<CName>;
  // Retires the tick chain of an earlier repeat.
  private let m_generation: Int32;

  public final static func Get() -> ref<RadioXLRepeat> {
    return GameInstance.GetScriptableServiceContainer()
      .GetService(n"RadioXL.RadioXLRepeat") as RadioXLRepeat;
  }

  private cb func OnLoad() {
    let cs = GameInstance.GetCallbackSystem();
    cs.RegisterCallback(n"Session/Ready", this, n"OnSessionReady");
    cs.RegisterCallback(n"RadioXL/StationChanged", this, n"OnStationChanged");
    cs.RegisterCallback(n"RadioXL/SongChanged", this, n"OnSongChanged");
  }

  // The audio system outlives a load, so the list is put back here too.
  private cb func OnSessionReady(event: ref<GameSessionEvent>) {
    this.Stop();
  }

  private cb func OnStationChanged(e: ref<RadioXLStationChangedEvent>) {
    if this.IsOn() && NotEquals(e.Station(), this.m_station) { this.Stop(); }
  }

  // A song that started by another route than the deck, such as a pick made just as repeat came on.
  private cb func OnSongChanged(e: ref<RadioXLSongChangedEvent>) {
    if !this.Holds(e.Station()) || Equals(e.Track(), this.m_song) || e.Requested() { return; }
    this.Played(e.Station(), e.Track(), false);
  }

  // Stops repeat when V hears another station. RadioXL/StationChanged comes from a poll in game time, which
  // an open radio popup slows, so whatever shows or toggles repeat checks here first.
  public func Follow() -> Void {
    if !this.IsOn() { return; }
    let heard: CName = RadioXLAPI.CurrentStation();
    if IsNameValid(heard) && NotEquals(heard, this.m_station) { this.Stop(); }
  }

  public func IsOn() -> Bool {
    return IsNameValid(this.m_station);
  }

  public func Holds(station: CName) -> Bool {
    return this.IsOn() && Equals(station, this.m_station);
  }

  // Whether a song that can repeat is playing. A stream never ends, so it has nothing to repeat.
  public func CanRepeat() -> Bool {
    return IsNameValid(RadioXLAPI.CurrentTrack()) && !RadioXLAPI.IsStreamStation(RadioXLAPI.CurrentStation());
  }

  // On for the song playing, or off. False when there is nothing to repeat.
  public func Toggle() -> Bool {
    this.Follow();
    if this.IsOn() {
      this.Stop();
      return true;
    }
    if !this.CanRepeat() { return false; }
    this.m_station = RadioXLAPI.CurrentStation();
    this.m_song = RadioXLAPI.CurrentTrack();
    this.m_kept = RadioXL_StationRemaining(this.m_station);
    this.Hold();
    this.m_generation += 1;
    this.Schedule();
    RadioXLLog(s"repeat: \(this.m_song) on \(this.m_station)");
    return true;
  }

  // The key: the same, with a line on screen, since the key gives no other sign.
  public func Key(gi: GameInstance) -> Void {
    if !this.Toggle() { return; }
    if !this.IsOn() {
      RadioXLNotify.Line(gi, RadioXLText("RadioXL.noteRepeatOff"));
      return;
    }
    RadioXLNotify.Line(gi, RadioXLText("RadioXL.noteRepeatOn") + " " + RadioXLAPI.TrackTitle(this.m_song));
  }

  public func Stop() -> Void {
    if !this.IsOn() { return; }
    let station: CName = this.m_station;
    this.m_station = n"None";
    this.m_song = n"None";
    this.m_generation += 1;
    RadioXL_StationSetRemaining(station, this.m_kept);
    ArrayClear(this.m_kept);
    RadioXLLog(s"repeat: off, \(station) picks its own songs again");
  }

  // A song was asked for on the station: it is the one that repeats now. `refill` as RadioXL_StationConsume.
  public func Played(station: CName, song: CName, refill: Bool) -> Void {
    if !this.Holds(station) { return; }
    if refill { this.m_kept = RadioXL_StationTracks(station); }
    ArrayRemove(this.m_kept, song);
    this.m_song = song;
    this.Hold();
  }

  // The station's remaining list as it is without repeat.
  public final static func Remaining(station: CName) -> array<CName> {
    let self = RadioXLRepeat.Get();
    return IsDefined(self) && self.Holds(station) ? self.m_kept : RadioXL_StationRemaining(station);
  }

  public final static func SetRemaining(station: CName, songs: array<CName>) -> Void {
    let self = RadioXLRepeat.Get();
    if IsDefined(self) && self.Holds(station) {
      self.m_kept = songs;
      return;
    }
    RadioXL_StationSetRemaining(station, songs);
  }

  // The engine takes the song off the list as it starts it again, and no event reports a song that
  // follows itself, so the list is checked every second.
  public func Tick(generation: Int32) -> Void {
    if generation != this.m_generation { return; }
    this.Follow();
    if !this.IsOn() { return; }
    let listed: array<CName> = RadioXL_StationRemaining(this.m_station);
    if ArraySize(listed) != 1 || NotEquals(listed[0], this.m_song) { this.Hold(); }
    this.Schedule();
  }

  private func Hold() -> Void {
    let only: array<CName>;
    ArrayPush(only, this.m_song);
    RadioXL_StationSetRemaining(this.m_station, only);
  }

  private func Schedule() -> Void {
    let tick = new RadioXLRepeatTick();
    tick.repeat = this;
    tick.generation = this.m_generation;
    GameInstance.GetDelaySystem(GetGameInstance()).DelayCallback(tick, 1.0, false);
  }
}
