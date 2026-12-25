// ======================================================================================
// Mod Name: RadioXL
// Author: Spuddeh
// Description: The script API: what other mods read from RadioXL, ask it to do, and hear from it.
// File Version: 1.2.0
// ======================================================================================
//
// **This class is the promise.** Every other class, function and native in RadioXL is public only
// because the module needs it, and changes between releases without notice.
//
// A station is named by its CName (`radio_station_01_att_rock`) and a song by its track event
// (`radio_station_20_tool_3fa29c01`, named from its file); never by a dial position, which moves when a
// station mod is added.
//
// From CET the class is the Lua global `RadioXL_RadioXLAPI`, and a Lua string is taken where a
// CName is asked for: `RadioXL_RadioXLAPI.Tracks("radio_station_01_att_rock")`. A returned CName
// reads as text through `.value`. Events are in Events.reds; docs/script-api.md in the repository documents both.
//
// **Put an array these functions return into a `let` before `ArraySize`, `ArrayContains` or
// an index.** Redscript reads such a call's result from uninitialised memory otherwise, which can
// crash the game: `let tracks = RadioXLAPI.Tracks(station); ArraySize(tracks)`.
//
// `Version()` goes up only when something here changes in a way that breaks a caller. A function
// added is not a break.
//
// A station built for RadioXL 0.1.0 registers itself with `RegisterStation`. That call has to exist,
// or the station mod fails script validation and takes every redscript mod on the machine down with
// it. The call is answered and logged, and the station is not created.

module RadioXL

import Codeware.Localization.*

// What a song is set to in RadioXL's Stations tab. `StreamerOff` hides it while Streamer Mode is on.
public enum RadioXLSongState {
  On = 0,
  Off = 1,
  StreamerOff = 2,
}

// A stream station's connection. `Blocked` is AudioXL.ini not allowing http, which only the player
// can change.
public enum RadioXLStreamState {
  NotStream = 0,
  Blocked = 1,
  Connecting = 2,
  Live = 3,
  Failed = 4,
}

public abstract class RadioXLAPI {
  public final static func Version() -> Int32 {
    return 5;
  }

  public final static func RegisterStation(name: String) -> Void {
    RadioXLLog(s"RegisterStation(\"\(name)\"): a RadioXL 0.1.0 station definition. A station.json manifest is what makes it play");
  }

  // --- stations ----------------------------------------------------------------------------------

  // True once every station and track has been read, which is also when `RadioXL/Ready` fires.
  public final static func IsReady() -> Bool {
    let catalog = RadioXLCatalog.Get();
    return IsDefined(catalog) && catalog.IsBuilt();
  }

  // Every station, vanilla and custom, in dial order.
  public final static func Stations() -> array<CName> {
    let out: array<CName>;
    let count: Int32 = RadioStationDataProvider.GetStationsCount();
    let position: Int32 = 0;
    while position < count {
      ArrayPush(out, RadioStationDataProvider.GetStationName(RadioStationDataProvider.GetRadioStationByUIIndex(position)));
      position += 1;
    }
    return out;
  }

  // The label the game shows, frequency first, in the player's language.
  public final static func StationName(station: CName) -> String {
    let e: Int32 = RadioXLAPI.EnumOf(station);
    if e < 0 { return ""; }
    let slot: Int32 = RadioXLDial.Slot(e);
    if slot >= 0 && slot == RadioXL_ShardSlot() && IsDefined(RadioXLShards.Get()) { return RadioXLShards.Get().SlotName(); }
    if slot >= 0 { return RadioXL_StationDisplayName(slot); }
    return GetLocalizedTextByKey(StringToName(RadioStationDataProvider.GetChannelName(IntEnum<ERadioStationList>(e))));
  }

  // -1 when the station is unknown.
  public final static func StationFrequency(station: CName) -> Float {
    let e: Int32 = RadioXLAPI.EnumOf(station);
    return e < 0 ? -1.0 : RadioXL_Frequency(e);
  }

  // The station's place in the dial, from 0. It moves when a station mod is added or removed.
  public final static func StationDialPosition(station: CName) -> Int32 {
    let e: Int32 = RadioXLAPI.EnumOf(station);
    return e < 0 ? -1 : RadioStationDataProvider.GetRadioStationUIIndex(e);
  }

  // The station's UIIcon record.
  public final static func StationIcon(station: CName) -> TweakDBID {
    let e: Int32 = RadioXLAPI.EnumOf(station);
    if e < 0 { return TDBID.None(); }
    let record = TweakDBInterface.GetRadioStationRecord(RadioXLDial.StationRecord(e));
    let icon = IsDefined(record) ? record.Icon() : null;
    return IsDefined(icon) ? icon.GetID() : TDBID.None();
  }

