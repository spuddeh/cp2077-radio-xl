// ======================================================================================
// Mod Name: RadioXL
// Author: Spuddeh
// Description: Builds each declared station out of the engine's own radio systems.
// File Version: 1.2.0
// Credits: RED4ext by WopsS. AudioXL by DigitalVixen.
// ======================================================================================

module RadioXL

@if(ModuleExists("RedLogger"))
import RedLogger.*

@if(ModuleExists("RedLogger"))
public func RadioXLLog(msg: String) -> Void {
  RedLog.Append("RadioXL", msg);
}

@if(!ModuleExists("RedLogger"))
public func RadioXLLog(msg: String) -> Void {}

// **A declared duration must sit BELOW the decoded length, and an exact one does not.** The engine
// posts a slot's track again when the voice ends while that slot is still current, so a duration at
// or above the real length loses that race about half the time: the row holds a 32-bit float whose
// step is 15 microseconds at three minutes, and the rounding decides the sign. Measured on two
// tracks four microseconds either side of their own length - the one rounded up played twice, the
// one rounded down played once.
//
// A station that under-declares does not run the race at all: the slot ends first and the engine
// waits for the voice, so the margin costs no audio. Vanilla is built that way, and by far more -
// `mus_radio_12_afterlife` declares 166 s for 169.7 s.
//
// **What caps the margin is that the station clock free-runs.** A slot shorter than its track
// advances the clock a little further than one slot per post, and the excess accumulates until a
// slot is passed over and its track goes unplayed. Half a second is 33,000 times the float step and
// reaches that point about once in 450 tracks.
public func RadioXLScheduleMargin() -> Float {
  return 0.5;
}

// **A station's level belongs on its send, not in its samples**, so a track registered against this
// framework's own type is handed to AudioXL untouched. The game's `mod_sfx_radio` object has no send
// this framework can set, and its own reaches a world device 3 to 7 dB hotter than any vanilla
// station, so a full-scale sample wraps there. This is the trim that path needs, measured: -5 dB
// lands both of its sends inside the vanilla range.
//
// It MULTIPLIES the station's and the track's own gains rather than replacing them, so a manifest
// that asks for a level gets the same relative result whichever type carries the sound.
public func RadioXLFallbackTrim() -> Float {
  return 0.56;
}

// Supplied by the plugin, which reads the station manifests. The list is declared once, in the
// manifest, and read from here - never restated in script.
public native func RadioXL_StationCount() -> Int32;
public native func RadioXL_SlotEnum(slot: Int32) -> Int32;
public native func RadioXL_EnumSlot(station: Int32) -> Int32;
public native func RadioXL_EnumEnd() -> Int32;
public native func RadioXL_VanillaCount() -> Int32;
public native func RadioXL_DialPosition(index: Int32) -> Int32;
public native func RadioXL_DialStation(index: Int32) -> Int32;
public native func RadioXL_StationName(index: Int32) -> CName;
public native func RadioXL_StationKey(index: Int32) -> CName;
public native func RadioXL_StationDisplayName(index: Int32) -> String;
public native func RadioXL_StationIcon(index: Int32) -> String;
public native func RadioXL_StationAtlas(index: Int32) -> String;
public native func RadioXL_StationNews(index: Int32) -> Bool;
public native func RadioXL_StationShardsOnly(station: CName) -> Bool;
public native func RadioXL_StationGain(index: Int32) -> Float;
public native func RadioXL_StationTrackGain(index: Int32, track: Int32) -> Float;
public native func RadioXL_StationTrackCount(index: Int32) -> Int32;
public native func RadioXL_StationTrack(index: Int32, track: Int32) -> CName;
// The name the track carried when names were positions (`<station>_NN`), for moving stored settings.
public native func RadioXL_StationTrackLegacy(index: Int32, track: Int32) -> CName;
public native func RadioXL_StationTrackKey(index: Int32, track: Int32) -> CName;
public native func RadioXL_StationTrackFile(index: Int32, track: Int32) -> String;
public native func RadioXL_StationTrackTitle(index: Int32, track: Int32) -> String;
public native func RadioXL_StationTrackIsIdent(index: Int32, track: Int32) -> Bool;
public native func RadioXL_StationTrackDuration(index: Int32, track: Int32) -> Float;
public native func RadioXL_StationKeyHash(index: Int32) -> Uint64;
public native func RadioXL_StationTrackKeyHash(index: Int32, track: Int32) -> Uint64;
public native func RadioXL_StationKeyHash64(index: Int32) -> Uint64;
// The text the game shows for a key from now on, in place of its loaded row; empty text restores the row.
public native func RadioXL_SetText(key: String, text: String) -> Bool;
public native func RadioXL_StationTrackKeyHash64(index: Int32, track: Int32) -> Uint64;
// The station's own schedule, by station and track NAME, vanilla stations included. Remaining is
// the tracks not yet picked this cycle, empty when the plugin cannot see the station; Consume
// takes a track out of that list and, when `countPick` is set, counts it toward the next ident;
// `refill` first refills the list with every track, as the engine does when it runs dry. 2 refilled
// and erased, 1 erased, 0 known but not in the list (the pick still counts), -1 unknown.
public native func RadioXL_StationRemaining(station: CName) -> array<CName>;
// The station's live track list, which a quest can grow during a session; the cooked resource the
// catalog reads is a snapshot. Empty when the plugin cannot see the station.
public native func RadioXL_StationTracks(station: CName) -> array<CName>;
public native func RadioXL_StationConsume(station: CName, track: CName, countPick: Bool, refill: Bool) -> Int32;
// Replaces the station's remaining list with these tracks, in order, and zeroes its pick counter; an
// empty array clears it, so the engine refills from the whole track list on its next pick. The
// number of entries written, or -1 when the station is not in the manager.
public native func RadioXL_StationSetRemaining(station: CName, tracks: array<CName>) -> Int32;
// The shard slot's custom-station index, or -1 when the roster is not patched.
public native func RadioXL_ShardSlot() -> Int32;

