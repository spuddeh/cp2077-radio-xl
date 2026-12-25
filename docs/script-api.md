# RadioXL script API

Other mods can read RadioXL's stations and songs, change what plays, and hear when something changes, from redscript
or CET. Everything is on one class, `RadioXLAPI`, plus fourteen events.

**Only `RadioXLAPI` and the events are a promise.** Every other class, function and native in RadioXL is public
because RadioXL needs it to be, and can change in any release without notice.

## Quick start

**Redscript**

```swift
import RadioXL.*

let titles: array<String>;
let tracks = RadioXLAPI.Tracks(n"radio_station_12_growl_fm");
for track in tracks {
  if RadioXLAPI.IsSongPlayable(track) {
    ArrayPush(titles, RadioXLAPI.TrackTitle(track));
  }
}
```

**CET (Lua)**

```lua
local API = RadioXL_RadioXLAPI
for _, track in ipairs(API.Tracks("radio_station_12_growl_fm")) do
  if API.IsSongPlayable(track) then print(API.TrackTitle(track)) end
end
```

In CET the class is `RadioXL_RadioXLAPI`. A Lua string works anywhere a `CName` is asked for, and a returned
`CName` reads as text through `.value`.

## Five rules

1. **Stations and songs are named, never numbered.** A station is its CName (`radio_station_12_growl_fm`), a song
   its track event (`mus_radio_12_killshot`, or `radio_station_20_tool_3fa29c01` for a custom one, named from the
   track's file). A dial position moves whenever someone adds a station mod.
2. **Put a returned array into a `let` before `ArraySize`, `ArrayContains` or an index.** Otherwise redscript reads
   it from uninitialised memory, which can crash the game.
3. **Check `IsReady()`, or wait for `RadioXL/Ready`, before reading.** The station list is built when the first
   session is ready.
4. **Check `Version()`.** It goes up whenever the API gains or changes something, and it is `5`. The
   [version history](#version-history) says what each one added.
5. **To require a RadioXL version, import its marker.** Import it unguarded, as `import RadioXL.Api0_11.*`. A player
   on an older RadioXL who has RedRequire (bundled with RedFunctions 0.15.0 or later) is told which version your mod
   needs, and anyone else gets redscript's own error. `Api0_9` is the API as of 0.9, `Api0_10` adds
   `RadioXLMix.PauseMenu` and `RadioXLMix.Popups`, `Api0_11` adds shards, `Api1_0` adds hidden stations, `RadioXL/TrafficChanged` and `RadioXL/SegmentStarted`, and `Api1_2` adds the
   per-station traffic switch and shards-only stations. A marker is never removed, and a new
   one comes only with a release that adds to the API.

## Reading

### Stations

| Function | Returns |
| --- | --- |
| `Version()` | `Int32` |
| `IsReady()` | `Bool`, true once every station is read |
| `Stations()` | `array<CName>`, every station, vanilla and custom, in dial order |
| `StationName(station)` | `String`, the label the game shows, frequency first |
| `StationFrequency(station)` | `Float`, `-1` for an unknown station |
| `StationDialPosition(station)` | `Int32`, from 0. Moves when a station mod is added |
| `StationIcon(station)` | `TweakDBID` of the station's `UIIcon` record |
| `IsCustomStation(station)` | `Bool` |
| `RegisterStation(name)` | nothing. Kept so a RadioXL 0.1.0 station's script compiles; it logs the name and creates no station |
| `StationMod(station)` | `String`, the folder the station's manifest is installed in; `""` for vanilla |
| `StationHasNews(station)` | `Bool`, true for every vanilla station |
| `StationDescription(station)` | `String` in the player's language; `""` when none, which every vanilla station is |
| `StationExtension(station, mod)` | `String`, the JSON the station carries for your mod; `""` when none. See [Station data for your mod](#station-data-for-your-mod) |
| `IsStreamStation(station)` | `Bool` |
| `StreamState(station)` | `RadioXLStreamState`: `NotStream`, `Blocked` (AudioXL.ini does not allow http), `Connecting`, `Live`, `Failed` |

### Songs

| Function | Returns |
| --- | --- |
| `Tracks(station)` | `array<CName>`, the station's songs, idents left out. Includes songs a quest adds during play |
| `Idents(station)` | `array<CName>`, the station's idents, jingles and ads |
| `TrackTitle(track)` | `String` in the player's language; an untitled song answers its event name |
| `TrackLength(track)` | `Float` seconds. A vanilla song's is its schedule slot, a little under the recording. `0` for a song another mod adds to a vanilla station through `AudioXLAPI.RegisterEventRow`: AudioXL offers no way to read that length back |
| `TrackFile(track)` | `String`, a custom song's audio file, full path; `""` for vanilla songs and streams |
| `TrackGain(track)` | `Float`, the level RadioXL plays a custom song at; `1` for vanilla |
| `IsStreamingFriendly(track)` | `Bool`, the game's own Streamer Mode flag |

### The player's choices

| Function | Returns |
| --- | --- |
| `SongState(track)` | `RadioXLSongState`: `On`, `Off`, `StreamerOff` (hidden while Streamer Mode is on) |
| `IsSongPlayable(track)` | `Bool`, whether RadioXL would play it now. **Check this before playing a song of your own**: it is false for a song the player switched off |
| `MyStation()` | `CName`, `n"None"` when unset |
| `IsStationSkipped(station)` | `Bool`, whether the station keys step over it |
| `IsStationHidden(station)` | `Bool`, whether the station is hidden: it never plays, on any radio |
| `IsStationOnTraffic(station)` | `Bool`, whether traffic cars may pick the station: a custom station's own switch, true for the game's. `TrafficStations()` and hiding the station apply on top of it |
| `IsShardsOnlyStation(station)` | `Bool`, whether the station's manifest gives its songs to shards and All songs only. No radio tunes it, `TuneStation` and `SetMyStation` refuse it, and `StationFrequency` is -1. `Stations()` lists it |
| `IdentsMuted()`, `NewsMuted()` | `Bool` |
| `SilencedBy()` | `array<CName>`, the restrictions silencing the Radioport now, by `PocketRadioRestrictions` member name such as `PhoneCall`. A restriction held only by situations the player switched off is not listed |

### Sound

The Sound tab and each station's equaliser. A preset is named by its file's `name`; `"Custom"` is the
global equaliser's nine custom bands.

| Function | Returns |
| --- | --- |
| `EqPresets()` | `array<String>`, every loaded preset, Flat first |
| `EqPreset()` | `String`, the global equaliser: a preset's name or `"Custom"` |
| `PerStationEq()` | `Bool`, on: every station plays its own equaliser; off: every station plays the global one |
| `StationEqPreset(station)` | `String`, the choice saved for the station: a preset's name, `"Custom"` for its own bands, `""` for none, in which case it plays RadioXL's suggestion, else Flat, while `PerStationEq()` is on |
| `StationEqBand(station, band)` | `Int32`, one of the station's own bands in dB, heard while it is on `"Custom"` |
| `SuggestedEqPreset(station)` | `String`, RadioXL's suggestion for one of the game's stations, `""` for none or when that preset is not loaded |
| `ActiveEqPreset()` | `String`, the preset the radio playing now uses: its station's own while `PerStationEq()` is on, else the global one |
| `EqBand(band)` | `Int32`, a custom band's gain in dB, -12 to 12. Bands 0 to 8 are 63, 125, 250, 500 Hz, 1, 2, 4, 8 and 16 kHz |
| `Processing()` | `RadioXLProcessing`: `Off`, `Broadcast` (every stage), `Custom` (each stage's own switch) |
| `ProcessingStage(stage)` | `Bool`, a `RadioXLProcessingStage` (`Agc`, `PeakCompressor`, `Limiter`) switch, used while `Processing()` is `Custom` |
| `Boost()` | `Int32`, dB above the game's own level, 0 to 12 |

### Mute switches and traffic

Every mute switch defaults to true, the game's own behaviour.

| Function | Returns |
| --- | --- |
| `SituationMuted(situation)` | `Bool`, whether the radio is silenced in a `RadioXLSituation`, as the game does: `Calls`, `Scenes`, `DrivingScenes`, `Clubs`, `SafeAreas`, `Quests` |
| `MixMuted(mix)` | `Bool`, whether the radio is lowered or muted in a `RadioXLMix` part of the mix, as the game does: `CombatMusic`, `PoliceMusic`, `Voices`, `Megabuilding`, `Menus`, `PauseMenu`, `Popups`, `WorldVoices` (world, shop and traffic radios while anyone speaks) |
| `TrafficStations()` | `RadioXLTrafficMode`: `Shared` (cars whose list holds the stations most cars share), `All`, `Off` |
| `RandomWorldRadios()` | `Bool`, whether a world radio or jukebox that starts at random may land on a custom station |
| `RandomStreams()` | `Bool`, whether that pick may land on a stream station |

### Shards

| Function | Returns |
| --- | --- |
| `ShardStation()` | `CName`, the station shards play on |
| `Shards()` | `array<String>`, the player's shards by name, in their list order. All songs (`""`) isn't listed |
| `ShardSongs(name)` | `array<CName>`, a shard's songs as track names. `""` gives every song All songs holds now |
| `IsShardInOrder(name)` | `Bool`, true when the shard plays in order, false when it shuffles |
| `SlottedShard()` | `String`, the shard in the slot. `""` is All songs |

### What is playing

| Function | Returns |
| --- | --- |
| `Receiver()` | `RadioXLReceiverKind`: `None`, `Vehicle`, `Radioport` |
| `CurrentStation()`, `CurrentTrack()` | `CName`, `n"None"` with no radio on |
| `Position(station)` | `Float`, seconds into the station's current song. A station runs whether or not anyone listens. `-1` when unreadable |
| `Remaining(station)` | `array<CName>`, songs not yet played this cycle. The station picks among them at random, so the order means nothing |
| `History()` | `array<CName>`, the songs played on the current station, oldest first, at most 32 |
| `HistoryCursor()` | `Int32`, the song in `History()` playing now; before the end after a previous-song press |

## Changing things

Each one returns `Bool`: false when nothing happened (no radio on, an unknown name, a refused request, or the value
was already set). Song changes go through RadioXL's own song keys, so the station's schedule, its idents and the
history all stay right.

| Function | Does |
| --- | --- |
| `NextSong()`, `PreviousSong()` | what the song keys do |
| `PlaySong(station, track)` | plays a song on its station now. **Refused for a song the player switched off** |
| `NextStation()`, `PreviousStation()` | what the station keys do |
| `TuneStation(station)` | tunes the radio that is playing |
| `SetSongState(track, state)` | sets a song as the Stations tab does, and saves it. Switching off the song playing moves on |
| `SetStationSkipped(station, skipped)` | saved |
| `SetStationHidden(station, hidden)` | saved. A hidden station is off the station list, the Library and the shard builder, stepped over by every next and previous, never a world radio's or traffic car's pick, its songs leave every shard, and a radio that tunes to it moves on. `Stations()` still lists it. The shard station cannot be hidden |
| `SetStationOnTraffic(station, on)` | saved. Lets traffic cars pick a custom station, or keeps it off them. World radios are not affected. Refused for the game's stations and shards-only stations |
| `SetMyStation(station)` | `n"None"` clears it |
| `SetIdentsMuted(muted)`, `SetNewsMuted(muted)` | saved |
| `ShowNowPlaying(popup)` | the radio popup when `popup` is true, else the on-screen line |
| `SetEqPreset(name)` | a preset's name or `"Custom"`. Refused for a name not loaded. Saved |
| `SetPerStationEq(on)` | every station on its own equaliser (on) or on the global one (off). Saved |
| `SetStationEqPreset(station, name)` | `""` clears the station's saved choice; `"Custom"` sets its own bands, which start from what it plays the first time. Heard while `PerStationEq()` is on. Refused for an unknown station or preset. Saved |
| `SaveEqPreset(name, bands)` | writes the nine gains (dB, -24 to 24) as a new preset file in `red4ext/plugins/RadioXL/presets` and loads it. Returns `RadioXLPresetSave`: `Saved`, `BadName` (empty, over 40 characters, a space at an end, or `"Custom"`), `NameTaken` (ignoring case) or `WriteFailed` |
| `SetStationEqBand(station, band, db)` | clamped to -12 to 12. Puts the station on `"Custom"`, its other bands starting from what it played. Saved |
| `SetEqBand(band, db)` | a custom band, clamped to -12 to 12; heard while the global equaliser is `"Custom"`. Saved |
| `SetProcessing(mode)`, `SetProcessingStage(stage, on)` | saved |
| `SetBoost(db)` | clamped to 0 to 12. Saved |
| `SetSituationMuted(situation, muted)` | a restriction in force takes the change at once. Saved |
| `SetMixMuted(mix, muted)` | saved |
| `SetTrafficStations(mode)`, `SetRandomWorldRadios(on)`, `SetRandomStreams(on)` | saved |
| `SlotShard(name)` | slots the shard, tunes the radio that is playing to the shard station and starts a song from it. `""` slots All songs |
| `EjectShard()` | puts All songs back in the slot. The radio stays where it is. False when All songs is already there |

## Events

| Event name | Class | Fields |
| --- | --- | --- |
| `RadioXL/Ready` | `RadioXLReadyEvent` | `Version()`, `Stations()`: the number of stations (`Int32`) |
| `RadioXL/SongChanged` | `RadioXLSongChangedEvent` | `Station()`, `Track()`, `Receiver()`, `Requested()`: true for a key press or `PlaySong`, false for the station's own pick |
| `RadioXL/StationChanged` | `RadioXLStationChangedEvent` | `Station()`, `Previous()`, `Receiver()` |
| `RadioXL/RadioPower` | `RadioXLRadioPowerEvent` | `Receiver()`, `On()` |
| `RadioXL/CatalogRefreshed` | `RadioXLCatalogRefreshedEvent` | `Station()`, `Added()`: a quest added songs |
| `RadioXL/SongStateChanged` | `RadioXLSongStateChangedEvent` | `Track()`, `State()` |
| `RadioXL/MutesChanged` | `RadioXLMutesChangedEvent` | `Idents()`, `News()` |
| `RadioXL/Silenced` | `RadioXLSilencedEvent` | `Restriction()`, `Silenced()` |
| `RadioXL/MyStationChanged` | `RadioXLMyStationChangedEvent` | `Station()` |
| `RadioXL/StationSkipChanged` | `RadioXLStationSkipChangedEvent` | `Station()`, `Skipped()` |
| `RadioXL/StationHiddenChanged` | `RadioXLStationHiddenChangedEvent` | `Station()`, `Hidden()` |
| `RadioXL/EqChanged` | `RadioXLEqChangedEvent` | `Station()`, `Preset()`: the preset the radio plays, whenever it or the station changes |
| `RadioXL/ShardSlotted` | `RadioXLShardSlottedEvent` | `Name()`: the shard slotted, `""` for All songs |
| `RadioXL/ShardEjected` | `RadioXLShardEjectedEvent` | `Name()`: the shard that came out, because `EjectShard()` was called, All songs was picked in the Library while the shard station was playing, or the shard was removed. Changing station does not take a shard out |
| `RadioXL/ShardsChanged` | `RadioXLShardsChangedEvent` | `Name()`: a shard added, changed or removed |
| `RadioXL/SegmentStarted` | `RadioXLSegmentStartedEvent` | `Station()`, `Kind()`, `Scene()`, `Entry()`: a DJ line, a news bulletin, an ad or a station ident started on a station, heard or not. `Kind()` is a `RadioXLSegmentKind`: `Dj`, `News`, `Ad` or `Ident`. `Scene()` is the announcement scene's depot path and `Entry()` the entry it starts at; for an ident `Scene()` is empty and `Entry()` is the ident's track event, which for a vanilla station's ident can be a name with no text (compare it, never print it). `Scene()` is also empty for a scene RadioXL does not know, which is reported as `Dj` |
| `RadioXL/TrafficChanged` | `RadioXLTrafficChangedEvent` | `Mode()`, `Lists()`: RadioXL has rewritten the traffic car lists (at load, and when the traffic setting changes); `Lists()` is how many carry custom stations. A mod that edits those lists applies its edits again here |

**Redscript:** register by name. Register `RadioXL/Ready` with `sticky` set, so your mod still gets it if it loads
after RadioXL.

```swift
public class MyRadioListener extends ScriptableService {
  private cb func OnLoad() {
    let cs = GameInstance.GetCallbackSystem();
    cs.RegisterCallback(n"RadioXL/Ready", this, n"OnReady", true);
    cs.RegisterCallback(n"RadioXL/SongChanged", this, n"OnSong");
  }
  private cb func OnReady(evt: ref<RadioXLReadyEvent>) { /* safe to read now */ }
  private cb func OnSong(evt: ref<RadioXLSongChangedEvent>) {
    let title = RadioXLAPI.TrackTitle(evt.Track());
  }
}
```

**CET:** CET can't receive these events, so `Observe` the matching method on the `RadioXLEvents` service instead.
It's called with the event's fields, in the order the table lists them.

```lua
Observe("RadioXL.RadioXLEvents", "OnSongChanged", function(self, station, track, receiver, requested)
  print(station.value, track.value, requested)
end)
```

The methods are `OnReady`, `OnSongChanged`, `OnStationChanged`, `OnRadioPower`,
`OnCatalogRefreshed`, `OnSongStateChanged`, `OnMutesChanged`, `OnSilenced`, `OnMyStationChanged`,
`OnStationSkipChanged`, `OnEqChanged`, `OnShardSlotted`, `OnShardEjected`, `OnShardsChanged`, `OnTrafficChanged`, `OnStationHiddenChanged` and `OnSegmentStarted`. A CET mod that starts after `Ready` has fired checks `IsReady()` instead.

A mod that ducks its own sound under the news:

```swift
public class RadioXLDocSegments extends ScriptableService {
  private cb func OnLoad() {
    GameInstance.GetCallbackSystem().RegisterCallback(n"RadioXL/SegmentStarted", this, n"OnSegment");
  }
  private cb func OnSegment(evt: ref<RadioXLSegmentStartedEvent>) {
    if Equals(evt.Kind(), RadioXLSegmentKind.News) {
      let station = evt.Station();
    }
  }
}
```

## Station data for your mod

A station author can put data for your mod in their `station.json`, under `extensions` and your mod's
name. RadioXL passes it on as written and reads none of it.

```json
"extensions": {
  "MyMod": { "weight": 2, "districts": ["Watson", "Kabuki"] }
}
```

`RadioXLAPI.StationExtension(station, "MyMod")` returns `{"weight":2,"districts":["Watson","Kabuki"]}`.
Parse it with any JSON reader. Choose your mod's key once and tell station authors what goes in it.

## Recipe: a pool of songs to play yourself

A mod playing station songs somewhere else (NPC car stereos, a jukebox) builds its pool like this, so
a song the player switched off never plays:

```swift
let pool: array<CName>;
let stations = RadioXLAPI.Stations();
for station in stations {
  if RadioXLAPI.IsCustomStation(station) && !RadioXLAPI.IsStreamStation(station) {
    let tracks = RadioXLAPI.Tracks(station);
    for track in tracks {
      if RadioXLAPI.IsSongPlayable(track) { ArrayPush(pool, track); }
    }
  }
}
// TrackFile(track) is the audio to register with AudioXL, TrackGain(track) the level to play it at.
```

Listen for `RadioXL/SongStateChanged` to drop a song the moment the player switches it off.

## Version history

| Version | RadioXL | Changes |
| --- | --- | --- |
| 1 | 0.6.0 | First release |
| 2 | 0.8.0 | Sound: the equaliser, its presets and each station's own preset or bands, processing and the volume boost, and `RadioXL/EqChanged`. The mute situations and mix switches. The traffic and random-pick settings (0.7.0) |
| 3 | 0.11.0 | Shards: list them and their songs, slot and eject, and `RadioXL/ShardSlotted`, `ShardEjected` and `ShardsChanged` |
| 4 | 1.0.0 | Hidden stations: `IsStationHidden`, `SetStationHidden` and `RadioXL/StationHiddenChanged`. `RadioXL/TrafficChanged`. `RadioXL/SegmentStarted` |
| 5 | 1.2.0 | A shard stays in the slot when the radio changes station, so `RadioXL/ShardEjected` no longer fires on a station change. Traffic per station: `IsStationOnTraffic`, `SetStationOnTraffic`. `IsShardsOnlyStation` |
