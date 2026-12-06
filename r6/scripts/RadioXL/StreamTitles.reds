// ======================================================================================
// Mod Name: RadioXL
// Author: Spuddeh
// Description: A stream station's song title follows the stream. AudioXL keeps the latest title the
//              stream sends (its ICY metadata); every few seconds, while a stream station is playing,
//              that title becomes the text of the stream track's localization key, so whatever shows
//              the song reads the stream's current one, and the song popup shows as for any song
//              change. With no title from the stream, the track's own title from its manifest is put back.
// File Version: 1.0.0
// ======================================================================================

module RadioXL

public class RadioXLStreamTitleTick extends DelayCallback {
  public let generation: Int32;

  public func Call() -> Void {
    let self = RadioXLStreamTitles.Get();
    if IsDefined(self) { self.Tick(this.generation); }
  }
}

// A session's delay callbacks do not survive that session, and Session/Ready fires for the main
// menu and again for a loaded save, so every session starts a new chain and a generation
// retires the old one.

public class RadioXLStreamTitles extends ScriptableService {
  private let m_generation: Int32;
  private let m_slot: Int32;
  private let m_shown: String;

  public final static func Get() -> ref<RadioXLStreamTitles> {
    return GameInstance.GetScriptableServiceContainer()
      .GetService(n"RadioXL.RadioXLStreamTitles") as RadioXLStreamTitles;
  }

  public final static func Period() -> Float { return 4.0; }

  private cb func OnLoad() {
    this.m_slot = -1;
    GameInstance.GetCallbackSystem().RegisterCallback(n"Session/Ready", this, n"OnSessionReady");
  }

  private cb func OnSessionReady(event: ref<GameSessionEvent>) {
    let reqs = GameInstance.GetSystemRequestsHandler();
    if IsDefined(reqs) && reqs.IsPreGame() { return; }
    this.m_generation += 1;
    this.m_slot = -1;
    this.m_shown = "";
    this.Schedule(this.m_generation);
  }

  private func Schedule(generation: Int32) -> Void {
    let delay = GameInstance.GetDelaySystem(GetGameInstance());
    if !IsDefined(delay) { return; }
    let tick = new RadioXLStreamTitleTick();
    tick.generation = generation;
    delay.DelayCallback(tick, RadioXLStreamTitles.Period(), false);
  }

  public func Tick(generation: Int32) -> Void {
    if generation != this.m_generation { return; }
    this.Update();
    this.Schedule(generation);
  }

  private func Update() -> Void {
    let deck = RadioXLDeck.Get();
    if !IsDefined(deck) { return; }
    let r = deck.Receiver(GetGameInstance());
    let slot: Int32 = IsDefined(r) && IsDefined(r.station) ? RadioXLStreamTitles.SlotOf(r.station.name) : -1;
    if slot < 0 || !RadioXLAPI.IsStreamStation(RadioXL_StationName(slot)) { return; }
    let text: String = RadioXLStreamTitles.Clean(RadioXLAudio.StreamTitle(RadioXL_StationTrack(slot, 0)));
    if StrLen(text) == 0 {
      text = RadioXL_StationTrackTitle(slot, 0);
      if StrLen(text) == 0 { text = " "; }
    }
    if slot == this.m_slot && Equals(text, this.m_shown) { return; }
    // The first title read on a station is what was playing when it was tuned, which the tune's own
    // popup already showed. A later one is a song change.
    let changed: Bool = slot == this.m_slot;
    this.m_slot = slot;
    this.m_shown = text;
    if !RadioXL_SetText(NameToString(RadioXL_StationTrackKey(slot, 0)), text) { return; }
    RadioXLLog(s"stream title: \(RadioXL_StationName(slot)) now shows '\(text)'");
    let popup = RadioXLPopup.Get();
    if changed && IsDefined(popup) { popup.Announce(GetGameInstance(), RadioXL_StationTrackKey(slot, 0)); }
  }

  // Whitespace off both ends; a title that is only whitespace counts as none.
  private final static func Clean(title: String) -> String {
    let out: String = title;
    while StrBeginsWith(out, " ") { out = StrMid(out, 1); }
    while StrEndsWith(out, " ") { out = StrLeft(out, StrLen(out) - 1); }
    return out;
  }

  private final static func SlotOf(station: CName) -> Int32 {
    let slot: Int32 = 0;
    while slot < RadioXL_StationCount() {
      if Equals(RadioXL_StationName(slot), station) { return slot; }
      slot += 1;
    }
    return -1;
  }
}