// The shard slot's station name, or None when there is no slot.
public func RadioXLShardName() -> CName {
  let slot: Int32 = RadioXL_ShardSlot();
  return slot < 0 ? n"" : RadioXL_StationName(slot);
}

public func RadioXLIsShard(station: CName) -> Bool {
  let shard: CName = RadioXLShardName();
  return IsNameValid(shard) && Equals(station, shard);
}
// A switch in Wwise's mix: 0 combat music, 1 police music, 2 voices, 3 H10's building music, 4 gameplay menus,
// 5 the pause menu, 6 wheels and popups. `mute`
// true is the game's own behaviour. False when the plugin could not reach the mix.
public native func RadioXL_SetMixSwitch(which: Int32, mute: Bool) -> Bool;
public native func RadioXL_SetMixBoost(db: Float) -> Bool;
public native func RadioXL_SetPauseMenuOpen(open: Bool) -> Bool;
public native func RadioXL_SetEqEnabled(on: Bool) -> Bool;
public native func RadioXL_SetEqBand(band: Int32, db: Float) -> Bool;
public native func RadioXL_SetProcessing(stage: Int32, on: Bool) -> Bool;
public native func RadioXL_SetProcessingValue(stage: Int32, which: Int32, db: Float) -> Bool;
public native func RadioXL_EqPresetCount() -> Int32;
public native func RadioXL_EqPresetName(index: Int32) -> String;
public native func RadioXL_EqPresetBand(index: Int32, band: Int32) -> Float;
// A new preset file from nine band gains; the new preset's index, or -1 a name a preset cannot have,
// -2 the name is taken, -3 the file could not be written.
public native func RadioXL_SavePreset(name: String, bands: array<Int32>) -> Int32;
// For the script API. Frequency takes the ERadioStationList value, vanilla or custom; the others a
// custom station's index. Description falls back to the manifest's plain text, then its `en-us`
// text. Position is seconds since the station's current slot began, negative when unreadable.
public native func RadioXL_Frequency(station: Int32) -> Float;
public native func RadioXL_StationSource(index: Int32) -> String;
public native func RadioXL_StationDescription(index: Int32, language: String) -> String;
public native func RadioXL_StationExtension(index: Int32, mod: String) -> String;
public native func RadioXL_StationPosition(station: CName) -> Float;