  public final static func IsCustomStation(station: CName) -> Bool {
    return RadioXLAPI.SlotOf(station) >= 0;
  }

  // The folder the station's manifest is installed in; "" for a vanilla station.
  public final static func StationMod(station: CName) -> String {
    let slot: Int32 = RadioXLAPI.SlotOf(station);
    return slot < 0 ? "" : RadioXL_StationSource(slot);
  }

  // Whether the news reaches the station. True for a vanilla station.
  public final static func StationHasNews(station: CName) -> Bool {
    let e: Int32 = RadioXLAPI.EnumOf(station);
    if e < 0 { return false; }
    let slot: Int32 = RadioXLDial.Slot(e);
    return slot < 0 || RadioXL_StationNews(slot);
  }

  public final static func IsStreamStation(station: CName) -> Bool {
    let slot: Int32 = RadioXLAPI.SlotOf(station);
    return slot >= 0 && RadioXL_StationTrackCount(slot) > 0 && RadioXLAudio.IsStream(RadioXL_StationTrackFile(slot, 0));
  }

  public final static func StreamState(station: CName) -> RadioXLStreamState {
    if !RadioXLAPI.IsStreamStation(station) { return RadioXLStreamState.NotStream; }
    if !RadioXLAudio.HttpAllowed() { return RadioXLStreamState.Blocked; }
    let event: CName = RadioXL_StationTrack(RadioXLAPI.SlotOf(station), 0);
    if RadioXLAudio.Has(event) { return RadioXLStreamState.Live; }
    let service = RadioXLService.Get();
    if IsDefined(service) && service.IsRefused(event) { return RadioXLStreamState.Failed; }
    // AudioXL drops a URL it could not reach from its pending list without making a row.
    if IsDefined(service) && service.IsAudioDone() && RadioXLAudio.PendingStreams() == 0 {
      return RadioXLStreamState.Failed;
    }
    return RadioXLStreamState.Connecting;
  }

  // The station's description in the player's language; "" when it has none, which every vanilla
  // station is. RadioXL itself shows it nowhere.
  public final static func StationDescription(station: CName) -> String {
    let slot: Int32 = RadioXLAPI.SlotOf(station);
    if slot < 0 { return ""; }
    let language: String = "en-us";
    let loc = LocalizationSystem.GetInstance(GetGameInstance());
    if IsDefined(loc) && IsNameValid(loc.GetInterfaceLanguage()) { language = NameToString(loc.GetInterfaceLanguage()); }
    return RadioXL_StationDescription(slot, language);
  }

  // What the station's manifest carries for one mod under `extensions`, as JSON text; "" when
  // nothing. RadioXL reads none of it.
  public final static func StationExtension(station: CName, mod: String) -> String {
    let slot: Int32 = RadioXLAPI.SlotOf(station);
    return slot < 0 ? "" : RadioXL_StationExtension(slot, mod);
  }

  // --- tracks ------------------------------------------------------------------------------------

  // The station's songs by track event, idents left out. The list is the engine's live one, so
  // songs a quest adds during a session are included.
  public final static func Tracks(station: CName) -> array<CName> {
    let out: array<CName>;
    let catalog = RadioXLCatalog.Get();
    if !IsDefined(catalog) { return out; }
    catalog.Refresh(station);
    let s = catalog.Station(station);
    if !IsDefined(s) { return out; }
    for track in s.tracks {
      ArrayPush(out, track.event);
    }
    return out;
  }

  public final static func Idents(station: CName) -> array<CName> {
    let catalog = RadioXLCatalog.Get();
    let none: array<CName>;
    return IsDefined(catalog) ? catalog.Idents(station) : none;
  }

  // The song's title in the player's language; the track event when it has none.
  public final static func TrackTitle(track: CName) -> String {
    let catalog = RadioXLCatalog.Get();
    if !IsDefined(catalog) { return ""; }
    return catalog.TitleOf(catalog.Track(catalog.Owner(track), track));
  }

  // Seconds. A custom song's is read from its file; a vanilla song's is the length its station
  // schedules against, a little under the recording. 0 for a row added through AudioXL's
  // RegisterEventRow, which goes into the engine's table natively and has no getter.
  public final static func TrackLength(track: CName) -> Float {
    let slot: Int32;
    let index: Int32;
    if RadioXLAPI.CustomTrack(track, slot, index) {
      return RadioXL_StationTrackDuration(slot, index);
    }
    let service = RadioXLService.Get();
    return IsDefined(service) ? service.EventDuration(track) : 0.0;
  }

  // The game's own streamer flag. The player's choice is SongState.
  public final static func IsStreamingFriendly(track: CName) -> Bool {
    let catalog = RadioXLCatalog.Get();
    if !IsDefined(catalog) { return true; }
    let t = catalog.Track(catalog.Owner(track), track);
    return !IsDefined(t) || t.streamingFriendly;
  }

