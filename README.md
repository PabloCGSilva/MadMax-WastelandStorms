# Mad Max – Wasteland Storms (v0.9.4-beta1)

Storms in Mad Max only roll in once every 2 to 2.5 hours of play, so most
sessions never see one. **Wasteland Storms** lets you choose how often they
come, which kind they are, or switch them off; it can keep one storm going
for good, and it puts the desert's dust devils, the game's wind and the time
of day under your control too.

It uses the game's own storm commands, so every storm is a real one: the same
sandstorms and thunderstorms, the same debris, the same loot in the eye of the
storm.

**This is a beta.** Back up your saves before trying it.

## What's new in 0.9.4-beta1

* **Time of day** (F8): hold the clock at 06:00, 09:00, 12:00, 15:00, 18:00,
  21:00 or midnight, or leave it to the game.
* **Clock speed** (Ctrl+Numpad 9): from a quarter of the game's speed to ten
  times as fast. On a held hour it lets the clock run on from there.

## What was new in 0.9.3-beta1

* **No storms**: switches off every storm, the game's own included.
* **Permanent**: a storm that does not end.
* **Storm type** (F6): any, sandstorms only or thunderstorms only.
* **Dust devils** (F7 and Ctrl+Numpad): on/off, and how many, how often, how
  big, how long they last and how far away they appear.
* **The game's wind** (Ctrl+Numpad 8): from calm to four times as strong.
* The preset formerly called **Off** is now **Vanilla** (an existing
  `Preset=Off` keeps working).

## Keys

| Key | What it does |
|---|---|
| **F5** | Storm preset (see below) |
| **F6** | Storm type: Any storm / Sandstorms / Thunderstorms |
| **F7** | Dust devils on / off |
| **Ctrl+Numpad 1–7** | Dust devil tuning (see below) |
| **Ctrl+Numpad 8** | The game's wind |
| **F8** | Time of day: the game's clock / an hour held |
| **Ctrl+Numpad 9** | Clock speed |
| **Ctrl+Numpad 0** | Dust devils, wind and clock speed back to the game's own |

Every choice is shown on screen and remembered for next time. The Ctrl+Numpad
keys need NumLock on.

## Storm presets (F5)

| Preset | Clear sky between storms |
|---|---|
| **Vanilla** | the game's own storms only (every 2–2.5 hours) |
| **No storms** | none at all, the game's own included |
| **Frequent** | 4–9 minutes |
| **Uncommon** | 10–30 minutes |
| **Random** | 0–60 minutes, storms can come back to back |
| **Permanent** | a storm that does not end |

**No storms** uses the game's own storm switch (the one it uses while storms
are locked), so the game's storm cycle is held back as well; a storm that is
already on fades out in about 30 seconds. Switching to another preset turns
the game's storms back on.

**Permanent** raises a storm and keeps its own timer from running out.
Inside a stronghold, camp or other shelter the storm ends for you, as in the
game; when you walk out a new one forms.

## Storm type (F6)

**Any storm** lets the game pick, as before. **Sandstorms** or
**Thunderstorms** make every storm the mod raises that kind. The game's own
storms still pick their type themselves.

## Dust devils (F7, Ctrl+Numpad 1–7)

The whirlwinds of the desert come from three spawners (small, large and huge).
The game only makes them while the wind is strong enough, so in the vanilla
game they come and go with the wind. Each Ctrl+Numpad key goes one level up
and wraps from the highest back to the lowest; level 3 is the game's own.

| Key | Factor | Levels |
|---|---|---|
| Ctrl+Num1 | Wind they need | very strong / strong / **game** / light / even none |
| Ctrl+Num2 | Rhythm | very rare / rare / **game** / often / very often |
| Ctrl+Num3 | How many at once | ⅓ / ⅔ / **game** / ×2 / ×4 |
| Ctrl+Num4 | How long they last | ¼ / ½ / **game** / ×2 / ×4 |
| Ctrl+Num5 | How far away | ×0.25 / ×0.5 / **game** / ×2 / ×4 |
| Ctrl+Num6 | Pause after one | none / **game (0–1 s)** / 1–5 s / 5–15 s / 15–30 s |
| Ctrl+Num7 | Size | small only / **all sizes** / large and huge / huge only |

At times the game keeps the big spawners switched off (for instance while
storms are still locked early in the story). Once you change any of these
factors, the mod switches on the spawners of the size you chose.

## The game's wind (Ctrl+Numpad 8)

Calm / half / **the game's own** / twice / four times. It is the wind
everything in the game uses: vegetation, dust and sand, flames, effects and
the dust devils. Its gusts and changes keep coming, only weaker or stronger.

## Time of day (F8) and clock speed (Ctrl+Numpad 9)

**F8** goes through **the game's clock**, then 06:00 (dawn), 09:00, 12:00,
15:00, 18:00 (sunset), 21:00 and 00:00. On an hour the sky moves there at
once and the clock stands still until you choose again; it is kept across
saves and reloads. Handy for screenshots: at night there is no light to
photograph a car.

**Ctrl+Numpad 9** sets how fast the game's clock runs: a quarter, half,
**the game's own** (a whole day in 2 real hours), twice, four times or ten
times as fast. Pressed on a held hour, it lets the clock run on from that
hour at the new speed.

The mod moves the hour the same way the missions do and never changes the
day length kept in your save, so uninstalling it gives you the game's own
clock back. A mission that sets its own hour still does so; the held hour
comes back when you press F8 or load the world again.