// A station is assembled out of the systems the game already has, in this order:
//
//   identity      its CName in the engine roster              the plugin, at load
//   length        each track's duration, from its file        the plugin, at load
//   schedule      an event row per track, with that length    RegisterEventRows, from OnLoad
//   membership    its name in radioStations                   Register, as the metadata loads
//   content       an audioRadioStationMetadata with tracks    Register, as the metadata loads
//   titles        an audioRadioTrack row per track            Register, as the metadata loads
//   text          onscreens entries for the name and titles   RegisterText, as the file loads
//   audio         AudioXL registers each track's file         RegisterAudio, whenever AudioXL can
//
// **The first seven are in place before the engine reads the resource they belong to, and nothing
// may delay them.** The engine builds its station set once, as those resources load. A station whose
// membership or event rows arrive afterwards is never constructed: its data is present, every log
// line reads as success, and every receiver is silent. The event rows go to AudioXL from OnLoad,
// which adds them to the engine's own table when it reads eventsmetadata.json; the rest are written
// from Resource/Load. Only the audio registration may wait, because AudioXL takes it whenever it is
// ready and the engine resolves the sound at play time.
// **Never write from a ResourceToken callback, or push into eventsmetadata.json** (MAINTAINING.md 5).
//
// **Every label the game shows is a localization KEY, never the text.** The name table the plugin
// patches holds one, and so does every audioRadioTrack. A station's key is minted here and the text
// registered against it, so the UI resolves a custom station exactly as it resolves a vanilla one.
// Raw text in those slots is what makes a label vanish and the station selector match nothing.

// AudioXL takes a registration only once the engine's audio system exists. This carries the retry.
public class RadioXLPoll extends DelayCallback {
  public let service: wref<RadioXLService>;

  public func Call() -> Void {
    if IsDefined(this.service) {
      this.service.Poll();
    }
  }
}

// A row AudioXL queued gets its level trim on a later pass. This carries that retry.
public class RadioXLGainPoll extends DelayCallback {
  public let service: wref<RadioXLService>;

  public func Call() -> Void {
    if IsDefined(this.service) {
      this.service.ApplyGains();
    }
  }
}

public class RadioXLService extends ScriptableService {

  private let m_eventsToken: ref<ResourceToken>;
  private let m_audioDone: Bool;
  private let m_cookedDone: Bool;
  private let m_textDone: Bool;
  private let m_polls: Int32;
  private let m_gainPending: Bool;
  private let m_gainPolls: Int32;
  private let m_ownType: Bool;
  private let m_refused: array<CName>;
  private let m_events: ref<audioAudioEventArray>;

  public final static func Get() -> ref<RadioXLService> {
    return GameInstance.GetScriptableServiceContainer()
      .GetService(n"RadioXL.RadioXLService") as RadioXLService;
  }

  // Whether AudioXL refused this track's registration.
  public func IsRefused(event: CName) -> Bool {
    return ArrayContains(this.m_refused, event);
  }

  public func IsAudioDone() -> Bool {
    return this.m_audioDone;
  }

  // The length the audio event table schedules a track against, vanilla tracks included; 0 when
  // the table was not seen or has no row for it. A vanilla row is a little under the song.
  public func EventDuration(event: CName) -> Float {
    let events = this.Events();
    if !IsDefined(events) { return 0.0; }
    for row in events.events {
      if Equals(row.redId, event) { return row.maxDuration; }
    }
    return 0.0;
  }

  private cb func OnLoad() {
    let cb = GameInstance.GetCallbackSystem();

    cb.RegisterCallback(n"Resource/Load", this, n"OnCookedMetadata")
      .AddTarget(ResourceTarget.Path(r"base\\sound\\metadata\\cooked_metadata.audio_metadata"));
    cb.RegisterCallback(n"Resource/Load", this, n"OnEventsMetadata")
      .AddTarget(ResourceTarget.Path(r"base\\sound\\event\\eventsmetadata.json"));
    cb.RegisterCallback(n"Resource/Load", this, n"OnOnScreens")
      .AddTarget(ResourceTarget.Path(r"base\\localization\\en-us\\onscreens\\onscreens.json"));

    // The same registration through AudioXL, for a load that finished before this listener existed.
    RadioXLAudio.RegisterStationPatcher();

    // There is no DelaySystem before a session exists, so the retry cannot run on a timer alone.
    // A session becoming ready is both a retry opportunity and the point a timer starts working.
    cb.RegisterCallback(n"Session/Ready", this, n"OnSessionReady");

    // No resource is loaded from here. A load started in OnLoad finishes inside Codeware's OnLoad
    // loop, and every service after this one misses its Resource/Load, other mods' patchers among them.
    this.RegisterEventRows();
    this.Poll();
  }