  // A custom song's audio file, the full path; "" for a stream or a vanilla song.
  public final static func TrackFile(track: CName) -> String {
    let slot: Int32;
    let index: Int32;
    if !RadioXLAPI.CustomTrack(track, slot, index) { return ""; }
    let file: String = RadioXL_StationTrackFile(slot, index);
    return RadioXLAudio.IsStream(file) ? "" : file;
  }

  // The level RadioXL plays a custom song at: the station's gain times the song's own. 1 for a
  // vanilla song.
  public final static func TrackGain(track: CName) -> Float {
    let slot: Int32;
    let index: Int32;
    if !RadioXLAPI.CustomTrack(track, slot, index) { return 1.0; }
    return RadioXL_StationGain(slot) * RadioXL_StationTrackGain(slot, index);
  }

  // --- the player's choices ----------------------------------------------------------------------

  public final static func SongState(track: CName) -> RadioXLSongState {
    let controls = RadioXLControls.Get();
    return IsDefined(controls) ? IntEnum<RadioXLSongState>(controls.SongState(track)) : RadioXLSongState.On;
  }

  // Whether RadioXL itself would play the song now: not switched off, not hidden while Streamer
  // Mode is on, and not held back by a quest. A mod building its own pool of songs checks this.
  public final static func IsSongPlayable(track: CName) -> Bool {
    let catalog = RadioXLCatalog.Get();
    let deck = RadioXLDeck.Get();
    if !IsDefined(catalog) || !IsDefined(deck) { return false; }
    return deck.CanPlay(GetGameInstance(), catalog.Track(catalog.Owner(track), track));
  }

  public final static func MyStation() -> CName {
    let state = RadioXLState.Get();
    return IsDefined(state) ? state.rememberStation : n"None";
  }

  // Whether the station keys step over the station.
  public final static func IsStationSkipped(station: CName) -> Bool {
    let controls = RadioXLControls.Get();
    return IsDefined(controls) && controls.IsStationSkipped(station);
  }

  // Whether the station is hidden: it never plays, on any radio.
  public final static func IsStationHidden(station: CName) -> Bool {
    return RadioXLHidden.IsHiddenName(station);
  }

  // Whether the station's manifest gives its songs to shards and All songs only. No radio tunes it.
  public final static func IsShardsOnlyStation(station: CName) -> Bool {
    return RadioXLHidden.IsShardsOnly(station);
  }

  // Whether traffic cars may pick the station: a custom station's own switch, true for a vanilla one.
  // The traffic setting and hiding the station apply on top of it.
  public final static func IsStationOnTraffic(station: CName) -> Bool {
    let controls = RadioXLControls.Get();
    return !IsDefined(controls) || controls.IsStationOnTraffic(station);
  }

  public final static func IdentsMuted() -> Bool {
    let state = RadioXLState.Get();
    return IsDefined(state) && state.muteIdents;
  }

  public final static func NewsMuted() -> Bool {
    let state = RadioXLState.Get();
    return IsDefined(state) && state.muteNews;
  }

  // --- sound -------------------------------------------------------------------------------------
  // The equaliser, processing and boost on the Sound tab, and each station's own
  // equaliser preset. Presets are named; "Custom" is the global equaliser's nine custom bands.

  // Every loaded preset, Flat first.
  public final static func EqPresets() -> array<String> {
    return RadioXLEqualiser.PresetNames();
  }

  // The global equaliser: a preset's name or "Custom".
  public final static func EqPreset() -> String {
    let state = RadioXLState.Get();
    return IsDefined(state) ? state.eqPreset : "Flat";
  }

  // Whether every station plays its own equaliser (on) or every station the global one (off).
  public final static func PerStationEq() -> Bool {
    let state = RadioXLState.Get();
    return IsDefined(state) && state.perStationEq;
  }

  // The choice saved for the station: a preset's name, "Custom" for its own bands, or "" for none, in
  // which case it plays RadioXL's suggestion, else Flat, while PerStationEq() is on.
  public final static func StationEqPreset(station: CName) -> String {
    let state = RadioXLState.Get();
    return IsDefined(state) ? state.StationEq(station) : "";
  }

  // RadioXL's suggestion for one of the game's stations, "" for none or when that preset is not loaded.
  public final static func SuggestedEqPreset(station: CName) -> String {
    let name: String = RadioXLEqualiser.Suggested(station);
    let index: Int32 = StrLen(name) > 0 ? RadioXLEqualiser.PresetIndex(name) : -1;
    return index < 0 ? "" : RadioXL_EqPresetName(index);
  }

  // The preset the radio playing now uses, its own or the global one.
  public final static func ActiveEqPreset() -> String {
    return RadioXLEqualiser.Active(RadioXLAPI.CurrentStation());
  }