The game's sun never stands overhead: even at noon it is 43° above the
horizon, so it is behind or beside Max rather than above him.

## How storms behave

* **Gaps start when a storm actually ends**, not when it was triggered, so
  storms never pile up on each other. The mod reads the game's weather state
  to know when a storm is over your head and when the sky has cleared.
* **Only game time counts.** Pausing, menus and alt-tab don't bring the next
  storm closer.
* **It waits for you to be outside.** Inside strongholds, interiors, camps and
  tunnels the game never raises a storm, and Gastown and the sulfur pits have
  their own atmosphere. While you are in any of those, the countdown to the
  next storm is on hold and resumes when you walk out.
* **You can outrun a storm.** A storm is a moving front: it reaches a waiting
  player about 40 seconds after it forms and lasts about 5½ minutes. Drive
  away fast enough and it never reaches you. If a storm hasn't reached you
  after two minutes it is counted as missed and the next one is scheduled
  normally — storms are never fired on top of each other.
* **No game files are changed.** Everything is done in memory while the game
  runs.

The on-screen messages use the game's own UI font, read from your game's
archives at startup (no game file is shipped with the mod). They appear in the
open world only, never inside a stronghold.

## Requirements

* Mad Max (2015, PC).
* [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases)
  by ThirteenAG — a copy (`dinput8.dll`) is included.

## Install

1. Copy `dinput8.dll` into the game folder, next to the game's exe
   (`AVAMain.exe` on GOG, `MadMax.exe` on Steam; skip if you already use the
   ASI loader, e.g. for Enhanced Convoys).
2. Copy the `scripts` folder into the game folder, so you end up with
   `<game folder>\scripts\WastelandStorms.asi` and `WastelandStorms.ini`.
   Updating from an earlier version, you can keep your own
   `WastelandStorms.ini`: the new settings start at the game's own values.
3. Start the game and load a save. Once you are outside, a message shows the
   current preset and storm type.

To uninstall, first switch the preset away from **No storms** (so the game's
own storms are on again in your save), then delete
`scripts\WastelandStorms.asi` (and the `.ini` / `.log` next to it).

## Settings

`scripts\WastelandStorms.ini` (every key is also changed in game):

```ini
[WastelandStorms]
Preset=Frequent        ; Vanilla, NoStorms, Frequent, Uncommon, Random or Permanent
StormType=Any          ; Any, Sand or Thunder
DustDevils=On          ; On or Off
Hotkey=0x74            ; key that cycles the presets (0x74 = F5, 0x75 = F6, ...)
StormTypeHotkey=0x75   ; key that cycles the storm type
DustDevilsHotkey=0x76  ; key that switches the dust devils on and off
StartupNotice=1        ; 0 hides the message shown when you enter the world
DustDevilWind=3        ; dust devil tuning, levels 1-5 (Cooldown 1-5, Size 1-4)
DustDevilRhythm=3
DustDevilCount=3
DustDevilLifetime=3
DustDevilDistance=3
DustDevilCooldown=2
DustDevilSize=2
Wind=3                 ; the game's wind: 1 calm .. 3 the game's own .. 5 four times
TimeOfDay=Game         ; Game, or the hour held: 6, 9, 12, 15, 18, 21 or 0
ClockSpeed=3           ; 1 a quarter, 2 half, 3 the game's own, 4 twice, 5 four times, 6 ten times
TimeHotkey=0x77        ; key that cycles the time of day (0x77 = F8)
```

## Compatibility

* Works alongside **Enhanced Convoys** (both can be installed together).
* Texture, model and data mods: no conflict, this mod touches no game file.
* **GOG** and **Steam**: both tested. The mod finds every game function it
  needs by scanning the running executable. On a version it doesn't know, if
  it can't find something it disables itself (or just that feature) and says
  so — the game stays safe to play. Please report, with
  `scripts\WastelandStorms.log`.

## Known limitations

* The storm type only applies to the storms the mod raises.
* The permanent storm at the edge of the world (the Big Nothing) is separate
  and not affected.
* The sun's height cannot be changed: the game's sky keys it the same way in
  every weather.

## Troubleshooting

Everything the mod does is written to `scripts\WastelandStorms.log`
(the previous session is kept as `WastelandStorms.previous.log`). The first
lines say whether each game function was found.

## Building

Visual Studio 2022 (v143), x64 Release:

```
MSBuild WastelandStorms.vcxproj /p:Configuration=Release /p:Platform=x64
```

The output is `bin\WastelandStorms.asi`.

## Credits

* Reversr69, whose Cheat Engine table revealed the game's `storm.trigger`
  command.
* ThirteenAG for the Ultimate ASI Loader.
* MinHook (Tsuda Kageyu) and Dear ImGui (Omar Cornut) — see
  `THIRD-PARTY-NOTICES.md`.
* **NordicTraveller**, who ran the Steam test builds and sent the logs that
  made Steam support possible.
* **liber88**, who gifted a Steam copy of the game, so the Steam version could
  be tested directly.
* The Mad Max modding community on Nexus Mods and the **Mad Max Speedrunning &
  Modding** Discord server.
* Everyone who tested and reported back.

## License

MIT for the Wasteland Storms code (`storms.cpp`, `notice.cpp`,
`gamefont.cpp`), see `LICENSE`. The bundled MinHook and Dear ImGui sources keep
their own licenses.