  private cb func OnSessionReady(event: ref<GameSessionEvent>) {
    // Read only, for EventDuration, when Resource/Load came before this service was listening.
    if !IsDefined(this.m_events) && !IsDefined(this.m_eventsToken) {
      this.m_eventsToken = GameInstance.GetResourceDepot()
        .LoadResource(r"base\\sound\\event\\eventsmetadata.json");
    }
    this.Poll();
    if this.m_gainPending {
      this.ApplyGains();
    }
  }

  // --- audio --------------------------------------------------------------------------------------
  // AudioXL owns sound. It takes the file and supplies the Wwise id; the track's length is the
  // plugin's, read from the file's headers, because it is needed before AudioXL can decode anything.

  // The framework's own bank, and the type it defines. **The type decides where a station's sound
  // is sent**: `radioxl_radio` carries a vanilla station's send trims, while the game's `mod_sfx_radio`
  // is trimmed 3 to 7 dB above every station on the dial. The fallback is not a degraded mode - it
  // is what every station sounded like before the bank existed - so a bank that fails to load costs
  // level accuracy and nothing else.
  // **The load result is reported, not interpreted.** A boolean says which branch was taken and
  // nothing about why, and the codes differ: 1 is a load, 69 a bank already loaded, and the rest are
  // distinct failures worth telling apart.
  private func AudioType() -> CName {
    let path: String = "red4ext/plugins/RadioXL/radioxl_routing.bnk";
    let result: Int32 = RadioXLAudio.LoadBankResult(path);
    this.m_ownType = result == 1 || result == 69;
    let chosen: String = this.m_ownType ? "radioxl_radio" : "mod_sfx_radio (the game's)";
    RadioXLLog(s"routing bank load returned \(result), type is \(chosen)");
    if this.m_ownType {
      return n"radioxl_radio";
    }
    return n"mod_sfx_radio";
  }

  // What a track's samples are scaled by. 1.0 on this framework's own type, because the send carries
  // the level there; the fallback's trim on the game's type, which has no send to set.
  // What a row's samples are scaled by: the station's gain times the track's own, and on the
  // fallback type the trim that path needs on top. Every track is its own row, so the value is per row.
  private func Gain(station: Int32, track: Int32) -> Float {
    let gain: Float = RadioXL_StationGain(station) * RadioXL_StationTrackGain(station, track);
    if this.m_ownType { return gain; }
    return gain * RadioXLFallbackTrim();
  }

  private func RegisterAudio() -> Void {
    if this.m_audioDone { return; }
    this.m_audioDone = true;

    let type: CName = this.AudioType();
    let registered: Int32 = 0;
    let station: Int32 = 0;
    let count: Int32 = RadioXL_StationCount();
    while station < count {
      let tracks: Int32 = RadioXL_StationTrackCount(station);
      let t: Int32 = 0;
      while t < tracks {
        let event: CName = RadioXL_StationTrack(station, t);
        let file: String = RadioXL_StationTrackFile(station, t);
        let gain: Float = this.Gain(station, t);
        let stream: Bool = RadioXLAudio.IsStream(file);
        if stream && !RadioXLAudio.HttpAllowed() {
          RadioXLLog(s"\(event) streams \(file), and AudioXL.ini does not allow http: \(RadioXLAudio.HttpStatus())");
        } else if IsNameValid(event) && StrLen(file) > 0 && !RadioXLAudio.Has(event) {
          let accepted: Bool = stream ? RadioXLAudio.RegisterStream(event, file, type)
                                      : RadioXLAudio.Register(event, file, type);
          if accepted {
            registered += 1;
            if !RadioXLAudio.SetGain(event, gain) {
              this.m_gainPending = true;
            }
          } else {
            ArrayPush(this.m_refused, event);
            RadioXLLog(s"AudioXL refused \(event) - \(file)");
          }
        }
        t += 1;
      }
      station += 1;
    }
    RadioXLLog(s"registered \(registered) track(s) with AudioXL");
    // **A registration returning true says the row exists, not that anything can play it.** If the
    // type's event is absent the engine posts into nothing, which sounds exactly like a broken file.
    let probe: CName = RadioXL_StationTrack(0, 0);
    RadioXLLog(s"probe \(probe): row \(RadioXLAudio.Has(probe)), wwiseId \(RadioXLAudio.WwiseId(probe)), decoded \(RadioXLAudio.Duration(probe)) s");
    if this.m_gainPending {
      this.ApplyGains();
    }
  }

