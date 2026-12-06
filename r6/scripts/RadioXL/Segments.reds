// ======================================================================================
// Mod Name: RadioXL
// Author: Spuddeh
// Description: Sends `RadioXL/SegmentStarted` for every DJ line, news bulletin, ad and station ident
//              that starts, on any station. The plugin queues each start as the engine makes it;
//              this drains the queue four times a second while a game is running.
// File Version: 1.0.0
// ======================================================================================

module RadioXL

public native func RadioXL_SegmentNext() -> Bool;
public native func RadioXL_SegmentStation() -> CName;
public native func RadioXL_SegmentKind() -> Int32;
public native func RadioXL_SegmentScene() -> String;
public native func RadioXL_SegmentEntry() -> CName;

public class RadioXLSegmentTick extends DelayCallback {
  public let owner: wref<RadioXLSegments>;
  public let generation: Int32;

  public func Call() -> Void {
    if IsDefined(this.owner) {
      this.owner.Tick(this.generation);
    }
  }
}

public class RadioXLSegments extends ScriptableSystem {
  private let m_generation: Int32;

  private func OnPlayerAttach(request: ref<PlayerAttachRequest>) -> Void {
    this.m_generation += 1;
    this.Drain();
    this.Schedule();
  }

  private func OnPlayerDetach(request: ref<PlayerDetachRequest>) -> Void {
    this.m_generation += 1;
  }

  public func Tick(generation: Int32) -> Void {
    if generation != this.m_generation { return; }
    this.Drain();
    this.Schedule();
  }

  private func Schedule() -> Void {
    let tick = new RadioXLSegmentTick();
    tick.owner = this;
    tick.generation = this.m_generation;
    GameInstance.GetDelaySystem(this.GetGameInstance()).DelayCallback(tick, 0.25, false);
  }

  private func Drain() -> Void {
    while RadioXL_SegmentNext() {
      RadioXLEvents.SegmentStarted(RadioXL_SegmentStation(),
        IntEnum<RadioXLSegmentKind>(RadioXL_SegmentKind()), RadioXL_SegmentScene(), RadioXL_SegmentEntry());
    }
  }
}
