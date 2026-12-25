// ======================================================================================
// Mod Name: RadioXL
// Author: Spuddeh
// Description: Puts custom stations among the random picks: traffic car radios and world radios
//              set to start on a random station.
// File Version: 1.2.0
// ======================================================================================
//
// A traffic car picks its station from its own vehicle metadata's `matchingStartupRadioStations`
// (`TrafficVehicleEmitter::PlayRadio`); a station missing from that list is never picked. Most cars
// share one list of nine vanilla stations, and a few carry a themed one. RadioXL only adds and
// removes its own stations: each change takes the list as it is now, drops every custom station
// from it and appends the ones the setting wants, so another mod's edits to a list stay in place
// whichever loads first, and Off leaves the list without RadioXL's stations.
//
// The same list feeds the player's car when its radio switches on with no station set: that pick
// copies only as many entries as the vanilla roster holds (a stack buffer in the receiver's turn-on
// block), so a custom station appended past them is never that car's first station unless the
// plugin's startup pick (Startup.hpp) replaces the copy. A traffic car's
// own pick (`RadioSystem::GetRandomStation`) reads the whole list.
//
// A world radio set to randomise picks once, in script, the first time its device initialises,
// and saves the station's enum value with the device. A jukebox picks again on every attach.

module RadioXL

public enum RadioXLTrafficMode {
  Off = 0,
  Shared = 1,
  All = 2
}

public class RadioXLTrafficList {
  public let vehicle: ref<audioVehicleMetadata>;
  // Whether the list is one of the shared ones, decided from the list as the game cooked it, so a
  // vanilla station another mod later takes off it does not make it themed.
  public let shared: Bool;
  // Vanilla stations RadioXL took off this list because they are hidden, put back when shown again.
  public let removed: array<CName>;
}

public class RadioXLTraffic extends ScriptableService {

  private let m_lists: array<ref<RadioXLTrafficList>>;
  private let m_files: array<Int32>;
  private let m_streams: array<Int32>;
  private let m_mode: RadioXLTrafficMode = RadioXLTrafficMode.Shared;
  private let m_worldRadios: Bool = true;
  private let m_allowStreams: Bool = false;

  public final static func Get() -> ref<RadioXLTraffic> {
    return GameInstance.GetScriptableServiceContainer()
      .GetService(n"RadioXL.RadioXLTraffic") as RadioXLTraffic;
  }

  // The nine stations most vanilla cars list. A list holding all nine is a shared one; any other
  // list is themed, and Shared leaves it alone.
  private final static func SharedStations() -> array<CName> {
    return [
      n"radio_station_01_att_rock", n"radio_station_02_aggro_ind", n"radio_station_03_elec_ind",
      n"radio_station_04_hiphop", n"radio_station_05_pop", n"radio_station_07_aggro_techno",
      n"radio_station_09_downtempo", n"radio_station_10_latino", n"radio_station_11_metal"
    ];
  }

  // Called once, as the cooked metadata loads. `slots` are the custom stations that exist in it.
  public func Capture(cooked: ref<audioCookedMetadataResource>, slots: array<Int32>,
                      streams: array<Int32>) -> Void {
    if ArraySize(this.m_lists) > 0 { return; }
    this.m_streams = streams;
    for slot in slots {
      if !ArrayContains(streams, slot) { ArrayPush(this.m_files, slot); }
    }
    for entry in cooked.entries {
      let vehicle = entry as audioVehicleMetadata;
      if IsDefined(vehicle) && vehicle.hasRadioReceiver && this.Takes(vehicle.matchingStartupRadioStations) {
        let list = new RadioXLTrafficList();
        list.vehicle = vehicle;
        list.shared = RadioXLTraffic.HoldsAll(vehicle.matchingStartupRadioStations, RadioXLTraffic.SharedStations());
        ArrayPush(this.m_lists, list);
      }
    }
    this.Apply();
  }

  public func Set(mode: RadioXLTrafficMode, worldRadios: Bool, allowStreams: Bool) -> Void {
    this.m_worldRadios = worldRadios;
    if Equals(mode, this.m_mode) && Equals(allowStreams, this.m_allowStreams) { return; }
    this.m_mode = mode;
    this.m_allowStreams = allowStreams;
    this.Apply();
  }