  // A row AudioXL queued has no gain to set at registration time. Walk every track again until each
  // SetGain lands, bounded, so a row that never appears costs a few seconds rather than a timer.
  public func ApplyGains() -> Void {
    RadioXLAudio.PollStreams();
    let failed: Int32 = 0;
    let station: Int32 = 0;
    let count: Int32 = RadioXL_StationCount();
    while station < count {
      let tracks: Int32 = RadioXL_StationTrackCount(station);
      let t: Int32 = 0;
      while t < tracks {
        let event: CName = RadioXL_StationTrack(station, t);
        if IsNameValid(event) && !RadioXLAudio.SetGain(event, this.Gain(station, t)) {
          failed += 1;
        }
        t += 1;
      }
      station += 1;
    }
    if failed == 0 {
      this.m_gainPending = false;
      RadioXLLog("level trim applied to every track");
      return;
    }
    // A stream row appears only once AudioXL has connected to the station, which can take seconds.
    this.m_gainPolls += 1;
    if this.m_gainPolls > 60 {
      RadioXLLog(s"\(failed) track(s) never got a row in AudioXL, so their level trim was not applied");
      this.m_gainPending = false;
      return;
    }
    // AudioXL's Available() is the plugin, not the engine's audio system, so the first pass runs
    // before any row exists and before a session has a DelaySystem. Session/Ready calls back in.
    let delay = GameInstance.GetDelaySystem(GetGameInstance());
    if !IsDefined(delay) {
      RadioXLLog(s"\(failed) track(s) have no row yet - level trim deferred to the session");
      return;
    }
    let again = new RadioXLGainPoll();
    again.service = this;
    delay.DelayCallback(again, 0.5);
  }

  // Runs until AudioXL is available, then hands it every track. Bounded, so a missing or broken
  // AudioXL costs a minute of polling rather than a permanent timer. This is the ONLY step allowed
  // to wait: everything the engine reads at boot is written as its resource loads.
  public func Poll() -> Void {
    if this.m_audioDone { return; }

    if RadioXLAudio.Available() {
      this.RegisterAudio();
      return;
    }

    this.m_polls += 1;
    if this.m_polls > 120 {
      RadioXLLog("AudioXL never became available - no track has audio, so no station can sound");
      return;
    }

    // Before a session exists there is no DelaySystem. Session/Ready calls back in, so a failure
    // to schedule here is a wait rather than a dead end.
    let delay = GameInstance.GetDelaySystem(GetGameInstance());
    if !IsDefined(delay) {
      RadioXLLog(s"no DelaySystem yet - waiting for the session (poll \(this.m_polls))");
      return;
    }
    let again = new RadioXLPoll();
    again.service = this;
    delay.DelayCallback(again, 0.5);
  }

  // --- the audio event table ------------------------------------------------------------------------
  // An event present in the registry but absent from this table cannot be posted by name, and fails
  // silently. The duration here is what the station schedules the next track against, and **it must
  // be in the table while the table loads**: the engine reads it once, at boot. A row with a zero
  // duration makes the station pick a track at random instead of running on the clock.

  // Read only. The table is kept for EventDuration; nothing is added to it here.
  private cb func OnEventsMetadata(event: ref<ResourceEvent>) {
    let resource = event.GetResource() as JsonResource;
    if !IsDefined(resource) { return; }
    let events = resource.root as audioAudioEventArray;
    if IsDefined(events) { this.m_events = events; }
  }

  private func Events() -> ref<audioAudioEventArray> {
    if IsDefined(this.m_events) { return this.m_events; }
    if !IsDefined(this.m_eventsToken) || !this.m_eventsToken.IsLoaded() { return null; }
    let resource = this.m_eventsToken.GetResource() as JsonResource;
    return IsDefined(resource) ? resource.root as audioAudioEventArray : null;
  }