  // A custom band's gain in dB, -12 to 12; band 0 to 8 is 63 Hz to 16 kHz, one octave apart.
  public final static func EqBand(band: Int32) -> Int32 {
    let state = RadioXLState.Get();
    return IsDefined(state) ? state.EqBand(band) : 0;
  }

  // One of the station's own custom bands, in dB; heard while the station is on "Custom".
  public final static func StationEqBand(station: CName, band: Int32) -> Int32 {
    let state = RadioXLState.Get();
    return IsDefined(state) ? state.StationBand(station, band) : 0;
  }

  public final static func Processing() -> RadioXLProcessing {
    let c = RadioXLConfig.Get();
    return IsDefined(c) ? IntEnum<RadioXLProcessing>(c.processingMode) : RadioXLProcessing.Off;
  }

  // A stage's own switch, used while Processing() is Custom.
  public final static func ProcessingStage(stage: RadioXLProcessingStage) -> Bool {
    let c = RadioXLConfig.Get();
    if !IsDefined(c) { return false; }
    switch stage {
      case RadioXLProcessingStage.Agc: return c.processAgc;
      case RadioXLProcessingStage.PeakCompressor: return c.processPeak;
      case RadioXLProcessingStage.Limiter: return c.processLimiter;
    }
    return false;
  }

  // dB above the game's own level, 0 to 12.
  public final static func Boost() -> Int32 {
    let c = RadioXLConfig.Get();
    return IsDefined(c) ? c.boostDb : 0;
  }

  // --- mute switches and traffic -----------------------------------------------------------------
  // True keeps the game's own behaviour, which is every switch's default.

  // Whether the radio is silenced in this situation, as the game does.
  public final static func SituationMuted(situation: RadioXLSituation) -> Bool {
    let c = RadioXLConfig.Get();
    return !IsDefined(c) || c.Mutes(situation);
  }

  // Whether the radio is lowered or muted in this part of the mix, as the game does.
  public final static func MixMuted(mix: RadioXLMix) -> Bool {
    let c = RadioXLConfig.Get();
    return !IsDefined(c) || c.MixMutes(mix);
  }

  // Which traffic car radios may pick a custom station.
  public final static func TrafficStations() -> RadioXLTrafficMode {
    let c = RadioXLConfig.Get();
    if !IsDefined(c) { return RadioXLTrafficMode.Shared; }
    if c.trafficStations == 1 { return RadioXLTrafficMode.All; }
    if c.trafficStations == 2 { return RadioXLTrafficMode.Off; }
    return RadioXLTrafficMode.Shared;
  }

  // Whether a world radio or jukebox that starts at random may land on a custom station.
  public final static func RandomWorldRadios() -> Bool {
    let c = RadioXLConfig.Get();
    return IsDefined(c) && c.randomWorldRadios;
  }

  // Whether that random pick may land on a stream station.
  public final static func RandomStreams() -> Bool {
    let c = RadioXLConfig.Get();
    return IsDefined(c) && c.randomStreams;
  }

  // --- shards ----------------------------------------------------------------------------------
  // A shard is one of the player's own song lists, played on the shard slot, one station last on
  // the dial. "" names All songs, the built-in shard of every song, which the slot holds when no
  // other shard is slotted. Making and editing shards is the player's, not the API's.

  // The station the shards play on.
  public final static func ShardStation() -> CName {
    return RadioXLShardName();
  }

  // The player's shards by name, in their list order. All songs ("") is not listed.
  public final static func Shards() -> array<String> {
    let shards = RadioXLShards.Get();
    let out: array<String>;
    if IsDefined(shards) { out = shards.Names(); }
    return out;
  }

  // A shard's songs as track events; for "", every song All songs holds now.
  public final static func ShardSongs(name: String) -> array<CName> {
    let shards = RadioXLShards.Get();
    let out: array<CName>;
    if IsDefined(shards) { out = shards.Songs(name); }
    return out;
  }

  public final static func IsShardInOrder(name: String) -> Bool {
    let shards = RadioXLShards.Get();
    return IsDefined(shards) && shards.IsOrdered(name);
  }

  // The slotted shard's name; "" is All songs.
  public final static func SlottedShard() -> String {
    let shards = RadioXLShards.Get();
    return IsDefined(shards) ? shards.Slotted() : "";
  }

  // Slots the shard, tunes the radio that is playing to the shard slot and starts a song from it.
  public final static func SlotShard(name: String) -> Bool {
    let shards = RadioXLShards.Get();
    return IsDefined(shards) && shards.Slot(name);
  }

  // Puts All songs back in the slot. False when All songs is already there.
  public final static func EjectShard() -> Bool {
    let shards = RadioXLShards.Get();
    return IsDefined(shards) && shards.Eject();
  }