  // The custom stations a random pick may land on, as slots: none that are off the dial.
  public func Candidates() -> array<Int32> {
    let slots: array<Int32>;
    for slot in this.m_files {
      if !RadioXLHidden.IsOffDial(RadioXL_StationName(slot)) { ArrayPush(slots, slot); }
    }
    if this.m_allowStreams {
      for slot in this.m_streams {
        if !RadioXLHidden.IsOffDial(RadioXL_StationName(slot)) { ArrayPush(slots, slot); }
      }
    }
    return slots;
  }

  // The hidden stations, or the stations kept off traffic, changed.
  public func Refresh() -> Void {
    if ArraySize(this.m_lists) > 0 { this.Apply(); }
  }

  public func WorldRadios() -> Bool {
    return this.m_worldRadios;
  }

  // An empty list means the car plays nothing, and a police list plays the scanner; neither takes
  // a music station.
  private func Takes(list: array<CName>) -> Bool {
    return ArraySize(list) > 0 && !ArrayContains(list, n"radio_station_police");
  }

  private final static func HoldsAll(list: array<CName>, wanted: array<CName>) -> Bool {
    for name in wanted {
      if !ArrayContains(list, name) { return false; }
    }
    return true;
  }

  // Every custom station's name, whether or not the setting wants it on a list.
  private final static func Ours() -> array<CName> {
    let names: array<CName>;
    let slot: Int32 = 0;
    while slot < RadioXL_StationCount() {
      ArrayPush(names, RadioXL_StationName(slot));
      slot += 1;
    }
    return names;
  }

  private func Apply() -> Void {
    let added: array<CName>;
    if !Equals(this.m_mode, RadioXLTrafficMode.Off) {
      let controls = RadioXLControls.Get();
      for slot in this.Candidates() {
        let name: CName = RadioXL_StationName(slot);
        if !IsDefined(controls) || controls.IsStationOnTraffic(name) { ArrayPush(added, name); }
      }
    }
    let ours: array<CName> = RadioXLTraffic.Ours();
    let changed: Int32 = 0;
    for list in this.m_lists {
      let stations: array<CName>;
      for name in list.vehicle.matchingStartupRadioStations {
        if ArrayContains(ours, name) {
          // RadioXL's own stations are put back below, as the setting wants them.
        } else if RadioXLHidden.IsHiddenName(name) {
          if !ArrayContains(list.removed, name) { ArrayPush(list.removed, name); }
        } else {
          ArrayPush(stations, name);
        }
      }
      let back: array<CName>;
      for name in list.removed {
        if RadioXLHidden.IsHiddenName(name) {
          ArrayPush(back, name);
        } else if !ArrayContains(stations, name) {
          ArrayPush(stations, name);
        }
      }
      list.removed = back;
      if ArraySize(added) > 0 && (list.shared || Equals(this.m_mode, RadioXLTrafficMode.All)) {
        for name in added {
          if !ArrayContains(stations, name) { ArrayPush(stations, name); }
        }
        changed += 1;
      }
      list.vehicle.matchingStartupRadioStations = stations;
    }
    RadioXLLog(s"traffic: \(ArraySize(added)) custom station(s) on \(changed) of \(ArraySize(this.m_lists)) vehicle list(s), mode \(EnumInt(this.m_mode)), streams \(this.m_allowStreams)");
    RadioXLEvents.TrafficChanged(this.m_mode, changed);
  }
}

// Vanilla draws evenly from its stations, less Samizdat. Each custom station is one more equal
// share of the draw.
// A hidden station is drawn again, a few times, then replaced by the next station along the dial.
@wrapMethod(RadioStationDataProvider)
public final static func GetRandomStation() -> ERadioStationList {
  let random = RadioXLTraffic.Get();
  let tries: Int32 = 0;
  while tries < 8 {
    let station: ERadioStationList;
    if !IsDefined(random) || !random.WorldRadios() {
      station = wrappedMethod();
    } else {
      let slots: array<Int32> = random.Candidates();
      let vanilla: Int32 = RadioXLDial.VanillaCount() - 1;
      let pick: Int32 = RandRange(0, vanilla + ArraySize(slots));
      if pick < vanilla {
        station = wrappedMethod();
      } else {
        station = IntEnum<ERadioStationList>(RadioXL_SlotEnum(slots[pick - vanilla]));
        RadioXLLog(s"world radio: random start on \(RadioXL_StationName(slots[pick - vanilla]))");
      }
    }
    if !RadioXLHidden.IsHidden(EnumInt(station)) || tries == 7 {
      return IntEnum<ERadioStationList>(RadioXLHidden.Visible(EnumInt(station), true));
    }
    tries += 1;
  }
  return wrappedMethod();
}