  // **The custom-sound TYPE is posted by name, so it needs a row exactly as a track does.** AudioXL
  // stores a row's type as the CName hash of the type string, and the engine resolves that name
  // through the event table to reach the Wwise event. A type absent from it plays nothing and
  // reports nothing - the registration succeeds, the bank loads, and every station is silent.
  private func RegisterEventRows() -> Void {
    if RadioXLAudio.WwiseId(n"radioxl_radio") == 0u {
      RadioXLLog("the radioxl_radio type has no Wwise id - the routing bank cannot be posted, so every station falls to the game's type");
    } else {
      if this.RegisterEventRow(n"radioxl_radio", 0.0) {
        RadioXLLog("registered the radioxl_radio type with AudioXL's event table");
      }
    }

    let added: Int32 = 0;
    let total: Float = 0.0;
    let station: Int32 = 0;
    let count: Int32 = RadioXL_StationCount();
    while station < count {
      let tracks: Int32 = RadioXL_StationTrackCount(station);
      let t: Int32 = 0;
      while t < tracks {
        let name: CName = RadioXL_StationTrack(station, t);
        let duration: Float = RadioXL_StationTrackDuration(station, t);
        if duration <= 0.0 {
          RadioXLLog(s"\(name) has no length - not added to the event table");
        } else {
          if this.RegisterEventRow(name, duration - RadioXLScheduleMargin()) {
            added += 1;
            total += duration;
          }
        }
        t += 1;
      }
      station += 1;
    }
    RadioXLLog(s"registered \(added) event row(s) with AudioXL's event table, \(Cast<Int32>(total)) s of audio");
  }

  private func RegisterEventRow(name: CName, duration: Float) -> Bool {
    if RadioXLAudio.IsEventRegistered(name) { return false; }
    if !RadioXLAudio.RegisterEventRow(name, duration) {
      RadioXLLog(s"AudioXL did not take the event row \(name) - see its log for why");
      return false;
    }
    return true;
  }

  // --- membership, content and titles ----------------------------------------------------------------

  private cb func OnCookedMetadata(event: ref<ResourceEvent>) {
    this.Register(event.GetResource() as audioCookedMetadataResource);
  }

  // From AudioXL's patcher (Audio.reds). Acts only when it comes before this service's own listener: when
  // that listener missed the load, or when AudioXL's callback for the same load simply ran first.
  public func RegisterFrom(cooked: ref<audioCookedMetadataResource>) -> Void {
    if this.m_cookedDone { return; }
    RadioXLLog("stations: registered through AudioXL's patcher, which saw the metadata load first");
    this.Register(cooked);
  }

  // **Membership and the station entry are written while this resource LOADS, and never later.** The
  // engine builds its station set once, from this resource. A station whose entry arrives even a few
  // seconds after is never constructed - the data is present and every receiver is silent.
  private func Register(cooked: ref<audioCookedMetadataResource>) -> Void {
    if !IsDefined(cooked) || this.m_cookedDone { return; }

    let count: Int32 = RadioXL_StationCount();
    if count <= 0 {
      RadioXLLog("no stations registered - either none are installed, or the roster was not patched");
      return;
    }
    this.m_cookedDone = true;

    let map: ref<audioRadioStationMetadataMap>;
    let titles: ref<audioRadioTracksMetadata>;
    for entry in cooked.entries {
      let candidate = entry as audioRadioStationMetadataMap;
      if IsDefined(candidate) { map = candidate; }
      let trackTable = entry as audioRadioTracksMetadata;
      if IsDefined(trackTable) { titles = trackTable; }
    }
    if !IsDefined(map) {
      RadioXLLog("no station map in this metadata resource - nothing registered");
      return;
    }

    let shard: Int32 = RadioXL_ShardSlot();
    let i: Int32 = 0;
    while i < count {
      if i != shard { this.RegisterStation(cooked, map, titles, i); }
      i += 1;
    }
    // Last, so its songs include every custom station registered above.
    if shard >= 0 { this.RegisterShard(cooked, map, shard); }

    let stations: array<Int32>;
    let streams: array<Int32>;
    i = 0;
    while i < count {
      let name: CName = RadioXL_StationName(i);
      if i != shard && IsNameValid(name) && IsDefined(this.Find(cooked, name)) {
        ArrayPush(stations, i);
        if this.Streams(i) { ArrayPush(streams, i); }
      }
      i += 1;
    }
    let traffic = RadioXLTraffic.Get();
    if IsDefined(traffic) { traffic.Capture(cooked, stations, streams); }
  }