  // --- what is playing ---------------------------------------------------------------------------

  public final static func Receiver() -> RadioXLReceiverKind {
    let deck = RadioXLDeck.Get();
    if !IsDefined(deck) { return RadioXLReceiverKind.None; }
    let gi = GetGameInstance();
    return RadioXLEvents.KindOf(gi, deck.Receiver(gi));
  }

  public final static func CurrentStation() -> CName {
    let deck = RadioXLDeck.Get();
    if !IsDefined(deck) { return n"None"; }
    let gi = GetGameInstance();
    let r = deck.Receiver(gi);
    return r.IsValid() && NotEquals(RadioXLEvents.KindOf(gi, r), RadioXLReceiverKind.None) ? r.station.name : n"None";
  }

  public final static func CurrentTrack() -> CName {
    let deck = RadioXLDeck.Get();
    let catalog = RadioXLCatalog.Get();
    if !IsDefined(deck) || !IsDefined(catalog) { return n"None"; }
    let gi = GetGameInstance();
    let r = deck.Receiver(gi);
    if !r.IsValid() || Equals(RadioXLEvents.KindOf(gi, r), RadioXLReceiverKind.None) { return n"None"; }
    let index: Int32 = catalog.IndexOf(r.station, NameToHash(r.reported));
    return index >= 0 ? r.station.tracks[index].event : n"None";
  }

  // The station's songs not yet played this cycle. The engine picks among them at random, so the
  // order means nothing.
  public final static func Remaining(station: CName) -> array<CName> {
    return RadioXLRepeat.Remaining(station);
  }

  // Seconds into the song the station is on, from the engine's own station clock. A station runs
  // whether or not anyone is listening. -1 when the station cannot be read.
  public final static func Position(station: CName) -> Float {
    let seconds: Float = RadioXL_StationPosition(station);
    return seconds < 0.0 ? -1.0 : seconds;
  }

  // The songs played on the station being listened to, oldest first, at most 32. It starts again
  // when the station changes, and it is empty when nothing is playing.
  public final static func History() -> array<CName> {
    let deck = RadioXLDeck.Get();
    let none: array<CName>;
    if !IsDefined(deck) || NotEquals(deck.HistoryStation(), RadioXLAPI.CurrentStation()) { return none; }
    return deck.History();
  }

  // The song in History that is playing now, as an index into it; -1 when History is empty. It
  // sits before the end after a previous-song key.
  public final static func HistoryCursor() -> Int32 {
    let deck = RadioXLDeck.Get();
    if !IsDefined(deck) || NotEquals(deck.HistoryStation(), RadioXLAPI.CurrentStation()) { return -1; }
    return deck.HistoryCursor();
  }

  // The restrictions silencing the Radioport now, by PocketRadioRestrictions member name. Only those
  // a switched-on situation still holds are listed: the others are let through.
  public final static func SilencedBy() -> array<CName> {
    let out: array<CName>;
    let state = RadioXLRestrictions.Get();
    let player = GetPlayer(GetGameInstance());
    if !IsDefined(state) || !IsDefined(player) { return out; }
    let i: Int32 = 0;
    while i < EnumInt(PocketRadioRestrictions.PocketRadioRestrictionCount) {
      if state.Applied(i, player) {
        ArrayPush(out, EnumValueToName(n"PocketRadioRestrictions", Cast<Int64>(i)));
      }
      i += 1;
    }
    return out;
  }

  // --- acting ------------------------------------------------------------------------------------
  // Every song change goes through RadioXL's own deck, so the station's schedule, its ident count
  // and the history stay right. Each returns false when nothing happened.

  public final static func NextSong() -> Bool {
    return RadioXLAPI.Step(true);
  }

  public final static func PreviousSong() -> Bool {
    return RadioXLAPI.Step(false);
  }

  // Plays a named song on its station now. Refused for a song the player switched off or the game
  // would not play (IsSongPlayable).
  public final static func PlaySong(station: CName, track: CName) -> Bool {
    let deck = RadioXLDeck.Get();
    return IsDefined(deck) && deck.Request(GetGameInstance(), station, track);
  }

  public final static func NextStation() -> Bool {
    return RadioXLAPI.StepStation(true);
  }

  public final static func PreviousStation() -> Bool {
    return RadioXLAPI.StepStation(false);
  }

  // Tunes the radio that is playing to the station.
  public final static func TuneStation(station: CName) -> Bool {
    let deck = RadioXLDeck.Get();
    let e: Int32 = RadioXLAPI.EnumOf(station);
    return IsDefined(deck) && e >= 0 && !RadioXLHidden.IsShardsOnly(station) && deck.Tune(GetGameInstance(), e, "script API");
  }

