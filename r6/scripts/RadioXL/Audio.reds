// ======================================================================================
// Mod Name: RadioXL
// Author: Spuddeh
// Description: The AudioXL bridge - the one place this framework talks about sound.
// File Version: 1.0.0
// Credits: AudioXL by DigitalVixen.
// ======================================================================================
//
// **This framework does not decode, stream or mix anything.** AudioXL registers a file and becomes
// the authority on it: the length the station schedules against, and the Wwise id the engine posts.
// Neither is written in a station manifest, so neither can disagree with the file on disk.
//
// AudioXL is a hard requirement. Without it this file does not compile, so redscript reports the
// missing dependency before the game starts.

module RadioXL

import AudioXL.*

// **`mod_sfx_radio` is the GAME's own radio routing, and a station must use it.** An `axl_*` type is
// a 2D sound on a mixer: nothing owns it, so the radio system cannot stop it, a car cannot take it
// over from the Radioport, and it is audible at a world device whether or not that device plays.
// A station is a voice on the radio's own emitter, never a sound played alongside it.
// A second way in for the station registration. RadioXL writes its stations from its own
// Resource/Load listener; a mod that loads the cooked metadata from its OnLoad can finish the load
// before that listener exists. AudioXL hands the same resource to its patchers, so RadioXL also
// registers one. Whichever arrives first writes the stations; the other finds them done.
public class RadioXLStationPatcher extends AudioXLPatcher {
  public func Name() -> String { return "RadioXL stations"; }
  public func Apply(md: ref<audioCookedMetadataResource>) -> Void {
    let service = RadioXLService.Get();
    if IsDefined(service) { service.RegisterFrom(md); }
  }
}

public class RadioXLAudio {

  public final static func Register(event: CName, file: String, type: CName) -> Bool {
    // pitch default, distance 30: the row's attenuation reach at a world device, where a station
    // falls off with distance as a vanilla station does. At 0 it falls off about twice as fast.
    // `stream` is read for WAV only.
    // The gain argument here is stored in the engine's registry entry and never reaches the
    // samples; the level is set through SetGain below once the row exists.
    return AudioXLNative.RegisterSoundEx(event, type, file, 1.0, 0.0, 30.0,
                                         false, 0.0, 0.0, 0.0, 0.0, 0.0, true);
  }

  // **A custom sound is played by posting its TYPE's event, and a type is whatever a loaded bank
  // defines.** This framework's own bank defines `radioxl_radio`, a clone of the game's `mod_sfx_radio`
  // that cites a vanilla station's pair of Broadcast Send objects instead of that type's own, which
  // are trimmed above every station on the dial. Loading it is what makes the type postable.
  //
  // 1 is AudioXL's success and 69 is a bank already loaded; both mean the type resolves.
  public final static func LoadBankResult(path: String) -> Int32 {
    return AudioXLNative.LoadBank(path);
  }

  // The level trim on a row's samples. False when the row does not exist yet: AudioXL queues a
  // registration made before the engine's audio system is up, and a queued row has no gain to set.
  public final static func RegisterStationPatcher() -> Void {
    AudioXLAPI.RegisterPatcher(new RadioXLStationPatcher());
  }

  // The latest song title a stream sent (its ICY metadata); "" when it sent none.
  public final static func StreamTitle(event: CName) -> String {
    return AudioXLNative.StreamTitle(event);
  }

  public final static func SetGain(event: CName, gain: Float) -> Bool {
    return AudioXLNative.SetGain(event, gain);
  }

  // A stream track's file is its URL. AudioXL accepts the row at once and probes the stream on a
  // worker thread, so the row appears a moment later and SetGain waits for it.
  public final static func IsStream(file: String) -> Bool {
    let lower: String = StrLower(file);
    return StrBeginsWith(lower, "http://") || StrBeginsWith(lower, "https://");
  }

  public final static func RegisterStream(event: CName, url: String, type: CName) -> Bool {
    return AudioXLNative.RegisterSound(event, type, url, 1.0, 0.0, 30.0);
  }

  // A URL row appears once AudioXL has probed its station, which can take seconds or minutes. The
  // answer is how many URL rows are still waiting.
  public final static func PollStreams() -> Int32 {
    AudioXLNative.Poll();
    return AudioXLNative.PendingRemote();
  }

  // False means every URL row is refused: AudioXL.ini, which only the player edits, turns http on
  // and lists the hosts allowed.
  // How many URL rows AudioXL is still trying to reach, without polling.
  public final static func PendingStreams() -> Int32 {
    return AudioXLNative.PendingRemote();
  }

  public final static func HttpAllowed() -> Bool {
    return AudioXLNative.HttpAllowed();
  }

  public final static func HttpStatus() -> String {
    return AudioXLNative.HttpStatus();
  }

  public final static func Has(event: CName) -> Bool {
    return AudioXLNative.Has(event);
  }

  public final static func Duration(event: CName) -> Float {
    return AudioXLNative.Duration(event);
  }

  public final static func WwiseId(event: CName) -> Uint32 {
    return AudioXLNative.WwiseId(event);
  }

  // A row in the engine's event table, added by AudioXL when the engine reads eventsmetadata.json.
  // Only takes effect from OnLoad; false once the table has loaded, or on a game version AudioXL
  // has no event table for.
  public final static func RegisterEventRow(event: CName, duration: Float) -> Bool {
    return AudioXLAPI.RegisterEventRow(event, false, duration, duration);
  }

  public final static func IsEventRegistered(event: CName) -> Bool {
    return AudioXLAPI.IsEventRegistered(event);
  }

  public final static func Available() -> Bool {
    return AudioXLNative.Available();
  }
}