  private func Streams(station: Int32) -> Bool {
    let tracks: Int32 = RadioXL_StationTrackCount(station);
    let t: Int32 = 0;
    while t < tracks {
      if RadioXLAudio.IsStream(RadioXL_StationTrackFile(station, t)) { return true; }
      t += 1;
    }
    return false;
  }

  private func RegisterStation(cooked: ref<audioCookedMetadataResource>,
                               map: ref<audioRadioStationMetadataMap>,
                               titles: ref<audioRadioTracksMetadata>, index: Int32) -> Void {
    let name: CName = RadioXL_StationName(index);
    if !IsNameValid(name) { return; }

    if IsDefined(this.Find(cooked, name)) {
      RadioXLLog(s"\(name) is already defined - left alone");
      return;
    }

    let station = new audioRadioStationMetadata();
    station.name = name;
    // Stanley's news and greetings go to Stanley stations, under the engine's own rules for which one.
    // `None` keeps every announcement off the station.
    station.speaker = RadioXL_StationNews(index) ? audioRadioSpeakerType.Stanley : audioRadioSpeakerType.None;

    // An ident goes into `blips`, which the engine schedules between songs itself: it takes no song
    // slot and gets no title row.
    let tracks: Int32 = RadioXL_StationTrackCount(index);
    let t: Int32 = 0;
    while t < tracks {
      let event: CName = RadioXL_StationTrack(index, t);
      if IsNameValid(event) {
        if RadioXL_StationTrackIsIdent(index, t) {
          let blip: audioRadioBlip;
          blip.blipEventName = event;
          ArrayPush(station.blips, blip);
        } else {
          ArrayPush(station.tracks, event);
          this.AddTitle(titles, index, t, event);
        }
      }
      t += 1;
    }

    if ArraySize(station.tracks) == 0 {
      RadioXLLog(s"\(name) lists no tracks - not registered");
      return;
    }

    ArrayPush(cooked.entries, station);
    if !ArrayContains(map.radioStations, name) {
      ArrayPush(map.radioStations, name);
    }

    RadioXLLog(s"registered \(name) as the metadata loaded: \(ArraySize(station.tracks)) track(s), \(ArraySize(station.blips)) ident(s), map now lists \(ArraySize(map.radioStations))");
  }

  // The shard slot starts with every song, so it is a playable station from the first frame; the
  // shard service writes the slotted shard's songs over this list once a session runs. Its songs
  // keep the title rows their own stations registered.
  private func RegisterShard(cooked: ref<audioCookedMetadataResource>,
                             map: ref<audioRadioStationMetadataMap>, index: Int32) -> Void {
    let name: CName = RadioXL_StationName(index);
    if !IsNameValid(name) || IsDefined(this.Find(cooked, name)) { return; }
    let station = new audioRadioStationMetadata();
    station.name = name;
    station.speaker = audioRadioSpeakerType.None;
    station.tracks = RadioXLShardSongs.Every(cooked, false);
    if ArraySize(station.tracks) == 0 {
      RadioXLLog(s"\(name): no songs to start with - not registered");
      return;
    }
    ArrayPush(cooked.entries, station);
    if !ArrayContains(map.radioStations, name) {
      ArrayPush(map.radioStations, name);
    }
    RadioXLLog(s"registered the shard slot \(name) with \(ArraySize(station.tracks)) song(s)");
  }

  // The row the dashboard and the radio popup read the song title from. `localizationKey` is a key,
  // and RegisterText is what makes it resolve.
  //
  // **Every song gets a row, titled or not.** Without one a track is not streaming friendly, and the
  // engine refuses it at a world radio and in Streamer Mode, so the station is silent there (#33).
  // The row's key is also what the engine names as the current track, which the clock matches on.
  private func AddTitle(titles: ref<audioRadioTracksMetadata>, station: Int32, track: Int32,
                        event: CName) -> Void {
    if !IsDefined(titles) { return; }
    let i: Int32 = 0;
    while i < ArraySize(titles.radioTracks) {
      if Equals(titles.radioTracks[i].trackEventName, event) { return; }
      i += 1;
    }
    let row: audioRadioTrack;
    row.trackEventName = event;
    row.localizationKey = RadioXL_StationTrackKey(station, track);
    row.primaryLocKey = RadioXL_StationTrackKeyHash(station, track);
    row.isStreamingFriendly = true;
    ArrayPush(titles.radioTracks, row);
  }