  // Sets a song the way the Stations tab does, and saves it. Switching off the song that is playing
  // moves on to another.
  public final static func SetSongState(track: CName, state: RadioXLSongState) -> Bool {
    let controls = RadioXLControls.Get();
    let catalog = RadioXLCatalog.Get();
    if !IsDefined(controls) || !IsDefined(catalog) || !IsDefined(catalog.Owner(track)) { return false; }
    let value: Int32 = EnumInt(state);
    if !controls.SetSongState(track, value) { return false; }
    RadioXLConfig.Persist();
    RadioXLEvents.SongStateChanged(track, value);
    if Equals(RadioXLAPI.CurrentTrack(), track) {
      let deck = RadioXLDeck.Get();
      if IsDefined(deck) { deck.ArrivedCurrent(GetGameInstance()); }
    }
    return true;
  }

  // Hides or shows a station. The shard station cannot be hidden.
  public final static func SetStationHidden(station: CName, hidden: Bool) -> Bool {
    let controls = RadioXLControls.Get();
    if !IsDefined(controls) || RadioXLAPI.EnumOf(station) < 0 || RadioXLIsShard(station) { return false; }
    if !controls.SetStationHidden(station, hidden) { return false; }
    RadioXLConfig.Persist();
    RadioXLHidden.Changed(station, hidden, true);
    return true;
  }

  // Lets traffic cars pick a custom station, or keeps it off them. False for a vanilla or shards-only station.
  public final static func SetStationOnTraffic(station: CName, on: Bool) -> Bool {
    let controls = RadioXLControls.Get();
    if !IsDefined(controls) || !RadioXLAPI.IsCustomStation(station) || RadioXLIsShard(station)
      || RadioXLHidden.IsShardsOnly(station) { return false; }
    if !controls.SetStationOnTraffic(station, on) { return false; }
    RadioXLConfig.Persist();
    let traffic = RadioXLTraffic.Get();
    if IsDefined(traffic) { traffic.Refresh(); }
    return true;
  }

  public final static func SetStationSkipped(station: CName, skipped: Bool) -> Bool {
    let controls = RadioXLControls.Get();
    if !IsDefined(controls) || RadioXLAPI.EnumOf(station) < 0 { return false; }
    if !controls.SetStationSkipped(station, skipped) { return false; }
    RadioXLConfig.Persist();
    RadioXLEvents.StationSkipChanged(station, skipped);
    return true;
  }

  // `n"None"` clears it.
  public final static func SetMyStation(station: CName) -> Bool {
    let state = RadioXLState.Get();
    let clear: Bool = !IsNameValid(station);
    if clear { station = n"None"; }
    if !IsDefined(state) || (!clear && (RadioXLAPI.EnumOf(station) < 0 || RadioXLHidden.IsShardsOnly(station))) || Equals(state.rememberStation, station) { return false; }
    state.SetRememberStation(station);
    return true;
  }

  public final static func SetIdentsMuted(muted: Bool) -> Bool {
    let state = RadioXLState.Get();
    if !IsDefined(state) || Equals(state.muteIdents, muted) { return false; }
    state.SetMuteIdents(muted);
    return true;
  }

  public final static func SetNewsMuted(muted: Bool) -> Bool {
    let state = RadioXLState.Get();
    if !IsDefined(state) || Equals(state.muteNews, muted) { return false; }
    state.SetMuteNews(muted);
    return true;
  }

  // A preset's name or "Custom". Refused for a name not loaded.
  public final static func SetEqPreset(name: String) -> Bool {
    let state = RadioXLState.Get();
    if !IsDefined(state) { return false; }
    let wanted: String = name;
    if !Equals(name, RadioXL_EqCustom()) {
      let index: Int32 = RadioXLEqualiser.PresetIndex(name);
      if index < 0 { return false; }
      wanted = RadioXL_EqPresetName(index);
    }
    if Equals(state.eqPreset, wanted) { return false; }
    state.SetEqPreset(wanted);
    RadioXLEqualiser.Apply();
    return true;
  }

  public final static func SetPerStationEq(on: Bool) -> Bool {
    let state = RadioXLState.Get();
    if !IsDefined(state) || Equals(state.perStationEq, on) { return false; }
    state.SetPerStationEq(on);
    RadioXLEqualiser.Apply();
    return true;
  }

  // "" clears the station's saved choice and "Custom" sets its own bands, which start from what it plays
  // now the first time. Heard while PerStationEq() is on. Refused for an unknown station or preset.
  public final static func SetStationEqPreset(station: CName, name: String) -> Bool {
    let state = RadioXLState.Get();
    if !IsDefined(state) || RadioXLAPI.EnumOf(station) < 0 { return false; }
    let wanted: String = "";
    if Equals(name, RadioXL_EqCustom()) {
      wanted = name;
      if !state.HasStationBands(station) { state.SetStationBands(station, RadioXLEqualiser.Bands(station)); }
    } else if StrLen(name) > 0 {
      let index: Int32 = RadioXLEqualiser.PresetIndex(name);
      if index < 0 { return false; }
      wanted = RadioXL_EqPresetName(index);
    }
    if Equals(state.StationEq(station), wanted) { return false; }
    state.SetStationEq(station, wanted);
    RadioXLEqualiser.Apply();
    return true;
  }

