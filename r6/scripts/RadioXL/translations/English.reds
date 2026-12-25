// ======================================================================================
// Mod Name: RadioXL
// Author: Spuddeh
// Description: The English strings of the settings panel, and the fallback for every other
//              language. The key is the first text on each line and never changes; the second is
//              what the player reads. Station names and song titles are not here: those are the
//              station author's text and go through RadioXLTexts unchanged.
// File Version: 1.2.0
// Credits: psiberx (Codeware)
// ======================================================================================

module RadioXL.Translations

import Codeware.Localization.*

public class RadioXLEnglish extends ModLocalizationPackage {
  protected func DefineTexts() -> Void {
    this.Text("RadioXL.modName", "RadioXL");
    this.Text("RadioXL.modDesc", "Your own radio stations in Night City, as real stations of the game's own radio. Next and previous song, songs you can switch off, and the radio coming on to your station.");

    // --- tabs and sections ---
    this.Text("RadioXL.tabControls", "Controls");
    this.Text("RadioXL.tabMyStation", "My station");
    this.Text("RadioXL.tabStations", "Stations");
    this.Text("RadioXL.tabMute", "Mute");
    this.Text("RadioXL.tabSound", "Sound");
    this.Text("RadioXL.secSound", "Sound");
    this.Text("RadioXL.optBoost", "Volume boost (dB)");
    this.Text("RadioXL.secEqualiser", "Equalizer");
    this.Text("RadioXL.labEqualiser", "The equalizer is the Equalizer tab of the station selection UI.");
    this.Text("RadioXL.optEqPreset", "Preset");
    this.Text("RadioXL.tipEqPreset", "Default: Flat, the game's own sound. Applies to the car radio, the Radioport and the metro. A station set to its own preset on the Stations tab plays that one instead. Custom shows nine sliders, one per band.");
    this.Text("RadioXL.eqCustom", "Custom");
    this.Text("RadioXL.eqGlobal", "Global");
    this.Text("RadioXL.eqTitle", "Equalizer");
    this.Text("RadioXL.songsPlay", "Play");
    this.Text("RadioXL.libTitle", "Library");
    this.Text("RadioXL.tabRadio", "Radioport");
    this.Text("RadioXL.libAll", "All songs");
    this.Text("RadioXL.libCount", "{n}");
    this.Text("RadioXL.libPosition", "{i} of {n}");
    this.Text("RadioXL.libInOrder", "in order");
    // What the Library's cartridge strip lists: its title bar, and the footer hint that swaps it.
    this.Text("RadioXL.libShards", "Shards");
    this.Text("RadioXL.libStations", "Stations");
    this.Text("RadioXL.libFilter", "Filter");
    this.Text("RadioXL.libNoMatch", "No song matches the filter");
    // Edit mode.
    this.Text("RadioXL.libRepeat", "Repeat");
    this.Text("RadioXL.libEdit", "Edit");
    this.Text("RadioXL.libNew", "New shard");
    this.Text("RadioXL.libNewName", "Shard {n}");
    this.Text("RadioXL.libCreate", "Create");
    this.Text("RadioXL.libRemove", "Remove");
    this.Text("RadioXL.libClose", "Close");
    this.Text("RadioXL.libShuffled", "Shuffle");
    this.Text("RadioXL.libRename", "Rename");
    this.Text("RadioXL.bldSources", "Sources");
    this.Text("RadioXL.bldSongs", "Songs");
    this.Text("RadioXL.bldShard", "Shard");
    this.Text("RadioXL.bldNewTab", "+ New");
    this.Text("RadioXL.bldOrder", "Play order");
    this.Text("RadioXL.bldInOrder", "In order");
    this.Text("RadioXL.bldAdd", "Add");
    this.Text("RadioXL.bldUp", "Move up");
    this.Text("RadioXL.bldDown", "Move down");
    this.Text("RadioXL.bldBack", "Back");
    this.Text("RadioXL.bldSongCount", "{n} songs");
    this.Text("RadioXL.bldRenameTitle", "Rename shard");
    this.Text("RadioXL.bldRenameHint", "Enter saves the name, Esc keeps the old one");
    this.Text("RadioXL.bldSave", "Save");
    this.Text("RadioXL.bldCancel", "Cancel");
    this.Text("RadioXL.bldDelete", "Delete");
    this.Text("RadioXL.bldDeleteTitle", "Delete shard");
    this.Text("RadioXL.bldDeleteText", "Delete {name} and its {n} songs?");
    this.Text("RadioXL.bldDeleteHint", "The songs stay on their stations and in your other shards.");
    this.Text("RadioXL.bldEmpty", "No songs yet. A shard with no songs is deleted when you leave.");
    this.Text("RadioXL.eqThisStation", "This station");
    this.Text("RadioXL.eqPerStation", "Per-station EQ");
    this.Text("RadioXL.eqReset", "Reset");
    this.Text("RadioXL.eqScope", "Settings for");
    this.Text("RadioXL.eqStation", "Station");
    this.Text("RadioXL.eqNoStation", "Radio off");
    this.Text("RadioXL.eqSave", "Save as preset");
    this.Text("RadioXL.eqBoost", "Volume boost");
    this.Text("RadioXL.eqSuggested", "{preset} (suggested)");
    this.Text("RadioXL.eqBand0", "63 Hz");
    this.Text("RadioXL.eqBand1", "125 Hz");
    this.Text("RadioXL.eqBand2", "250 Hz");
    this.Text("RadioXL.eqBand3", "500 Hz");
    this.Text("RadioXL.eqBand4", "1 kHz");
    this.Text("RadioXL.eqBand5", "2 kHz");
    this.Text("RadioXL.eqBand6", "4 kHz");
    this.Text("RadioXL.eqBand7", "8 kHz");
    this.Text("RadioXL.eqBand8", "16 kHz");
    this.Text("RadioXL.secProcessing", "Processing");
    this.Text("RadioXL.labProcessing", "All three on together is the processing a radio station puts on its sound before it goes out.");
    this.Text("RadioXL.optProcessing", "Processing");
    this.Text("RadioXL.tipProcessing", "Default: Off. Broadcast evens out loudness, takes the edge off peaks and stops spikes, the way a radio station's own processing does. Custom switches each of the three on its own.");
    this.Text("RadioXL.procOff", "Off");
    this.Text("RadioXL.procBroadcast", "Broadcast");
    this.Text("RadioXL.procCustom", "Custom");
    this.Text("RadioXL.optProcAgc", "Even out loudness");
    this.Text("RadioXL.tipProcAgc", "Holds songs at a similar loudness, so a quiet track and a loud one sit closer together.");
    this.Text("RadioXL.optProcPeak", "Soften peaks");
    this.Text("RadioXL.tipProcPeak", "Takes the edge off sudden hits such as drums.");
    this.Text("RadioXL.optProcLimiter", "Limiter");
    this.Text("RadioXL.tipProcLimiter", "A ceiling for the radio's loudest moments. With the volume boost up, it keeps the radio from pulling the rest of the game down.");
    this.Text("RadioXL.optStationEq", "Equalizer");
    this.Text("RadioXL.tipStationEq", "Global follows the Sound tab's equalizer. A preset here plays on this station only. Custom gives this station nine bands of its own, starting from what it plays now.");
    this.Text("RadioXL.tipBoost", "Default: 0. Turns the car radio and the Radioport up by as much as 12 dB past the game's own maximum, on top of the Car Radio and Radioport volume settings.");
    this.Text("RadioXL.secKeys", "Keys");
    this.Text("RadioXL.secOnScreen", "On screen");
    this.Text("RadioXL.secMyStation", "My station");
    this.Text("RadioXL.secTalk", "Station talk");
    this.Text("RadioXL.secMuteWhen", "Mute the radio when...");
    this.Text("RadioXL.grpRadioportModifiers", "Radioport modifiers");
    this.Text("RadioXL.grpRadioport", "Radioport keys");
    this.Text("RadioXL.grpPopupKeys", "Station selection UI keys");
    this.Text("RadioXL.labPopupKeys", "Unbound, each uses the game's own key. A key bound here works as well, while the station selection UI is open.");
    this.Text("RadioXL.keyUiPreviousTab", "Previous tab");
    this.Text("RadioXL.tipUiPreviousTab", "Radioport, Library and Equalizer, round in a ring. The game's key is 1 (LB on a pad).");
    this.Text("RadioXL.keyUiNextTab", "Next tab");
    this.Text("RadioXL.tipUiNextTab", "Radioport, Library and Equalizer, round in a ring. The game's key is 3 (RB on a pad).");
    this.Text("RadioXL.keyUiPreviousColumn", "Left");
    this.Text("RadioXL.tipUiPreviousColumn", "The previous page of shards in the Library, the column to the left in the shard builder, and volume down on the Radioport tab. The game's key is A.");
    this.Text("RadioXL.keyUiNextColumn", "Right");
    this.Text("RadioXL.tipUiNextColumn", "The next page of shards in the Library, the column to the right in the shard builder, and volume up on the Radioport tab. The game's key is D.");
    this.Text("RadioXL.keyUiPlay", "Play or select");
    this.Text("RadioXL.tipUiPlay", "Plays the song or station under the cursor. The game's key is E.");
    this.Text("RadioXL.keyUiMode", "Switch list");
    this.Text("RadioXL.tipUiMode", "Shards or stations in the Library, shuffled or in order in the shard builder. The game's key is Tab.");
    this.Text("RadioXL.keyUiAdd", "Add");
    this.Text("RadioXL.tipUiAdd", "Opens the shard builder from the Library, and adds or removes the song under the cursor in it. The game's key is R.");
    this.Text("RadioXL.keyUiRename", "Rename shard");
    this.Text("RadioXL.tipUiRename", "In the shard builder. The game's key is T.");
    this.Text("RadioXL.keyUiDelete", "Delete shard");
    this.Text("RadioXL.tipUiDelete", "In the shard builder. The game's key is X.");
    this.Text("RadioXL.keyUiRepeat", "Repeat song");
    this.Text("RadioXL.tipUiRepeat", "In the Library. The game's key is U.");
    this.Text("RadioXL.keyUiBack", "Back or close");
    this.Text("RadioXL.tipUiBack", "Leaves the shard builder, or closes the station selection UI. The game's key is C.");
    this.Text("RadioXL.grpModifiers", "Modifiers");

    // --- keys ---
    this.Text("RadioXL.labKeys1", "One set of keys for both radios.");
    this.Text("RadioXL.labKeys2", "In a vehicle they act on the vehicle radio. On foot, on the Radioport.");
    this.Text("RadioXL.labKeys5", "Next draws a song the way the station does: every song once before any repeats. Previous goes back, and next after that goes forward again.");
    this.Text("RadioXL.labKeys3", "Press a key or a controller button to bind one. Escape clears it.");
    this.Text("RadioXL.labKeys4", "A key the game already uses keeps doing what the game says.");
    this.Text("RadioXL.keyNext", "Next song");
    this.Text("RadioXL.keyPrevious", "Previous song");
    this.Text("RadioXL.keyNextStation", "Next station");
    this.Text("RadioXL.keyPreviousStation", "Previous station");
    this.Text("RadioXL.keyShowPopup", "Show what's playing");
    this.Text("RadioXL.keyRepeat", "Repeat this song");
    this.Text("RadioXL.keyNever", "Never play this song again");
    this.Text("RadioXL.keyMyStation", "Jump to my station");
    this.Text("RadioXL.tipStationKeys", "Moves along the dial in the same order the radio does, skipping the stations set aside on the Stations tab. Unbound by default.");
    this.Text("RadioXL.tipShowPopup", "Puts the radio popup on screen for the song playing now. Unbound by default.");
    this.Text("RadioXL.tipRepeat", "The song playing starts again each time it ends, until you press the key again or change station. Next and previous song still work, and the song you land on repeats. Other radios on the same station hear it too. Unbound by default.");
    this.Text("RadioXL.tipNever", "Switches the song that is playing off and moves on, so you never have to find it on the Stations tab. Unbound by default.");
    this.Text("RadioXL.tipMyStation", "Tunes to the station set on the My station tab, whether or not the automatic tuning is switched on. Unbound by default.");
    this.Text("RadioXL.optUseModifiers", "Hold a modifier with the keys");
    this.Text("RadioXL.tipUseModifiers", "Gives every key a second row: a key that must be held down with it. A key with its modifier held wins over the same key bound on its own, so F3 can be the next song and Shift+F3 the next station.");
    this.Text("RadioXL.modNext", "Next song modifier");
    this.Text("RadioXL.modPrevious", "Previous song modifier");
    this.Text("RadioXL.modNextStation", "Next station modifier");
    this.Text("RadioXL.modPreviousStation", "Previous station modifier");
    this.Text("RadioXL.modShowPopup", "Show what's playing modifier");
    this.Text("RadioXL.modRepeat", "Repeat this song modifier");
    this.Text("RadioXL.modNever", "Never play this song again modifier");
    this.Text("RadioXL.modMyStation", "Jump to my station modifier");
    this.Text("RadioXL.tipModifier", "Held down with the key above.");
    this.Text("RadioXL.optSeparateRadioport", "Separate keys for the Radioport");
    this.Text("RadioXL.tipSeparateRadioport", "Gives the Radioport its own set of keys, used on foot instead of the set above.");
    this.Text("RadioXL.labRadioport", "Off, the keys above serve the Radioport too.");

    // --- on screen ---
    this.Text("RadioXL.optNotifyRadioport", "Show the song on the Radioport");
    this.Text("RadioXL.tipNotifyRadioport", "Shows the vehicle radio's song popup when a song changes on the Radioport.");
    this.Text("RadioXL.optNotifyOnscreen", "Show the song as an on-screen message");
    this.Text("RadioXL.tipNotifyOnscreen", "Shows the station and song at the left of the screen when a song changes.");

    // --- my station ---
    this.Text("RadioXL.optRemember", "Tune to my station");
    this.Text("RadioXL.tipRemember", "When the radio comes on, tune it to the station below.");
    this.Text("RadioXL.optStation", "Station");
    this.Text("RadioXL.tipStation", "Remembered by name, so it stays the same station when station mods are added or removed.");
    this.Text("RadioXL.dropNone", "None");
    this.Text("RadioXL.optPlayOnEnter", "When getting into a car");
    this.Text("RadioXL.tipPlayOnEnter", "Tune when you sit in the driver's seat. A car radio that is off is switched on.");
    this.Text("RadioXL.optPlayOnVehiclePowerOn", "When the car radio is switched on");
    this.Text("RadioXL.tipPlayOnVehiclePowerOn", "Tune when you turn the vehicle radio on.");
    this.Text("RadioXL.optPlayOnPocketPowerOn", "When the Radioport is switched on");
    this.Text("RadioXL.tipPlayOnPocketPowerOn", "Tune when you turn the Radioport on.");
    this.Text("RadioXL.optIgnorePocket", "Even if the Radioport is on");
    this.Text("RadioXL.tipIgnorePocket", "Tune the car radio even when the Radioport is already playing another station.");

    // --- stations ---
    this.Text("RadioXL.labStations1", "One section per station, in dial order.");
    this.Text("RadioXL.labStations2", "A song set to Off is skipped whenever it comes up.");
    this.Text("RadioXL.labStations3", "Off while streaming is skipped only while the game's Streamer Mode is on.");
    this.Text("RadioXL.labStations4", "Songs the game marks as not streamer friendly start there. A station mod's songs start On.");
    this.Text("RadioXL.labStations5", "A station with every song off plays as normal.");
    this.Text("RadioXL.noteStreamerOn", "Streamer Mode is ON. Songs set to Off while streaming are marked and are being skipped.");
    this.Text("RadioXL.noteStreamerOff", "Streamer Mode is off. Songs set to Off while streaming are playing normally.");
    this.Text("RadioXL.noteNoCatalog", "The station list is read when a game is loaded. Load a save and open this panel again.");
    this.Text("RadioXL.optTrafficStations", "Custom stations on traffic cars");
    this.Text("RadioXL.tipTrafficStations", "Which passing cars are tuned to a custom station. Police cars keep the scanner either way. The game does not play a passing car's radio. Install Audible Traffic Radios to hear it.");
    this.Text("RadioXL.labTrafficMost", "Most cars: the cars that play the same nine of the game's stations. A few cars are set to a genre of their own and keep it; Every car adds custom stations to those too.");
    this.Text("RadioXL.trafficMost", "Most cars");
    this.Text("RadioXL.trafficAll", "Every car");
    this.Text("RadioXL.trafficOff", "Off");
    this.Text("RadioXL.optRandomWorldRadios", "World radios can start on a custom station");
    this.Text("RadioXL.tipRandomWorldRadios", "Radios and jukeboxes around the city that start on a random station can land on a custom one. A radio picks once, the first time it is set up, and keeps that station in your save, so one already set up keeps the station it has. A jukebox picks again each time it loads.");
    this.Text("RadioXL.optRandomStreams", "Include stations that stream");
    this.Text("RadioXL.optStreamWarnings", "Warn about stream setup problems");
    this.Text("RadioXL.tipStreamWarnings", "A red alert when a stream station can't play because AudioXL.ini does not allow it yet, naming the line to add. A station that is down shows no alert.");
    this.Text("RadioXL.tipRandomStreams", "Traffic cars and world radios can pick a station that streams. While one plays it, that station's connection stays open.");
    this.Text("RadioXL.optImpulseInAllSongs", "Impulse's DJ set in All songs");
    this.Text("RadioXL.tipImpulseInAllSongs", "All songs is the shard that holds every song on every station. Impulse plays one long DJ set as a single track, and it joins All songs only while this is on.");
    this.Text("RadioXL.optHideStation", "Hide this station");
    this.Text("RadioXL.tipHideStation", "The station never plays, as if it were removed: it is off the station list, the Library and the shard builder, every next and previous station steps over it, world radios and traffic never pick it, and its songs leave your shards. A radio that lands on it moves to the next station. A station a quest tunes, or one a radio or jukebox is set up to always play, still plays.");
    this.Text("RadioXL.optStationTraffic", "Traffic cars can play this station");
    this.Text("RadioXL.tipStationTraffic", "Off, no passing car picks this station, and your own car does not start on it by chance. World radios are not affected. Custom stations on traffic cars, above, has to be on for this to matter.");
    this.Text("RadioXL.optSkipStation", "Keys step over this station");
    this.Text("RadioXL.tipSkipStation", "The next and previous station keys skip it. It can still be picked from the radio itself.");
    this.Text("RadioXL.songOn", "On");
    this.Text("RadioXL.songOff", "Off");
    this.Text("RadioXL.songStreamerOff", "Off while streaming");
    this.Text("RadioXL.noteHidden", "hidden now");
    this.Text("RadioXL.noteRepeatOn", "Repeating:");
    this.Text("RadioXL.noteRepeatOff", "Repeat is off");
    this.Text("RadioXL.noteNeverAgain", "Switched off:");

    // --- a stream station that cannot play; {station} is its name, {host} the host to allow ---
    this.Text("RadioXL.warnStreamOff", "RadioXL: {station} can't play. Streams are off in AudioXL.ini: set allowHttpConnections = true.");
    this.Text("RadioXL.warnStreamHost", "RadioXL: {station} can't play. Add allowedHost = {host} to AudioXL.ini.");

    // --- mute ---
    this.Text("RadioXL.optMuteIdents", "Mute station idents");
    this.Text("RadioXL.tipMuteIdents", "The station's own spot between songs: its name, its frequency and whatever its host says over them. Applies from the next song.");
    this.Text("RadioXL.optMuteNews", "Mute DJ announcements");
    this.Text("RadioXL.tipMuteNews", "Everything that takes a slot between your songs: Stanley's news, Maximum Mike's song intros and Growl FM's Ash. Kurt Hansen's Dogtown broadcasts are left alone. Takes effect straight away, and switching it back puts the sound in place exactly as it was.");
    this.Text("RadioXL.labMuteWhen1", "Every switch is on by default, which is what the game does.");
    this.Text("RadioXL.labMuteWhen2", "Off, the radio keeps playing through it, on every station, the game's own included.");
    this.Text("RadioXL.grpMuteSwitchedOff", "The game switches the Radioport off");
    this.Text("RadioXL.labMuteRadioport", "These act on the Radioport.");
    this.Text("RadioXL.grpMuteSound", "Other sound takes over");
    this.Text("RadioXL.grpMuteScreens", "A screen is open");
    this.Text("RadioXL.labMuteSound", "These act in the car and on the Radioport, except H10's music, which reaches only the Radioport, and voices near a world radio.");
    this.Text("RadioXL.labMuteBoth", "These act in the car and on the Radioport.");
    this.Text("RadioXL.muteCalls", "A call is in progress");
    this.Text("RadioXL.tipMuteCalls", "Default: on. A phone or holo call, from the moment it connects until it ends, and a story moment that blocks calling or texting.");
    this.Text("RadioXL.muteScenes", "A scene is playing");
    this.Text("RadioXL.tipMuteScenes", "Default: on. A conversation or cutscene that takes some control away, sleeping in a bed included, and the hold-to-skip prompt during one. V's apartment in Megabuilding H10 is staged as a scene, so this switch covers it.");
    this.Text("RadioXL.muteDrivingScenes", "A driving scene is playing");
    this.Text("RadioXL.tipMuteDrivingScenes", "Default: on. A scripted ride or drive, such as a Delamain trip or a drive where a character talks to you, and a vehicle set to switch the Radioport off.");
    this.Text("RadioXL.muteClubs", "You are inside a club");
    this.Text("RadioXL.tipMuteClubs", "Default: on. Clubs play their own music. Also covers the scene at a club's door.");
    this.Text("RadioXL.muteSafeAreas", "You are in a weapons-free area");
    this.Text("RadioXL.tipMuteSafeAreas", "Default: on. A place where V's weapons are put away, such as your bought apartments. V's apartment in Megabuilding H10 is under A scene is playing instead.");
    this.Text("RadioXL.muteQuests", "A quest has blocked the radio");
    this.Text("RadioXL.muteCombatMusic", "Combat music is playing");
    this.Text("RadioXL.tipMuteCombatMusic", "Default: on. Combat music silences the radio, in the car and on the Radioport. Changed during a fight, it applies from the next one.");
    this.Text("RadioXL.mutePoliceMusic", "Police music is playing");
    this.Text("RadioXL.tipMutePoliceMusic", "Default: on. Police chase music silences the radio, in the car and on the Radioport. Changed during a chase, it applies from the next one.");
    this.Text("RadioXL.muteVoices", "Someone is speaking");
    this.Text("RadioXL.muteWorldVoices", "Someone is speaking near a world radio");
    this.Text("RadioXL.tipMuteWorldVoices", "Default: on. World radios, shop radios and traffic car radios are turned down and muffled while anyone speaks: conversations, calls, scenes.");
    this.Text("RadioXL.tipMuteVoices", "Default: on. The radio is turned down and muffled while anyone speaks: conversations, calls, the police scanner. In the car and on the Radioport.");
    this.Text("RadioXL.muteMegabuilding", "Megabuilding H10's music is playing");
    this.Text("RadioXL.tipMuteMegabuilding", "Default: on. In H10's halls and lifts the building's own music turns the Radioport down until it is silent.");
    this.Text("RadioXL.muteMenus", "A gameplay menu is open");
    this.Text("RadioXL.mutePauseMenu", "The pause menu is open");
    this.Text("RadioXL.mutePopups", "A wheel, popup or quickhack screen is open");
    this.Text("RadioXL.tipMutePopups", "Default: on. The radio is silent while the radial menu, the weapon wheel, the quickhack screen, the RCF menu, a game popup or a menu another mod opens over the game is open. In the car and on the Radioport.");
    this.Text("RadioXL.tipMutePauseMenu", "Default: on. The radio is silent while the pause menu (Esc) is open. In the car and on the Radioport. Changed with the pause menu open, it applies from the next time it opens.");
    this.Text("RadioXL.tipMuteMenus", "Default: on. The radio is turned down and muffled while the inventory, map or another gameplay menu is open. In the car and on the Radioport. Changed with a menu open, it applies from the next one.");
    this.Text("RadioXL.tipMuteQuests", "Default: on. A story moment in which a quest switches the radio off, blocks fast travel or takes your weapons away.");
  }
}