  private func Find(cooked: ref<audioCookedMetadataResource>, name: CName) -> ref<audioRadioStationMetadata> {
    for entry in cooked.entries {
      let station = entry as audioRadioStationMetadata;
      if IsDefined(station) && Equals(station.name, name) {
        return station;
      }
    }
    return null;
  }

  // --- the text behind every key -----------------------------------------------------------------------
  // onscreens.json is a JsonResource holding localizationPersistenceOnScreenEntries, so a station's
  // name and its song titles are registered by adding rows from Resource/Load, as the resource loads.
  // No archive, and no ArchiveXL dependency.

  private cb func OnOnScreens(event: ref<ResourceEvent>) {
    this.RegisterText(event.GetResource() as JsonResource);
  }

  private func RegisterText(resource: ref<JsonResource>) -> Void {
    if !IsDefined(resource) || this.m_textDone { return; }
    let screens = resource.root as localizationPersistenceOnScreenEntries;
    if !IsDefined(screens) { return; }
    this.m_textDone = true;

    let added: Int32 = 0;
    let station: Int32 = 0;
    let count: Int32 = RadioXL_StationCount();
    while station < count {
      added += this.AddText(screens, RadioXL_StationKey(station), RadioXL_StationKeyHash(station),
                            RadioXL_StationKeyHash64(station), RadioXL_StationDisplayName(station));
      let tracks: Int32 = RadioXL_StationTrackCount(station);
      let t: Int32 = 0;
      while t < tracks {
        // An untitled song still has a row and a key, and a key with no text leaves the radio
        // popup showing its placeholder, so it gets a single space and the field reads blank.
        let title: String = RadioXL_StationTrackTitle(station, t);
        if StrLen(title) == 0 && !RadioXL_StationTrackIsIdent(station, t) {
          title = " ";
        }
        added += this.AddText(screens, RadioXL_StationTrackKey(station, t),
                              RadioXL_StationTrackKeyHash(station, t),
                              RadioXL_StationTrackKeyHash64(station, t), title);
        t += 1;
      }
      station += 1;
    }
    RadioXLLog(s"registered \(added) string(s) in onscreens");
  }

  // **The localization list is SORTED by primaryKey and searched with a binary search.** A row
  // appended to the end is unreachable, whatever its key: the lookup fails and the widget keeps
  // the text it already had.
  //
  // A key is registered under BOTH hash widths, exactly as ArchiveXL does it: the 32-bit row keeps
  // the key text, the 64-bit row does not, so a lookup by either width finds one.
  private func AddText(screens: ref<localizationPersistenceOnScreenEntries>, key: CName,
                       hash32: Uint64, hash64: Uint64, text: String) -> Int32 {
    if !IsNameValid(key) || hash32 == 0ul || StrLen(text) == 0 { return 0; }
    let added: Int32 = 0;
    added += this.InsertText(screens, hash32, NameToString(key), text);
    added += this.InsertText(screens, hash64, "", text);
    return added;
  }

  private func InsertText(screens: ref<localizationPersistenceOnScreenEntries>, hash: Uint64,
                          secondary: String, text: String) -> Int32 {
    let at: Int32 = this.Place(screens, hash);
    if at < 0 { return 0; }

    let row = new localizationPersistenceOnScreenEntry();
    row.primaryKey = hash;
    row.secondaryKey = secondary;
    row.femaleVariant = text;
    row.maleVariant = text;
    ArrayInsert(screens.entries, at, row);
    return 1;
  }

  // The index the row belongs at, or -1 when that key is already present. Binary search, because
  // the list runs to tens of thousands of rows and this runs once per string.
  private func Place(screens: ref<localizationPersistenceOnScreenEntries>, hash: Uint64) -> Int32 {
    let low: Int32 = 0;
    let high: Int32 = ArraySize(screens.entries);
    while low < high {
      let mid: Int32 = (low + high) / 2;
      let at: Uint64 = screens.entries[mid].primaryKey;
      if at == hash {
        return -1;
      }
      if at < hash {
        low = mid + 1;
      } else {
        high = mid;
      }
    }
    return low;
  }
}