  // A custom band, clamped to -12 to 12 dB. Heard while the global equaliser is Custom.
  public final static func SetEqBand(band: Int32, db: Int32) -> Bool {
    let state = RadioXLState.Get();
    if !IsDefined(state) || band < 0 || band >= RadioXL_EqBandCount() { return false; }
    let value: Int32 = Clamp(db, -12, 12);
    if state.EqBand(band) == value { return false; }
    state.SetEqBand(band, value);
    RadioXLEqualiser.Apply();
    return true;
  }

  // One of the station's own bands, clamped to -12 to 12 dB. The station is put on "Custom", its
  // bands starting from what it played, so moving one band changes only that band.
  public final static func SetStationEqBand(station: CName, band: Int32, db: Int32) -> Bool {
    let state = RadioXLState.Get();
    if !IsDefined(state) || RadioXLAPI.EnumOf(station) < 0 || band < 0 || band >= RadioXL_EqBandCount() { return false; }
    let bands: array<Int32> = RadioXLEqualiser.Bands(station);
    let value: Int32 = Clamp(db, -12, 12);
    let custom: Bool = Equals(state.StationEq(station), RadioXL_EqCustom());
    if custom && bands[band] == value { return false; }
    bands[band] = value;
    state.SetStationBands(station, bands);
    if !custom { state.SetStationEq(station, RadioXL_EqCustom()); }
    RadioXLEqualiser.Apply();
    return true;
  }

  // Writes the nine gains as a new preset file in red4ext/plugins/RadioXL/presets, named `name`, and
  // loads it; it is then one of EqPresets(). Gains are dB, -24 to 24.
  public final static func SaveEqPreset(name: String, bands: array<Int32>) -> RadioXLPresetSave {
    let result: Int32 = RadioXL_SavePreset(name, bands);
    if result >= 0 { return RadioXLPresetSave.Saved; }
    if result == -1 { return RadioXLPresetSave.BadName; }
    if result == -2 { return RadioXLPresetSave.NameTaken; }
    return RadioXLPresetSave.WriteFailed;
  }

  public final static func SetProcessing(mode: RadioXLProcessing) -> Bool {
    let c = RadioXLConfig.Get();
    if !IsDefined(c) || c.processingMode == EnumInt(mode) { return false; }
    c.processingMode = EnumInt(mode);
    RadioXLEqualiser.ApplyProcessing();
    RadioXLConfig.Persist();
    return true;
  }

  public final static func SetProcessingStage(stage: RadioXLProcessingStage, on: Bool) -> Bool {
    let c = RadioXLConfig.Get();
    if !IsDefined(c) || Equals(RadioXLAPI.ProcessingStage(stage), on) { return false; }
    switch stage {
      case RadioXLProcessingStage.Agc: c.processAgc = on; break;
      case RadioXLProcessingStage.PeakCompressor: c.processPeak = on; break;
      case RadioXLProcessingStage.Limiter: c.processLimiter = on; break;
    }
    RadioXLEqualiser.ApplyProcessing();
    RadioXLConfig.Persist();
    return true;
  }

  // dB, clamped to 0 to 12.
  public final static func SetBoost(db: Int32) -> Bool {
    let c = RadioXLConfig.Get();
    let value: Int32 = Clamp(db, 0, RadioXL_MaxBoost());
    if !IsDefined(c) || c.boostDb == value { return false; }
    c.boostDb = value;
    c.ApplyMix();
    RadioXLConfig.Persist();
    return true;
  }

  // A restriction in force takes the change at once.
  public final static func SetSituationMuted(situation: RadioXLSituation, muted: Bool) -> Bool {
    let c = RadioXLConfig.Get();
    if !IsDefined(c) || Equals(c.Mutes(situation), muted) { return false; }
    switch situation {
      case RadioXLSituation.Calls: c.muteCalls = muted; break;
      case RadioXLSituation.Scenes: c.muteScenes = muted; break;
      case RadioXLSituation.DrivingScenes: c.muteDrivingScenes = muted; break;
      case RadioXLSituation.Clubs: c.muteClubs = muted; break;
      case RadioXLSituation.SafeAreas: c.muteSafeAreas = muted; break;
      case RadioXLSituation.Quests: c.muteQuests = muted; break;
    }
    RadioXLRestrictions.Refresh();
    RadioXLConfig.Persist();
    return true;
  }

  public final static func SetMixMuted(mix: RadioXLMix, muted: Bool) -> Bool {
    let c = RadioXLConfig.Get();
    if !IsDefined(c) || Equals(c.MixMutes(mix), muted) { return false; }
    switch mix {
      case RadioXLMix.CombatMusic: c.muteCombatMusic = muted; break;
      case RadioXLMix.PoliceMusic: c.mutePoliceMusic = muted; break;
      case RadioXLMix.Voices: c.muteVoices = muted; break;
      case RadioXLMix.Megabuilding: c.muteMegabuilding = muted; break;
      case RadioXLMix.Menus: c.muteMenus = muted; break;
      case RadioXLMix.PauseMenu: c.mutePauseMenu = muted; break;
      case RadioXLMix.Popups: c.mutePopups = muted; break;
      case RadioXLMix.WorldVoices: c.muteWorldVoices = muted; break;
    }
    c.ApplyMix();
    RadioXLConfig.Persist();
    return true;
  }

  public final static func SetTrafficStations(mode: RadioXLTrafficMode) -> Bool {
    let c = RadioXLConfig.Get();
    if !IsDefined(c) || Equals(RadioXLAPI.TrafficStations(), mode) { return false; }
    switch mode {
      case RadioXLTrafficMode.Shared: c.trafficStations = 0; break;
      case RadioXLTrafficMode.All: c.trafficStations = 1; break;
      case RadioXLTrafficMode.Off: c.trafficStations = 2; break;
    }
    c.ApplyTraffic();
    RadioXLConfig.Persist();
    return true;
  }

  public final static func SetRandomWorldRadios(on: Bool) -> Bool {
    let c = RadioXLConfig.Get();
    if !IsDefined(c) || Equals(c.randomWorldRadios, on) { return false; }
    c.randomWorldRadios = on;
    c.ApplyTraffic();
    RadioXLConfig.Persist();
    return true;
  }

  public final static func SetRandomStreams(on: Bool) -> Bool {
    let c = RadioXLConfig.Get();
    if !IsDefined(c) || Equals(c.randomStreams, on) { return false; }
    c.randomStreams = on;
    c.ApplyTraffic();
    RadioXLConfig.Persist();
    return true;
  }

  // The radio popup when `popup` is set, else the on-screen line, for the song playing now.
  public final static func ShowNowPlaying(popup: Bool) -> Bool {
    let gi = GetGameInstance();
    let deck = RadioXLDeck.Get();
    if !IsDefined(deck) { return false; }
    let r = deck.Receiver(gi);
    if !r.IsValid() { return false; }
    if popup {
      deck.ShowPopup(gi);
    } else {
      RadioXLNotify.Onscreen(gi, StringToName(RadioStationDataProvider.GetChannelName(IntEnum<ERadioStationList>(r.stationIndex))), r.reported);
    }
    return true;
  }

  // --- helpers -----------------------------------------------------------------------------------

  private final static func Step(forward: Bool) -> Bool {
    let deck = RadioXLDeck.Get();
    if !IsDefined(deck) || !deck.Receiver(GetGameInstance()).IsValid() { return false; }
    deck.Step(GetGameInstance(), forward);
    return true;
  }

  private final static func StepStation(forward: Bool) -> Bool {
    let deck = RadioXLDeck.Get();
    if !IsDefined(deck) || deck.Receiver(GetGameInstance()).stationIndex < 0 { return false; }
    deck.StepStation(GetGameInstance(), forward);
    return true;
  }

  // The station's ERadioStationList value, vanilla or custom; -1 when it is not installed.
  private final static func EnumOf(station: CName) -> Int32 {
    if !IsNameValid(station) { return -1; }
    let count: Int32 = RadioXLDial.EnumEnd();
    let i: Int32 = 0;
    while i < count {
      if Equals(RadioStationDataProvider.GetStationName(IntEnum<ERadioStationList>(i)), station) { return i; }
      i += 1;
    }
    return -1;
  }

  // The station's index among the custom stations; -1 for a vanilla or unknown one.
  private final static func SlotOf(station: CName) -> Int32 {
    let e: Int32 = RadioXLAPI.EnumOf(station);
    return e < 0 ? -1 : RadioXLDial.Slot(e);
  }

  // Where a custom song sits in its manifest, idents counted, as the natives number it.
  private final static func CustomTrack(track: CName, out slot: Int32, out index: Int32) -> Bool {
    let count: Int32 = RadioXL_StationCount();
    slot = 0;
    while slot < count {
      let tracks: Int32 = RadioXL_StationTrackCount(slot);
      index = 0;
      while index < tracks {
        if Equals(RadioXL_StationTrack(slot, index), track) { return true; }
        index += 1;
      }
      slot += 1;
    }
    slot = -1;
    index = -1;
    return false;
  }
}
