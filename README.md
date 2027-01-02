<p align="center">
  <img src="ps5/docs/banner.png" alt="PS5SX2" width="100%">
</p>

<h3 align="center">PCSX2, the PS2 emulator, running natively on a jailbroken PS5.</h3>

<p align="center">
  <img alt="Platform: jailbroken PS5" src="https://img.shields.io/badge/platform-jailbroken%20PS5-8c6bff">
  <img alt="Renderer: Vulkan" src="https://img.shields.io/badge/renderer-Vulkan-6f55d9">
  <img alt="Based on PCSX2" src="https://img.shields.io/badge/based%20on-PCSX2-5a45c8">
  <img alt="Licence: GPL-3.0-or-later" src="https://img.shields.io/badge/licence-GPL--3.0--or--later-3d3a8c">
</p>

---

## What is PS5SX2?

PS5SX2 is a port of [PCSX2](https://github.com/PCSX2/pcsx2) to the PS5. It runs as a native app on a jailbroken console:

- PCSX2's recompilers run straight on the PS5's CPU.
- Its Vulkan renderer draws through a modified version of ps5vk, [Mihawk-99](https://github.com/mihawk-99)'s native Vulkan driver for the PS5's GPU ([PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan)), tweaked specifically for PS5SX2.
- You pick a game from a cover-flow shelf and play it upscaled on a 4K TV.
- You change its settings from your phone while you play.

## A passion project

PS5SX2 is a passion project. It started as a "can this even work?" experiment, done in spare time out of love for the PS2's library and the fun of seeing those games on new hardware. There's no company or schedule behind it, and nothing is for sale.

Expect rough edges. Bug reports with logs are very welcome, and so is patience.

## Highlights

- **Native, not streamed.** The emulator, its recompilers and its renderer all run on the console itself.
- **Up to 6x native resolution, 8x on the PS5 Pro.** PCSX2's hardware renderer runs on Vulkan with 4K output, and FSR is one of the display filters.
- **A shelf for your games.** A 3D cover flow of your library. Covers download automatically the first time you start it. Games play from `.iso`, `.chd`, `.cso` and `.zso` files, and each is titled from its serial in PCSX2's game database, whatever the file is called.
- **Settings from your phone.** The shelf shows a QR code: scan it, or type the address under it (`http://<PS5 IP>:<port>/`) into any browser on the same network, and a settings page opens. Triangle on the shelf shows the QR code large.
  - Change the resolution, aspect ratio, filters, patches and more, for all games or one game.
  - Most changes apply while you play.
- **An in-game menu.** In a game, hold L2 + D-pad Down for a second: the game pauses and a menu in the shelf's style opens over
  it, with save and load states (each slot with its screenshot), every setting of the settings page, the controls, the game's
  achievements and the way back to the shelf. [The in-game menu](#the-in-game-menu) has the details.
- **Widescreen and 60 FPS patches.** Put PCSX2 patch files (`.pnach`) in `/data/PCSX2/patches/` and switch them on per game from the settings page.
- **RetroAchievements.** Sign in on the shelf and earn [RetroAchievements](https://retroachievements.org) as you play (softcore). Unlocks pop up like PS5 trophies, with the badge and the trophy sound, and every game's list is in its Square menu. [RetroAchievements](#retroachievements) has the details.
- **Online play.** PCSX2's emulated network adapter is on for every game and goes out through the PS5's own connection. SOCOM II has played online matches on [PS Rewired](https://psrewired.com)'s revival servers.
- **Recommended settings** for the games played during development, one tap away on the settings page.
- **Bigger memory cards.** Make blank 8, 16, 32 or 64 MB cards on the settings page and pick the card in each slot, for all games or for one.
- **HD texture packs in one button.** Press Square on a game to download its HD texture pack from archive.org's [PCSX2 HD Texture Packs](https://archive.org/details/pcsx2-hd-texture-packs) collection (about 340 games). It installs itself. Your own PNG or DDS packs work too, kept on the console, on a USB drive or in any folder you name.
- **Rumble and an FPS graph.** The game's vibration goes to the controller, at the strength you choose, and a blue frame-rate graph can sit in the corner of the picture. The settings page switches them on and off, and chooses what the info box shows.
- **Up to 4 players** with a multitap: the other PS5 users logged in when the game starts play on their own controllers.
- **Fast forward** (experimental) on a button combo you choose, to skip videos.
- **Games, BIOS and textures on a USB drive.** Games are found in the drive's top folder, `games/`, `PCSX2/games/` and `PS5SX2/games/`; a BIOS in `bios/`, `PCSX2/bios/` or `PS5SX2/bios/`. Once you name a game folder, a BIOS folder or a textures folder in the settings (*Folders*), only that folder is used for it, and *Scan USB drives* can leave the drives out altogether.
- **USB keyboard and mouse** play as the PS2 controller, with PCSX2's own keys. This doesn't work on firmware 11.x and 12.00 yet: see [Known limitations](#known-limitations).
- **Logs that survive.** The last sessions' boot, emulator and settings logs stay on the console, so a problem can be tracked down afterwards. When a game runs slow, a built-in profiler notes in the log which part of the emulator the time went to: logs from slow games are the most useful ones to send.

## What you need

- **A jailbroken PS5, on any firmware.** PS5SX2 works on all of them and has been tested on every firmware up to 13.60, on the PS5 Pro and on the other models, a Slim included. [Tested consoles](#tested-consoles) has the details.
- **The PS5SX2 Helper payload**, from the releases, loaded together with kstuff. It's based on OnionHEN. It jailbreaks PS5SX2 when it starts, which the emulator's recompilers need, and gives the app access to `/data`.
- **[ShadowMountPlus](https://github.com/drakmor/ShadowMountPlus)**, loaded at every boot like kstuff. It mounts PS5SX2 from `/data/homebrew/PPSA99203/` and puts it on the home screen.
- **Your own PS2 BIOS**, dumped from your own console. Without one, PS5SX2 offers OpenPS2BIOS, an experimental open-source BIOS it ships (PS2 discs only, and some games don't work yet); a BIOS of your own always comes first.
- **Your own games**, as `.iso`, `.chd`, `.cso` or `.zso` files.

No Sony BIOS, games or keys come with PS5SX2.

## Getting started

For the main release, use PS5SXHelper.elf and PS5SX2Installer.elf to launch PS5SX2 and automatically keep your build up to date. If the shelf says PS5SX2 could not reach your files, the helper isn't running: load it, then start PS5SX2 again.

For now, updates are planned to roll out weekly as we work toward full compatibility across the PS2 library. Bug fixes, compatibility improvements, and new features will be bundled into batches rather than pushed one by one.

Thanks again for all the testing, logs, and feedback. It genuinely helps move this forward.

TO GET IT RUNNING:

-Put PS5SXHelper.elf and PS5SX2Installer.elf in your autoload. They’ll make sure you always get the latest build directly from GitHub.

-Place your legally acquired PS2 BIOS in:
/data/PCSX2/bios

-Place your legally made game backups in:
/data/PCSX2/games

-Enjoy.

The first start downloads the covers for your games, then the shelf opens.

## Controls

**On the shelf**

| Button | Does |
|---|---|
| D-pad or left stick | Browse the games |
| L1 / R1 | Jump a page |
| Cross or OPTIONS | Play |
| Square | The game's settings: L1 / R1 switch between this game and all games, L2 / R2 between *Settings*, *Controls* and *Achievements* |
| L1 + Square | RetroAchievements: sign in or out |
| Triangle | The settings page's QR code, large |

**In a game**

| Combo | Does |
|---|---|
| Hold L1 + R1, click the touchpad | Back to the shelf |
| Hold L3 + R3, then D-pad Up / Down | Save / load state (slot 1) |
| Hold L3 + R3 and let go | Next display filter |
| Hold L2 + D-pad Down for a second | [The in-game menu](#the-in-game-menu): the game pauses until you close it |
| The fast forward buttons (Controls tab; none by default) | Fast forward on or off |

In a game the touchpad click is the PS2's SELECT and OPTIONS its START. The Create button (left of the touchpad) does nothing.

You can change the save and load buttons on the *Controls* tab (*Buttons*): pick two buttons for each, and how long to hold them (instant up to 3 seconds). A finger on the touchpad's left or right side counts as a button too: the old touchpad + Cross combo is *Touchpad left* + *Cross* to save and *Touchpad right* + *Cross* to load. These combos always use the controller's own buttons, whatever the remapping below.

### USB keyboard and mouse

With a USB keyboard and mouse plugged into the PS5, the keyboard and mouse play as the PS2 controller, with PCSX2's own keys:

| Keys | PS2 controller |
|---|---|
| Arrow keys | D-pad |
| W A S D | Left stick |
| T F G H | Right stick |
| I J K L | Triangle, Square, Cross, Circle |
| Enter, Backspace | Start, Select |
| Q, E | L1, R1 |
| 1, 3 | L2, R2 |
| 2, 4 | L3, R3 |
| F1, F3 | Save state, load state (slot 1) |
| Hold Esc for a second | Back to the shelf |

The mouse moves a stick (the right one by default), and its left and right buttons are R1 and L1 (or R2 and L2). Games made for a USB keyboard and mouse, such as Half-Life, get the PS2's own USB devices: *Auto* switches to them when a game starts reading them, or you can pick *USB devices* on the settings page.

**Firmware:** this does nothing on firmware 11.x and 12.00 yet. The console refuses to load its keyboard and mouse libraries for PS5SX2 there (seen on 11.40 and 12.00), and the `[kbm]` lines in `boot.log` say so. It's expected to work on 10.60 and older, but no console has tried it yet.

## The settings page

Scan the QR code in the corner of the shelf with a phone on the same network, or type the address shown under it (`http://<PS5 IP>:<port>/`) into any browser there. You can change settings for all games or for one game:

- **Display:** resolution (1x to 6x, and 8x for the PS5 Pro), aspect ratio, widescreen patches, display filter (FSR, FSR soft, Classic, CRT) and frame generation (experimental; [Tested games](#tested-games) says what it does).
- **Graphics:** the renderer (hardware, or software for games the hardware renderer gets wrong; it takes a restart), texture filtering, anisotropic filtering, blending accuracy, mipmapping, texture replacements and the folder they're read from.
- **Performance:** EE cycle rate and skip, MTVU, *Thread layout* (with the RADV driver: *Auto* pins the EE, GS and VU threads to their own cores, *Off* leaves them to the system; set it per game if one runs worse pinned), and *GPU readbacks* for the few games that read the picture back from the GPU (Guitar Hero II and III, OutRun 2006): *Accurate* is PCSX2's own way, the others trade accuracy for speed. On firmware below 10 a readback can wait for the next vblank, and some games read back so often that the waits add up elsewhere too, so a game that slows down for them switches to *Don't wait* by itself unless you've set this. TimeSplitters: Future Perfect never switches by itself: it builds textures from what it reads back.
- **Game:** the language the PS2 tells games.
- **On screen:** the info box in the top right corner (off, FPS, or FPS and how busy the EE, GS and VU threads are) and the blue FPS graph.
- **Patches:** the game's patch groups, such as 60 FPS.
- **Memory cards:** make blank 8, 16, 32 or 64 MB cards (they go in `/data/PCSX2/memcards/`) and choose the card in each slot, for all games or for one.

The **Controls** tab has the controller's settings, for all games or for one game:

- **Buttons:** the two buttons that save the state, the two that load it, the two that turn fast forward on and off (experimental; and its speed), and how long they're held first. Then what each of the controller's buttons presses on the PS2 controller: any PS2 button, the analog button, a *light press* (while it's held, the other buttons press at half strength, for games such as Metal Gear Solid 2 and 3 that read how hard a button is pressed) or nothing. A trigger on a face button presses as hard as it's pulled.
- **Button strength:** how hard each button presses (10% to full), for games that act on a light press: SOCOM II crouches with Triangle at 20% (Combined Assault at 30%), so the touchpad click set to Triangle at 20% makes a crouch button.
- **Sticks:** swap the sticks, invert either one, make the left stick press the D-pad (as well as moving, or instead), and a dead zone for each stick.
- **Controller:** rumble and its strength (25% to 200%), and a multitap in PS2 port 1 or 2 for up to 4 players (it takes a restart).
- **Keyboard and mouse:** whether the keys and the mouse play as the controller or as the PS2's USB devices, which stick the mouse moves, its speed and its buttons.

Most changes show up in the running game straight away. The page marks the few that need a restart. **Recommended** puts back the settings tuned for that game; it leaves your controls, language and memory cards alone.

The same settings are on the shelf: press Square on a game.

In a game, the in-game menu's *Settings on your phone* row shows the page's address and QR code.

## The in-game menu

In a game, hold L2 + D-pad Down for a second: a small *Menu* ring fills in the corner, then the game pauses (sound too) and its
picture moves into a card next to the menu. L2 / R2 switch tabs, Circle or OPTIONS goes back to the game.

- **Game:** resume, save and load states (ten slots, each with its screenshot and when it was saved), fast forward, change disc
  (for games on more than one disc), *Settings on your phone* (the settings page's address and QR code), *Report a problem* (a
  note in the session log, for when you send your logs in #bugs) and back to the shelf (press it twice).
- **Settings** and **Controls:** the settings page's options, for this game or all games (L1 / R1). Each change is saved at once
  and applies when the game goes on; the few that need a restart say *next start*.
- **Achievements:** the game's RetroAchievements with their badges, when you're signed in.

The buttons are *In-game menu: button 1* and *button 2* on the *Controls* tab (*Buttons*), for all games or for one game. With an
empty file named `noingamemenu` in `/data/PCSX2/flags/`, the combo does what it did before 2.40 instead: held for 2 seconds it
opens the settings page in the PS5's own web browser while the game keeps running (or shows its QR code and address over the game
when the console won't open its browser).

## Texture packs

**Downloading a pack:** press Square on a game. When archive.org's [PCSX2 HD Texture Packs](https://archive.org/details/pcsx2-hd-texture-packs) collection has a pack for it, the *HD texture pack* row shows its size: press Cross to download it. It downloads in the background (the shelf shows how far it is), unpacks into one file, `/data/PCSX2/textures/<serial>/replacements.pak`, switches on *Texture replacements* for that game and pops up when it's ready. A download that a game interrupts carries on when you're back on the shelf. Triangle twice cancels a download or deletes a pack PS5SX2 downloaded. The packs are made by the community; PS5SX2 only fetches them. A few more come from the community's Google Drive folder of HD packs (only its `.rar` and `.zip` ones; the list is built into PS5SX2, and at most every six hours the app asks this repository for a newer copy of it, which a file named `nohdsources` in `/data/PCSX2/flags/` stops).

**Your own packs:** PS5SX2 loads PCSX2-style texture replacement packs as PNG or DDS files (DDS in BC1, BC2, BC3, BC7 or uncompressed). Switch on *Texture replacements* on the settings page. A game's pack is a folder named after its serial with a `replacements` folder inside: `<serial>/replacements/`. With the *Textures folder* setting (Folders, in the settings for all games) empty, PS5SX2 looks for it here, in this order:

1. A USB drive: `PS5SX2/textures/<serial>/`, `PCSX2/textures/<serial>/` or `textures/<serial>/`, and a pack copied to the drive's top folder as it is (`PS5SX2/<serial>/` or `<serial>/`, with its `replacements` folder).
2. `/data/PCSX2/textures/<serial>/`, PCSX2's own place.

Once the *Textures folder* names a folder, that folder is the only place: packs are read from `<that folder>/<serial>/` and downloaded packs go into it, and no USB drive is looked in. The setting is read when PS5SX2 starts.

Folder names match in any case.

## Online play

PS5SX2 emulates the PS2's network adapter on top of the PS5's own connection. It's on for every game: PCSX2's sockets backend, its DHCP server giving the game an address, and the DNS servers the PS5 uses. Games that never use the network don't pay for it. Switch it off for a game with *Network adapter* in its Square menu or on the settings page, or for every game with a file named `nonetwork` in `/data/PCSX2/flags/`.

Revival servers usually need their own DNS server and sometimes a DNAS bypass cheat: see their guides. SOCOM II (SCUS-97275) has played online matches on PS Rewired's servers.

<details>
<summary>How SOCOM II was set up</summary>

1. **The DNAS bypass:** put PS Rewired's DNAS bypass cheat (`0F6FC6CF.pnach`, linked from their [SOCOM II guide](https://psrewired.com/guides/socom2)) in `/data/PCSX2/cheats/`.
2. **The game's settings file:** add these lines to `/data/PCSX2/settings/SOCOM II - U.S. Navy SEALs (USA).ini` (the network adapter's own lines, `EthEnable`, `EthApi`, `EthDevice` and `InterceptDHCP`, are the defaults since 1.9; files that still have them work the same):

   ```ini
   DEV9/Eth/ModeDNS1=Manual
   DEV9/Eth/DNS1=67.222.156.250
   EmuCore/EnableCheats=true
   Cheats/Enable=General Cheats\DNAS Bypass
   EmuCore/EnableWideScreenPatches=false
   ```
3. **In the game:** create a network configuration (automatic settings work), connect, pick a universe, download the update and make your account.

PS Rewired doesn't allow the widescreen patch online. Stretching the picture to 16:9 on the settings page is fine. See [PS Rewired's guides](https://psrewired.com) for other games.

</details>

## RetroAchievements

Earn [RetroAchievements](https://retroachievements.org) as you play. It's softcore only: hardcore mode isn't available.

- **Signing in:** on the shelf, press L1 + Square and sign in with your RetroAchievements account. The password isn't kept, only a sign-in token, in `/data/PCSX2/achievements-secrets.ini`. Sign out from the same panel. Until you sign in, nothing connects.
- **Unlocks** pop up like PS5 trophies, with the achievement's badge, its title and the trophy sound. Mastering a game plays the platinum sound. The popups go through your jailbreak's ELF loader (port 9021); without one they're plain notifications.
- **The lists:** press Square on a game and go to *Achievements* with L2 / R2 to see its achievements and the ones you've unlocked. While you play, the in-game menu's *Achievements* tab and the settings page have the running game's list.
- **A dropped connection:** unlocks are retried. Going back to the shelf waits up to 5 seconds for any still being sent, and a notification says if one couldn't be.
- **Your disc has to be a version RetroAchievements knows.** One it doesn't recognise gets no achievements.

## Slow games

If a game runs slower than it should, [PERFORMANCE.md](PERFORMANCE.md) shows how to read the info box to find what's holding it back, which settings to change for it, and how to report it if that doesn't help.

## Tested consoles

PS5SX2 works on every firmware, and it has been tested on all of them up to 13.60, on the PS5 Pro (it's developed on one), the original PS5 and the Slim. In the five days after 2.10 came out (14 to 19 October 2026), 5,719 consoles sent session reports. The 1,256 whose reports were read for the [game list](#tested-games) ran these 38 firmware versions:

4.03, 4.50, 5.10, 5.50, 6.02, 7.00, 7.20, 7.40, 7.60, 7.61, 8.00, 8.40, 8.60, 9.00, 9.05, 9.20, 9.40, 9.60, 10.00, 10.01, 10.20, 10.40, 10.60, 11.00, 11.20, 11.40, 11.60, 12.00, 12.02, 12.20, 12.40, 12.60, 12.70, 13.00, 13.20, 13.40, 13.42, 13.60

## Tested games

The table comes from the session reports the PS5SX2 Installer sends after each session (IP addresses taken out, no game list). It has every game played on at least five consoles from 2.10's release to 19 October 2026 (37,820 sessions on 5,719 consoles), with what the longest of those sessions measured, and the games of the first test builds (September 2026), which keep their own result where the reports have too little play time: 358 games in all. It isn't a compatibility guarantee. PS5SX2 keeps changing, and a game can run better or worse than its row says, on another console or with other settings. Fan mods and homebrew aren't listed. Widescreen patches are on by default for every game that has one.

How to read the table:

- **Tested on** is how many consoles played the game and the firmware of the sessions read for it. A row from the first test builds names the console and its firmware instead: *PS5* means a model that isn't a Pro.
- **4x**, **6x** and **8x** are the resolution multipliers (8x is meant for the PS5 Pro). **Full speed** means the game ran at its normal speed in at least 90% of the minutes played at that resolution, **mostly full speed, with dips** in at least 60%. The resolution named is the highest one that held full speed in the reports; many players never tried a higher one, so it isn't a limit. The frame rate is the game's own, typical of its minutes at full speed. Many games are locked at 30 fps, or 25 fps on PAL discs.
- **60 and 50 FPS patches:** for a game at 30 fps (25 on PAL discs), the row says what a frame-rate patch gives (60 fps, or 50 on PAL discs; 120 or 100 with frame generation as well) and where it comes from: PCSX2's patch collection (switch it on in the game's *Patches* on the settings page), or Gabominated's, which *Get patches and cheats* on the game's sheet on the shelf downloads. *No 60 FPS patch for it yet* means neither has one for that disc. A doubled frame rate doubles the work, so a patched game may need a lower resolution than its row says.
- **Frame generation** (on the *Display* page; experimental, from 2.15 on) can be switched on for any game, so every row gives the frame rate with it too. It shows a frame made between two of the game's: a 30 fps game at 60 (a PAL game at 25 fps at 50) on any TV, and a 60 fps game at 120 (a PAL game at 50 fps at 100) on a TV that really refreshes at 120 Hz, with *120 Hz Output* on in the PS5's *Screen and Video > Video Output* settings and a resolution of Automatic or 4K (at 1080p the console refuses 120 Hz). On other TVs the PS5 stays at 60 Hz, and a 60 fps game stays at 60. It adds frames only while the game holds a steady 30 or 60 fps (25 or 50 on PAL discs) at full speed.
- **Short test** means less than three minutes of play were recorded. **Starts; no play time recorded** means the game started but there is nothing to judge its speed by.
- **Recommended** marks a game with a preset on the settings page. The **Recommended** button puts those settings back.

| Game | Tested on | Result |
|---|---|---|
| **.hack Infection Part 1**<br><sub>SLUS-20267</sub> | 7 consoles<br>firmware 7.40 to 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **007: Everything or Nothing** | PS5 10.60 | Starts; no play time recorded. |
| **007: From Russia with Love**<br><sub>SLUS-21282</sub> | PS5 10.60 | Full speed at 4x, about 60 fps, 120 with frame generation. One crash after 30 minutes of play, cause unknown. |
| **007: Nightfire**<br><sub>SLUS-20579</sub> | 10 consoles<br>firmware 9.60, 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation or Gabominated's 60 FPS patch (*Get patches and cheats* on the game's sheet), 120 with both. |
| **25 to Life**<br><sub>SLUS-21016</sub> | 5 consoles<br>firmware 9.00 to 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Ace Combat 04: Shattered Skies**<br><sub>SLUS-20152</sub> | 13 consoles<br>firmware 13.00 to 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Ace Combat 5: The Unsung War**<br><sub>SLUS-20851</sub> | 5 consoles<br>firmware 12.02 to 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Alone in the Dark**<br><sub>SLUS-21690</sub> | PS5 12.00 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Alter Echo**<br><sub>SLUS-20465</sub> | PS5 12.00 | Full speed at 4x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **Ape Escape 2**<br><sub>SLUS-20685</sub> | 8 consoles<br>firmware 13.20, 13.40 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Ape Escape 3 (PAL)**<br><sub>SCES-53642</sub> | 7 consoles<br>firmware 11.60 to 13.60 | Full speed at 4x, about 50 fps, 100 with frame generation. |
| **Area 51**<br><sub>SLUS-20595</sub> | 9 consoles<br>firmware 13.40 to 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Area 51 (PAL)**<br><sub>SLES-52570</sub> | PS5 10.60 | Full speed at 4x, about 50 fps with the 50 FPS patch (25 without); 50 with frame generation instead of the patch, 100 with both; slowdowns at 5x. |
| **Bakugan: Battle Brawlers**<br><sub>SLUS-21902</sub> | PS5 12.00 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Ben 10: Protector of Earth**<br><sub>SLUS-21661</sub> | 15 consoles<br>firmware 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **Black**<br><sub>SLUS-21376</sub> | 47 consoles<br>firmware 12.20 to 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Black (PAL)**<br><sub>SLES-53886</sub> | 28 consoles<br>firmware 13.42, 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation or the 50/60 FPS patch, 120 with both. |
| **Blitz: The League**<br><sub>SLUS-21128</sub> | 8 consoles<br>firmware 12.20, 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Bloody Roar 3**<br><sub>SLUS-20212</sub> | 6 consoles<br>firmware 10.60, 13.60 | Full speed at 8x, about 60 fps, 120 with frame generation. |
| **Bloody Roar 4**<br><sub>SLUS-20795</sub> | 5 consoles<br>firmware 5.10 to 13.60 | Full speed at 5x, about 60 fps, 120 with frame generation. |
| **Bully**<br><sub>SLUS-21269</sub> | 34 consoles<br>firmware 13.00, 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation or Gabominated's 60 FPS patch (*Get patches and cheats* on the game's sheet), 120 with both. With the 60 FPS patch it drops to about 40 fps near the school entrance, and a lower resolution doesn't help; an EE clock of 180% brings it to 53–55 fps. |
| **Burnout 3: Takedown**<br><sub>SLUS-21050</sub> | 77 consoles<br>firmware 11.60 to 13.60 | Full speed at 4x, about 60 fps with the 60 FPS patch (30 without); 60 with frame generation instead of the patch, 120 with both. |
| **Burnout 3: Takedown (PAL)**<br><sub>SLES-52584</sub> | PS5 10.60 | Full speed at 4x, about 55 fps, 120 with frame generation. |
| **Burnout Dominator**<br><sub>SLUS-21596</sub> | 5 consoles<br>firmware 12.40 to 13.60 | Full speed at 6x, about 50 fps, 100 with frame generation. |
| **Burnout Revenge**<br><sub>SLUS-21242</sub> | 13 consoles<br>firmware 9.60, 13.60 | Slowdowns at 4x: full speed only 33% of the time; frame generation doesn't add frames while it's slow. |
| **Burnout Revenge (PAL)**<br><sub>SLES-53506</sub> | 11 consoles<br>firmware 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **Call of Duty 3**<br><sub>SLUS-21426</sub> | 5 consoles<br>firmware 12.70, 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Call of Duty: Finest Hour**<br><sub>SLUS-20725</sub> | 6 consoles<br>firmware 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Call of Duty: World at War – Final Fronts**<br><sub>SLUS-21746</sub> | 5 consoles<br>firmware 12.40 to 13.60 | Full speed at 4x, about 55 fps with the 60 FPS patch (30 without); 60 with frame generation instead of the patch, 120 with both. |
| **Canis Canem Edit (PAL)**<br><sub>SLES-53561</sub> | 8 consoles<br>firmware 11.40, 13.60 | Full speed at 4x, about 50 fps with the 50 FPS patch (25 without); 50 with frame generation instead of the patch, 100 with both. |
| **Capcom vs. SNK 2: Mark of the Millennium 2001**<br><sub>SLUS-20246</sub> | 14 consoles<br>firmware 13.00, 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Castlevania (PAL)**<br><sub>SLES-52118</sub> | 8 consoles<br>firmware 10.40 to 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Castlevania: Curse of Darkness**<br><sub>SLUS-21168</sub> | 11 consoles<br>firmware 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Castlevania: Curse of Darkness (PAL)**<br><sub>SLES-53755</sub> | 17 consoles<br>firmware 13.42, 13.60 | Full speed at 5x, about 50 fps, 100 with frame generation. |
| **Castlevania: Lament of Innocence**<br><sub>SLUS-20733</sub> | 15 consoles<br>firmware 13.20, 13.60 | Recommended: 6x, MTVU off and EE clock at 100%: the game freezes with MTVU on. Full speed at 5x, about 60 fps, 120 with frame generation. |
| **Chaos Legion**<br><sub>SLUS-20695</sub> | 6 consoles<br>firmware 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Clock Tower 3 (PAL)**<br><sub>SLES-51619</sub> | 7 consoles<br>firmware 10.40, 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation or the 50/60 FPS patch, 120 with both. |
| **Code Lyoko: Quest for Infinity**<br><sub>SLUS-21743</sub> | PS5 12.00 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Cold Fear**<br><sub>SLUS-21047</sub> | 8 consoles<br>firmware 13.00, 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Coraline**<br><sub>SLUS-21854</sub> | 7 consoles<br>firmware 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Crash Bandicoot: The Wrath of Cortex**<br><sub>SLUS-20238</sub> | 9 consoles<br>firmware 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Crash Bandicoot: The Wrath of Cortex (PAL)**<br><sub>SLES-50386</sub> | 17 consoles<br>firmware 13.60 | Full speed at 4x, about 50 fps, 100 with frame generation. |
| **Crash Nitro Kart**<br><sub>SLUS-20649</sub> | 16 consoles<br>firmware 4.03, 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Crash of the Titans**<br><sub>SLUS-21583</sub> | 10 consoles<br>firmware 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Crash of the Titans (PAL)**<br><sub>SLES-54841</sub> | 9 consoles<br>firmware 13.20, 13.60 | Full speed at 4x, about 25 fps; 50 with frame generation or the 50/60 FPS patch, 100 with both. |
| **Crash Tag Team Racing**<br><sub>SLUS-21191</sub> | 11 consoles<br>firmware 12.20, 13.40 | Full speed at 4x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Crash Twinsanity**<br><sub>SLUS-20909</sub> | 32 consoles<br>firmware 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Crash Twinsanity (PAL)**<br><sub>SLES-52568</sub> | 3 consoles<br>firmware 13.42, 13.60 | Mostly full speed at 4x, with dips (about 50 fps), 100 with frame generation. |
| **Crash: Mind over Mutant**<br><sub>SLUS-21728</sub> | 6 consoles<br>firmware 10.40, 12.60 | Full speed at 4x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Crazy Taxi**<br><sub>SLUS-20202</sub> | 12 consoles<br>firmware 11.20 to 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Crazy Taxi (PAL)**<br><sub>SLES-50215</sub> | 6 consoles<br>firmware 13.60 | Full speed at 6x, about 50 fps, 100 with frame generation. |
| **Dark Cloud**<br><sub>SCUS-97111</sub> | 8 consoles<br>firmware 12.20, 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Def Jam: Fight for NY**<br><sub>SLUS-21004</sub> | 65 consoles<br>firmware 12.02 to 13.60 | Full speed at 8x, about 60 fps, 120 with frame generation. |
| **Def Jam: Fight for NY (PAL)**<br><sub>SLES-52507</sub> | 10 consoles<br>firmware 11.40 to 13.60 | Full speed at 6x, about 50 fps, 100 with frame generation. |
| **Def Jam: Vendetta**<br><sub>SLUS-20639</sub> | 11 consoles<br>firmware 12.70 to 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Devil May Cry**<br><sub>SLUS-20216</sub> | 9 consoles<br>firmware 10.01, 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Devil May Cry 3: Dante's Awakening (Special Edition)**<br><sub>SLUS-21361</sub> | 11 consoles<br>firmware 9.60 to 13.40 | Full speed at 5x, about 60 fps, 120 with frame generation. |
| **Digimon Rumble Arena 2**<br><sub>SLUS-21067</sub> | 10 consoles<br>firmware 13.00 | Full speed at 8x, about 60 fps, 120 with frame generation. |
| **Digimon Rumble Arena 2 (PAL)**<br><sub>SLES-52631</sub> | 9 consoles<br>firmware 13.20, 13.60 | Full speed at 6x, about 50 fps, 100 with frame generation. |
| **Dirge of Cerberus: Final Fantasy VII**<br><sub>SLUS-21419</sub> | 27 consoles<br>firmware 9.20 to 13.42 | Full speed at 3x, about 60 fps, 120 with frame generation. |
| **Disney's Tarzan: Freeride (PAL)**<br><sub>SLES-50350</sub> | 5 consoles<br>firmware 4.03, 13.60 | Full speed at 4x, about 25 fps; 50 with frame generation or the 50 FPS patch, 100 with both. |
| **Disney's Tarzan: Untamed**<br><sub>SLUS-20076</sub> | 6 consoles<br>firmware 10.01, 13.60 | Full speed at 4x, about 60 fps with the 60 FPS patch (30 without); 60 with frame generation instead of the patch, 120 with both. |
| **Disney/Pixar Cars (PAL)**<br><sub>SLES-54007</sub> | 5 consoles<br>firmware 12.70, 13.60 | Full speed at 4x, about 25 fps; 50 with frame generation or the 50/60 FPS patch, 100 with both. |
| **Disney/Pixar Cars (PAL)**<br><sub>SLES-53624</sub> | 7 consoles<br>firmware 13.20, 13.60 | Full speed at 4x, about 25 fps; 50 with frame generation (no 50 FPS patch for it yet). |
| **Downhill Domination**<br><sub>SCUS-97177</sub> | 35 consoles<br>firmware 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Downhill Domination (PAL)**<br><sub>SLES-52202</sub> | 19 consoles<br>firmware 13.60 | Full speed at 6x, about 50 fps, 100 with frame generation. |
| **Dragon Ball Z: Budokai**<br><sub>SLUS-20591</sub> | 12 consoles<br>firmware 9.60 to 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Dragon Ball Z: Budokai 2**<br><sub>SLUS-20779</sub> | 5 consoles<br>firmware 9.40, 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Dragon Ball Z: Budokai 3**<br><sub>SLUS-20998</sub> | 15 consoles<br>firmware 10.01 to 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Dragon Ball Z: Budokai 3 (Collector's Edition) (PAL)**<br><sub>SLES-53346</sub> | 9 consoles<br>firmware 12.00 to 13.60 | Full speed at 6x, about 50 fps, 100 with frame generation. |
| **Dragon Ball Z: Budokai Tenkaichi (PAL)**<br><sub>SLES-53200</sub> | 5 consoles<br>firmware 13.60 | Full speed at 6x, about 25 fps; 50 with frame generation (no 50 FPS patch for it yet). |
| **Dragon Ball Z: Budokai Tenkaichi 2**<br><sub>SLUS-21441</sub> | 6 consoles<br>firmware 12.60, 13.60 | Full speed at 4x, about 35 fps; frame generation needs a steady 30 or 60 fps, which this game doesn't keep. |
| **Dragon Ball Z: Budokai Tenkaichi 3**<br><sub>SLUS-21678</sub> | 73 consoles<br>firmware 10.00 to 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **Dragon Ball Z: Budokai Tenkaichi 3 (PAL)**<br><sub>SLES-54945</sub> | 11 consoles<br>firmware 10.01, 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **Dragon Ball Z: Infinite World**<br><sub>SLUS-21842</sub> | 12 consoles<br>firmware 13.40, 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Dragon Quest VIII: Journey of the Cursed King**<br><sub>SLUS-21207</sub> | 7 consoles<br>firmware 13.40 to 13.60 | Full speed at 3x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **Dragon Quest VIII: Journey of the Cursed King (PAL)**<br><sub>SLES-53974</sub> | 7 consoles<br>firmware 10.01, 13.60 | Full speed at 4x, about 25 fps; 50 with frame generation or the 50 FPS patch, 100 with both. |
| **Drakengard**<br><sub>SLUS-20732</sub> | 6 consoles<br>firmware 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **DreamWorks Madagascar**<br><sub>SLUS-21015</sub> | 5 consoles<br>firmware 12.20, 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Driv3r**<br><sub>SLUS-20587</sub> | 12 consoles<br>firmware 10.60 to 13.60 | Slowdowns at 4x: full speed only 58% of the time; frame generation doesn't add frames while it's slow. |
| **Driver: Parallel Lines (Limited Edition)**<br><sub>SLUS-21399</sub> | 5 consoles<br>firmware 13.00 | Full speed at 4x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **Driver: Parallel Lines (PAL)**<br><sub>SLES-54027</sub> | 5 consoles<br>firmware 13.60 | Full speed at 4x, about 25 fps; 50 with frame generation or the 50/60 FPS patch, 100 with both. |
| **Enter the Matrix**<br><sub>SLUS-20454</sub> | 6 consoles<br>firmware 11.00 to 13.60 | Full speed at 8x, about 60 fps, 120 with frame generation. |
| **ESPN: NFL 2K5**<br><sub>SLUS-20919</sub> | 6 consoles<br>firmware 13.60 | Full speed at 4x, about 55 fps, 120 with frame generation. |
| **F1 '06 (PAL)**<br><sub>SCES-53950</sub> | 5 consoles<br>firmware 10.01, 13.60 | Full speed at 8x, about 50 fps, 100 with frame generation. |
| **Family Guy: The Video Game**<br><sub>SLUS-21560</sub> | 6 consoles<br>firmware 13.42, 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **Fatal Frame**<br><sub>SLUS-20388</sub> | 5 consoles<br>firmware 13.42, 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Fatal Frame III: The Tormented**<br><sub>SLUS-21244</sub> | 8 consoles<br>firmware 13.20, 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **FIFA Street**<br><sub>SLUS-21147</sub> | 6 consoles<br>firmware 13.20, 13.60 | Full speed at 4x, about 55 fps, 120 with frame generation. |
| **FIFA Street 2**<br><sub>SLUS-21369</sub> | 22 consoles<br>firmware 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **FIFA Street 2 (PAL)**<br><sub>SLES-53797</sub> | 14 consoles<br>firmware 12.60, 13.60 | Full speed at 4x, about 50 fps, 100 with frame generation. |
| **Fight Night Round 3**<br><sub>SLUS-21383</sub> | 5 consoles<br>firmware 12.40 to 13.60 | Full speed at 4x, about 55 fps, 120 with frame generation. |
| **Final Fantasy X**<br><sub>SLUS-20312</sub> | 20 consoles<br>firmware 12.20 to 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Final Fantasy X (PAL)**<br><sub>SCES-50490</sub> | 5 consoles<br>firmware 13.60 | Mostly full speed at 4x, with dips (about 25 fps); 50 with frame generation (no 50 FPS patch for it yet). |
| **Final Fantasy X-2**<br><sub>SLUS-20672</sub> | 5 consoles<br>firmware 12.40, 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **Final Fantasy XII**<br><sub>SLUS-20963</sub> | 6 consoles<br>firmware 10.60, 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **Freedom Fighters**<br><sub>SLUS-20658</sub> | PS5 12.00 | Full speed at 6x, about 55 fps, 120 with frame generation. With the 60 FPS patch. Some drops when helicopters are on screen. |
| **Futurama**<br><sub>SLUS-20439</sub> | 7 consoles<br>firmware 13.42, 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **The Getaway**<br><sub>SCUS-97133</sub> | 8 consoles<br>firmware 12.40, 13.60 | Mostly full speed at 6x, with dips (about 35 fps); frame generation needs a steady 30 or 60 fps, which this game doesn't keep. |
| **The Getaway (PAL)**<br><sub>SCES-51159</sub> | 5 consoles<br>firmware 13.60 | Mostly full speed at 4x, with dips (about 50 fps), 100 with frame generation. |
| **The Getaway: Black Monday**<br><sub>SCUS-97408</sub> | 9 consoles<br>firmware 10.01, 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **The Getaway: Black Monday (PAL)**<br><sub>SCES-52758</sub> | 6 consoles<br>firmware 9.60, 13.60 | Full speed at 8x, about 25 fps; 50 with frame generation or the 50 FPS patch, 100 with both. |
| **Ghost Rider**<br><sub>SLUS-21306</sub> | 7 consoles<br>firmware 12.00, 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **God Hand**<br><sub>SLUS-21503</sub> | 30 consoles<br>firmware 13.00, 13.42 | Full speed at 8x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **God of War**<br><sub>SCUS-97399</sub> | 128 consoles<br>firmware 12.70 to 13.60 | Recommended: 6x. Full speed at 8x, about 60 fps, 120 with frame generation. |
| **God of War (PAL)**<br><sub>SCES-53133</sub> | 73 consoles<br>firmware 13.40 to 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **God of War II**<br><sub>SCUS-97481</sub> | 130 consoles<br>firmware 10.01 to 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **The Godfather: The Game**<br><sub>SLUS-21385</sub> | 6 consoles<br>firmware 12.40 to 13.60 | Full speed at 4x, about 60 fps with the 60 FPS patch (30 without); 60 with frame generation instead of the patch, 120 with both. |
| **Gran Turismo 3: A-Spec (PAL)**<br><sub>SCES-50294</sub> | 11 consoles<br>firmware 10.01, 13.60 | Full speed at 5x, about 50 fps, 100 with frame generation. |
| **Gran Turismo 3: A-Spec (PS2 Bundle)**<br><sub>PBPX-95503</sub> | 10 consoles<br>firmware 9.40 | Mostly full speed at 4x, with dips (about 60 fps), 120 with frame generation. |
| **Gran Turismo 4**<br><sub>SCUS-97328</sub> | 16 consoles<br>firmware 12.70 to 13.60 | Recommended: 6x. Also set 16:9 in the game's own options. Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Gran Turismo 4 (Online Public Beta)**<br><sub>SCUS-97436</sub> | 32 consoles<br>firmware 11.40 to 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Gran Turismo 4 (PAL)**<br><sub>SCES-51719</sub> | 6 consoles<br>firmware 9.60 to 13.60 | Mostly full speed at 3x, with dips (about 50 fps), 100 with frame generation. |
| **Grand Theft Auto III**<br><sub>SLUS-20062</sub> | 21 consoles<br>firmware 12.40 to 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Grand Theft Auto: Liberty City Stories**<br><sub>SLUS-21423</sub> | 23 consoles<br>firmware 9.60, 12.70 | Full speed at 4x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. With the 60 FPS patch on the PS5 Pro: full speed at 6x, about 60 fps. |
| **Grand Theft Auto: Liberty City Stories (PAL)**<br><sub>SLES-54135</sub> | 9 consoles<br>firmware 13.60 | Full speed at 2x, about 25 fps; 50 with frame generation or the 50 FPS patch, 100 with both. |
| **Grand Theft Auto: San Andreas**<br><sub>SLUS-20946</sub> | 110 consoles<br>firmware 9.60 to 13.60 | Full speed at 5x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. With the 60 FPS patch, set EE cycle rate to 180% (*Performance* tab): it held 60 fps at 6x on the PS5 Pro. |
| **Grand Theft Auto: San Andreas (PAL)**<br><sub>SLES-52541</sub> | 24 consoles<br>firmware 12.20 to 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **Grand Theft Auto: Vice City**<br><sub>SLUS-20552</sub> | 20 consoles<br>firmware 11.60, 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. On the PS5 Pro at 6x the 60 FPS patch needs EE cycle rate 300% (*Performance* tab) to hold 60 in busy places; 180% gives 58–60 fps. |
| **Grand Theft Auto: Vice City (PAL)**<br><sub>SLES-51061</sub> | 9 consoles<br>firmware 13.20, 13.60 | Full speed at 6x, about 25 fps; 50 with frame generation or the 50 FPS patch, 100 with both. |
| **Grand Theft Auto: Vice City Stories**<br><sub>SLUS-21590</sub> | 29 consoles<br>firmware 13.60 | Full speed at 6x, about 60 fps with the 60 FPS patch (30 without); 60 with frame generation instead of the patch, 120 with both. |
| **Grandia Xtreme**<br><sub>SLUS-20417</sub> | 7 consoles<br>firmware 13.20 to 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Guitar Hero (PAL)**<br><sub>SLES-54132</sub> | 8 consoles<br>firmware 13.60 | Full speed at 4x, about 50 fps, 100 with frame generation. |
| **Guitar Hero Encore: Rocks the '80s**<br><sub>SLUS-21586</sub> | 5 consoles<br>firmware 13.20, 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Guitar Hero II**<br><sub>SLUS-21447</sub> | 25 consoles<br>firmware 12.20, 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Guitar Hero III: Legends of Rock**<br><sub>SLUS-21672</sub> | 59 consoles<br>firmware 4.50 to 13.60 | Full speed at 3x, about 60 fps, 120 with frame generation. |
| **Guitar Hero III: Legends of Rock (PAL)**<br><sub>SLES-54974</sub> | 6 consoles<br>firmware 12.60, 13.42 | Full speed at 1x, about 50 fps, 100 with frame generation. |
| **Guitar Hero: Smash Hits**<br><sub>SLUS-21866</sub> | PS5 10.01 | Short test at 4x: about 80% speed. Still slow in places. |
| **Half-Life**<br><sub>SLUS-20066</sub> | 6 consoles<br>firmware 11.40 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Harry Potter and the Chamber of Secrets**<br><sub>SLUS-20576</sub> | 8 consoles<br>firmware 12.02, 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Harry Potter and the Philosopher's Stone (PAL)**<br><sub>SLES-52055</sub> | 6 consoles<br>firmware 12.02 to 13.60 | Full speed at 5x, about 25 fps; 50 with frame generation or the 50 FPS patch, 100 with both. |
| **Harry Potter and the Prisoner of Azkaban (PAL)**<br><sub>SLES-52440</sub> | 10 consoles<br>firmware 11.20, 13.60 | Full speed at 6x, about 55 fps, 120 with frame generation. |
| **Harry Potter and the Sorcerer's Stone**<br><sub>SLUS-20826</sub> | 6 consoles<br>firmware 13.00 to 13.60 | Slowdowns at 4x: full speed only 26% of the time; frame generation doesn't add frames while it's slow. |
| **Haunting Ground (PAL)**<br><sub>SLES-52877</sub> | 10 consoles<br>firmware 10.01, 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **Hitman: Blood Money**<br><sub>SLUS-21108</sub> | 5 consoles<br>firmware 10.01, 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Hot Shots Golf Fore!**<br><sub>SCUS-97401</sub> | 5 consoles<br>firmware 13.40, 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **I-Ninja**<br><sub>SLUS-20705</sub> | 3 consoles<br>firmware 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **The Incredible Hulk: Ultimate Destruction**<br><sub>SLUS-20941</sub> | 3 consoles<br>firmware 12.20, 13.00 | Slowdowns at 4x: full speed only 20% of the time; frame generation doesn't add frames while it's slow. |
| **Initial D: Special Stage (Japan)**<br><sub>SLPM-65268</sub> | 7 consoles<br>firmware 7.60 to 13.42 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Jackie Chan Adventures (PAL)**<br><sub>SCES-52412</sub> | 8 consoles<br>firmware 4.03, 13.60 | Full speed at 8x, about 30 fps; 60 with frame generation or the 50/60 FPS patch, 120 with both. |
| **Jak 3**<br><sub>SCUS-97330</sub> | 7 consoles<br>firmware 11.20, 13.20 | Mostly full speed at 4x, with dips (about 60 fps), 120 with frame generation. |
| **Jak 3 (PAL)**<br><sub>SCES-52460</sub> | 5 consoles<br>firmware 10.20 to 13.60 | Mostly full speed at 4x, with dips (about 50 fps), 100 with frame generation. |
| **Jak and Daxter: The Precursor Legacy**<br><sub>SCUS-97124</sub> | 16 consoles<br>firmware 13.40, 13.60 | Full speed at 5x, about 60 fps, 120 with frame generation. |
| **Jak and Daxter: The Precursor Legacy (PAL)**<br><sub>SCES-50361</sub> | 7 consoles<br>firmware 11.60 | Full speed at 4x, about 50 fps, 100 with frame generation. |
| **Jak II**<br><sub>SCUS-97265</sub> | 6 consoles<br>firmware 13.60 | Mostly full speed at 4x, with dips (about 60 fps), 120 with frame generation. |
| **Jak II: Renegade (PAL)**<br><sub>SCES-51608</sub> | 7 consoles<br>firmware 12.70 to 13.60 | Mostly full speed at 4x, with dips (about 50 fps), 100 with frame generation. |
| **Jet Li: Rise to Honor**<br><sub>SCUS-97279</sub> | 13 consoles<br>firmware 12.70 to 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Killzone**<br><sub>SCUS-97402</sub> | 12 consoles<br>firmware 10.40, 11.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Killzone (PAL)**<br><sub>SCES-52004</sub> | 4 consoles<br>firmware 13.60 | Full speed at 4x, about 50 fps, 100 with frame generation. |
| **Kingdom Hearts**<br><sub>SLUS-20370</sub> | 21 consoles<br>firmware 10.20 to 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Kingdom Hearts Final Mix (English patch)**<br><sub>SLPS-25198</sub> | 3 consoles<br>firmware 13.60 | Recommended: 6x, Cross/Circle swap patch. Full speed at 4x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Kingdom Hearts II**<br><sub>SLUS-21005</sub> | 9 consoles<br>firmware 13.20, 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **LEGO Batman: The Videogame**<br><sub>SLUS-21785</sub> | 5 consoles<br>firmware 13.60 | Full speed at 8x, about 60 fps, 120 with frame generation. Don't use the Nearest filter: cutscenes look wrong. |
| **LEGO Batman: The Videogame (PAL)**<br><sub>SLES-55135</sub> | 4 consoles<br>firmware 12.40 | Full speed at 6x, about 50 fps, 100 with frame generation. |
| **LEGO Star Wars II: The Original Trilogy**<br><sub>SLUS-21409</sub> | 5 consoles<br>firmware 13.40, 13.60 | Full speed at 3x, about 60 fps, 120 with frame generation. |
| **LEGO Star Wars: The Video Game**<br><sub>SLUS-21083</sub> | 9 consoles<br>firmware 13.42, 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **The Lord of the Rings: The Fellowship of the Ring**<br><sub>SLUS-20520</sub> | PS5 Pro 11.40 | Recommended: 6x, 60 FPS patch. |
| **The Lord of the Rings: The Return of the King**<br><sub>SLUS-20770</sub> | 9 consoles<br>firmware 12.70 to 13.60 | Recommended: 6x, 60 FPS patch. Mostly full speed at 6x, with dips (about 40 fps); frame generation needs a steady 30 or 60 fps, which this game doesn't keep. |
| **The Lord of the Rings: The Return of the King (PAL)**<br><sub>SLES-52020</sub> | 8 consoles<br>firmware 13.20 to 13.60 | Full speed at 4x, about 25 fps; 50 with frame generation or the 50 FPS patch, 100 with both. |
| **The Lord of the Rings: The Two Towers**<br><sub>SLUS-20578</sub> | 7 consoles<br>firmware 11.40, 13.60 | Recommended: 6x, 60 FPS patch. Slowdowns at 4x: full speed only 57% of the time; frame generation doesn't add frames while it's slow. |
| **The Lord of the Rings: The Two Towers (PAL)**<br><sub>SLES-51252</sub> | 5 consoles<br>firmware 13.20 | Full speed at 4x, about 50 fps, 100 with frame generation. |
| **Madden NFL 2004**<br><sub>SLUS-20752</sub> | 6 consoles<br>firmware 12.40 to 13.60 | Mostly full speed at 6x, with dips (about 60 fps), 120 with frame generation. |
| **Manhunt**<br><sub>SLUS-20827</sub> | 17 consoles<br>firmware 11.60 to 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Manhunt 2**<br><sub>SLUS-21613</sub> | 12 consoles<br>firmware 12.20, 13.60 | Full speed at 5x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Mario Kart 64 Rev 1**<br><sub>SLUS-99999</sub> | 9 consoles<br>firmware 11.20, 13.42 | Full speed at 4x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **The Mark of Kri**<br><sub>SCUS-97140</sub> | PS5 10.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Marvel Nemesis: Rise of the Imperfects**<br><sub>SLUS-21281</sub> | 11 consoles<br>firmware 9.20 to 13.60 | Slowdowns at 4x: full speed only 57% of the time; frame generation doesn't add frames while it's slow. |
| **Marvel vs. Capcom 2**<br><sub>SLUS-20486</sub> | 24 consoles<br>firmware 10.60, 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Marvel: Ultimate Alliance**<br><sub>SLUS-21374</sub> | 9 consoles<br>firmware 13.60 | Full speed at 8x, about 60 fps, 120 with frame generation. |
| **The Matrix: Path of Neo**<br><sub>SLUS-21273</sub> | 18 consoles<br>firmware 4.50 to 13.42 | Full speed at 8x, about 30 fps; 60 with frame generation or Gabominated's 60 FPS patch (*Get patches and cheats* on the game's sheet), 120 with both. |
| **The Matrix: Path of Neo (PAL)**<br><sub>SLES-53799</sub> | 5 consoles<br>firmware 13.20, 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation or the 50/60 FPS patch, 120 with both. |
| **The Matrix: Path of Neo (PAL)**<br><sub>SLES-53462</sub> | PS5 10.60 | Full speed at 6x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **Max Payne**<br><sub>SLUS-20230</sub> | 13 consoles<br>firmware 10.20 to 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Maximo: Ghosts to Glory**<br><sub>SLUS-20017</sub> | 6 consoles<br>firmware 13.42, 13.60 | Full speed at 5x, about 60 fps, 120 with frame generation. |
| **Medal of Honor: European Assault**<br><sub>SLUS-21199</sub> | PS5 11.40 | Full speed at 4x, about 50 fps, 100 with frame generation. |
| **Medal of Honor: Frontline**<br><sub>SLUS-20368</sub> | 10 consoles<br>firmware 11.20 to 13.60 | Full speed at 4x, about 55 fps, 120 with frame generation. |
| **Medal of Honor: Rising Sun**<br><sub>SLUS-20753</sub> | 6 consoles<br>firmware 11.20, 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **Metal Gear Solid 2: Sons of Liberty**<br><sub>SLUS-20144</sub> | 16 consoles<br>firmware 11.40 to 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Metal Gear Solid 3: Snake Eater**<br><sub>SLUS-20915</sub> | 10 consoles<br>firmware 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Metal Gear Solid 3: Subsistence**<br><sub>SLUS-21359</sub> | 4 consoles<br>firmware 12.70, 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. With the 60 FPS patch the bridge drops to 42–53 fps and some cutscenes to 35 fps. |
| **Metal Slug Anthology**<br><sub>SLUS-21550</sub> | 15 consoles<br>firmware 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **Metal Slug: Anthology (PAL)**<br><sub>SLES-54677</sub> | 13 consoles<br>firmware 13.00 | Full speed at 6x, about 25 fps; 50 with frame generation (no 50 FPS patch for it yet). |
| **Midnight Club 3: DUB Edition**<br><sub>SLUS-21029</sub> | 13 consoles<br>firmware 13.40, 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Midnight Club 3: DUB Edition Remix**<br><sub>SLUS-21355</sub> | 90 consoles<br>firmware 9.00 to 13.60 | Full speed at 8x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Midnight Club II**<br><sub>SLUS-20209</sub> | 12 consoles<br>firmware 13.20, 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Mortal Kombat: Armageddon**<br><sub>SLUS-21410</sub> | 8 consoles<br>firmware 12.70 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Mortal Kombat: Deadly Alliance**<br><sub>SLUS-20423</sub> | 5 consoles<br>firmware 13.20 to 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Mortal Kombat: Deception**<br><sub>SLUS-20881</sub> | 5 consoles<br>firmware 7.20 to 13.60 | Mostly full speed at 4x, with dips (about 60 fps), 120 with frame generation. |
| **Mortal Kombat: Shaolin Monks**<br><sub>SLUS-21087</sub> | 52 consoles<br>firmware 13.00, 13.60 | Full speed at 5x, about 60 fps, 120 with frame generation. |
| **Mortal Kombat: Shaolin Monks (PAL)**<br><sub>SLES-53524</sub> | 7 consoles<br>firmware 12.60, 13.00 | Full speed at 4x, about 50 fps, 100 with frame generation. |
| **Naruto Shippuuden: Ultimate Ninja 5 (PAL)**<br><sub>SLES-55605</sub> | 14 consoles<br>firmware 13.20, 13.60 | Full speed at 8x, about 25 fps; 50 with frame generation (no 50 FPS patch for it yet). |
| **Naruto: Ultimate Ninja 3 (PAL)**<br><sub>SLES-55237</sub> | 5 consoles<br>firmware 13.40, 13.60 | Full speed at 4x, about 25 fps; 50 with frame generation (no 50 FPS patch for it yet). |
| **NBA Live 2005**<br><sub>SLUS-21058</sub> | 5 consoles<br>firmware 12.20, 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **NBA Street V3**<br><sub>SLUS-21126</sub> | 6 consoles<br>firmware 12.70, 13.60 | Full speed at 4x, about 55 fps, 120 with frame generation. |
| **NBA Street Vol. 2**<br><sub>SLUS-20651</sub> | 21 consoles<br>firmware 7.61, 13.60 | Mostly full speed at 4x, with dips (about 60 fps), 120 with frame generation. |
| **Need for Speed: Carbon (Collector's Edition)**<br><sub>SLUS-21494</sub> | 20 consoles<br>firmware 11.40 to 12.70 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Need for Speed: Carbon (PAL)**<br><sub>SLES-54323</sub> | 9 consoles<br>firmware 12.70 to 13.60 | Full speed at 4x, about 50 fps, 100 with frame generation. |
| **Need for Speed: Carbon (PAL)**<br><sub>SLES-54321</sub> | PS5 10.60 | Starts; no play time recorded. |
| **Need for Speed: Hot Pursuit 2**<br><sub>SLUS-20362</sub> | 12 consoles<br>firmware 13.42, 13.60 | Full speed at 8x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Need for Speed: Most Wanted**<br><sub>SLUS-21267</sub> | 14 consoles<br>firmware 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Need for Speed: Most Wanted (Black Edition)**<br><sub>SLUS-21351</sub> | 121 consoles<br>firmware 7.00 to 13.60 | Recommended: 6x. Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Need for Speed: Most Wanted (Black Edition) (PAL)**<br><sub>SLES-53857</sub> | 6 consoles<br>firmware 12.40 | Mostly full speed at 6x, with dips (about 50 fps), 100 with frame generation. |
| **Need for Speed: Most Wanted (PAL)**<br><sub>SLES-53559</sub> | 48 consoles<br>firmware 12.40, 13.60 | Full speed at 4x, about 50 fps, 100 with frame generation. |
| **Need for Speed: ProStreet**<br><sub>SLUS-21658</sub> | 5 consoles<br>firmware 13.60 | Full speed at 8x, about 60 fps, 120 with frame generation. |
| **Need for Speed: Underground**<br><sub>SLUS-20811</sub> | 48 consoles<br>firmware 11.60 to 13.60 | Full speed at 6x, about 35 fps; frame generation needs a steady 30 or 60 fps, which this game doesn't keep. |
| **Need for Speed: Underground (PAL)**<br><sub>SLES-51967</sub> | 17 consoles<br>firmware 8.40 to 13.60 | Full speed at 6x, about 25 fps; 50 with frame generation or the 50/60 FPS patch, 100 with both. |
| **Need for Speed: Underground 2**<br><sub>SLUS-21065</sub> | 138 consoles<br>firmware 11.60 to 13.60 | Full speed at 6x, about 60 fps with the 60 FPS patch (30 without); 60 with frame generation instead of the patch, 120 with both. |
| **Need for Speed: Underground 2 (Japan)**<br><sub>SLPM-65766</sub> | 6 consoles<br>firmware 13.40 | Full speed at 6x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **NFL Street 2**<br><sub>SLUS-21118</sub> | 10 consoles<br>firmware 13.40, 13.42 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **NFL Street 3**<br><sub>SLUS-21482</sub> | 5 consoles<br>firmware 13.20 to 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Oni**<br><sub>SLUS-20064</sub> | PS5 Pro 11.40 | Recommended: 4x, since 6x runs too slowly. |
| **Onimusha 3: Demon Siege**<br><sub>SLUS-20694</sub> | 10 consoles<br>firmware 6.02 to 13.60 | Mostly full speed at 6x, with dips (about 60 fps), 120 with frame generation. |
| **Onimusha: Warlords**<br><sub>SLUS-20018</sub> | 5 consoles<br>firmware 10.20 to 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Ookami**<br><sub>SLUS-21115</sub> | 6 consoles<br>firmware 11.20 to 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **OutRun 2006: Coast 2 Coast**<br><sub>SLUS-21274</sub> | 10 consoles<br>firmware 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Pac-Man World 2**<br><sub>SLUS-20224</sub> | 5 consoles<br>firmware 13.20 to 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Pac-Man World 3**<br><sub>SLUS-21219</sub> | 8 consoles<br>firmware 13.60 | Full speed at 8x, about 60 fps, 120 with frame generation. |
| **PaRappa the Rapper 2**<br><sub>SCUS-97167</sub> | 6 consoles<br>firmware 12.40, 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **PES 2009: Pro Evolution Soccer (PAL)**<br><sub>SLES-55406</sub> | 4 consoles<br>firmware 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Peter Jackson's King Kong: The Official Game of the Movie**<br><sub>SLUS-21311</sub> | 6 consoles<br>firmware 10.20, 13.60 | Full speed at 4x, about 45 fps; frame generation needs a steady 30 or 60 fps, which this game doesn't keep. |
| **Prince of Persia: The Sands of Time**<br><sub>SLUS-20743</sub> | PS5 10.60 | Starts; no play time recorded. |
| **Prince of Persia: The Sands of Time (PAL)**<br><sub>SLES-51918</sub> | 9 consoles<br>firmware 13.60 | Full speed at 6x, about 25 fps; 50 with frame generation or the 50/60 FPS patch, 100 with both. |
| **Prince of Persia: The Two Thrones**<br><sub>SLUS-21287</sub> | 4 consoles<br>firmware 13.40 | Full speed at 4x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Prince of Persia: Warrior Within**<br><sub>SLUS-21022</sub> | PS5 10.60 | Mostly full speed at 4x, with dips: about 60 fps with the 60 FPS patch (30 without); 60 with frame generation instead of the patch, 120 with both. |
| **Prince of Persia: Warrior Within (PAL)**<br><sub>SLES-52822</sub> | 5 consoles<br>firmware 10.00 to 13.60 | Full speed at 4x, about 25 fps; 50 with frame generation or the 50/60 FPS patch, 100 with both. |
| **Pro Evolution Soccer 2011**<br><sub>SLUS-21942</sub> | 10 consoles<br>firmware 12.00 to 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Pro Evolution Soccer 2013**<br><sub>SLUS-21955</sub> | 5 consoles<br>firmware 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Pro Evolution Soccer 2014 (PAL)**<br><sub>SLES-55676</sub> | 10 consoles<br>firmware 13.20, 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Pro Evolution Soccer 2014 (PAL)**<br><sub>SLES-55673</sub> | 8 consoles<br>firmware 13.00, 13.40 | Full speed at 8x, about 50 fps, 100 with frame generation. |
| **Pro Evolution Soccer 4 (PAL)**<br><sub>SLES-52760</sub> | 6 consoles<br>firmware 11.60 to 13.60 | Full speed at 8x, about 50 fps, 100 with frame generation. |
| **Pro Evolution Soccer 6 (PAL)**<br><sub>SLES-54203</sub> | 25 consoles<br>firmware 8.00 to 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Pro Evolution Soccer 6 (PAL)**<br><sub>SLES-54362</sub> | 12 consoles<br>firmware 13.60 | Full speed at 4x, about 50 fps, 100 with frame generation. |
| **The Punisher**<br><sub>SLUS-20864</sub> | 20 consoles<br>firmware 11.20 to 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Radiata Stories**<br><sub>SLUS-21262</sub> | 7 consoles<br>firmware 12.20 to 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Ratatouille**<br><sub>SLUS-21541</sub> | 8 consoles<br>firmware 7.00 to 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Ratchet & Clank**<br><sub>SCUS-97199</sub> | 34 consoles<br>firmware 11.60 to 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Ratchet & Clank (PAL)**<br><sub>SCES-50916</sub> | 13 consoles<br>firmware 11.60 to 13.60 | Recommended: 6x. Mostly full speed at 4x, with dips (about 50 fps), 100 with frame generation. PS5SX2 has built-in widescreen for this disc. |
| **Ratchet & Clank 2: Going Commando**<br><sub>SCUS-97268</sub> | 9 consoles<br>firmware 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Ratchet & Clank 2: Locked and Loaded (PAL)**<br><sub>SCES-51607</sub> | 16 consoles<br>firmware 11.60 to 13.60 | Full speed at 6x, about 50 fps, 100 with frame generation. |
| **Ratchet & Clank 3**<br><sub>SCUS-97353</sub> | 10 consoles<br>firmware 10.60, 13.60 | Recommended: 6x. Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Ratchet & Clank 3 (PAL)**<br><sub>SCES-52456</sub> | 8 consoles<br>firmware 12.02 to 13.60 | Mostly full speed at 4x, with dips (about 40 fps); frame generation needs a steady 25 or 50 fps, which this game doesn't keep. |
| **Ratchet: Deadlocked**<br><sub>SCUS-97465</sub> | 10 consoles<br>firmware 12.40 to 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Ratchet: Gladiator (PAL)**<br><sub>SCES-53285</sub> | 5 consoles<br>firmware 11.60, 13.60 | Mostly full speed at 6x, with dips (about 50 fps), 100 with frame generation. |
| **Rayman 2: Revolution**<br><sub>SLUS-20138</sub> | PS5 12.00 | Full speed at 4x, about 60 fps with the 60 FPS patch (30 without); 60 with frame generation instead of the patch, 120 with both. |
| **Rayman 3: Hoodlum Havoc**<br><sub>SLUS-20601</sub> | 4 consoles<br>firmware 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Rayman Arena**<br><sub>SLUS-20272</sub> | PS5 12.00 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Rayman Revolution (PAL)**<br><sub>SLES-50044</sub> | 6 consoles<br>firmware 10.20 to 13.60 | Full speed at 8x, about 25 fps; 50 with frame generation or the 50 FPS patch, 100 with both. |
| **Rayman: Raving Rabbids**<br><sub>SLUS-21576</sub> | PS5 12.00 | Full speed at 4x, about 55 fps, 120 with frame generation. |
| **Red Dead Revolver**<br><sub>SLUS-20500</sub> | PS5 10.01 | Full speed at 4x, about 60 fps with the Force 60FPS patch (30 without); 60 with frame generation instead of the patch, 120 with both. |
| **Resident Evil 4**<br><sub>SLUS-21134</sub> | 16 consoles<br>firmware 12.70, 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation or Gabominated's 60 FPS patch (*Get patches and cheats* on the game's sheet), 120 with both. |
| **Resident Evil 4 (PAL)**<br><sub>SLES-53702</sub> | 20 consoles<br>firmware 13.20 to 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Resident Evil Outbreak: File #2**<br><sub>SLUS-20984</sub> | 5 consoles<br>firmware 10.20 to 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **Resident Evil: CODE Veronica X**<br><sub>SLUS-20184</sub> | 15 consoles<br>firmware 13.42, 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **Resident Evil: CODE Veronica X (PAL)**<br><sub>SLES-50306</sub> | 5 consoles<br>firmware 13.60 | Full speed at 4x, about 25 fps; 50 with frame generation (no 50 FPS patch for it yet). |
| **Resident Evil: Dead Aim**<br><sub>SLUS-20669</sub> | 9 consoles<br>firmware 13.00, 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Resident Evil: Outbreak**<br><sub>SLUS-20765</sub> | 5 consoles<br>firmware 13.00, 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation or Gabominated's 60 FPS patch (*Get patches and cheats* on the game's sheet), 120 with both. |
| **The Rise of the Kasai**<br><sub>SCUS-97416</sub> | PS5 10.60 | Full speed at 4x, about 55 fps, 120 with frame generation. |
| **Rule of Rose**<br><sub>SLUS-21448</sub> | 14 consoles<br>firmware 9.60 to 13.60 | Full speed at 5x, about 30 fps; 60 with frame generation or Gabominated's 60 FPS patch (*Get patches and cheats* on the game's sheet), 120 with both. |
| **Runabout 3: Neo Age (PAL)**<br><sub>SLES-51223</sub> | PS5 10.01 | Full speed at 6x, about 25 fps; 50 with frame generation (no 50 FPS patch for it yet). |
| **Saint Seiya: Meiou Hades Juunikyuu Hen (Japan)**<br><sub>SLPS-25744</sub> | 6 consoles<br>firmware 13.60 | Full speed at 5x, about 60 fps, 120 with frame generation. |
| **Scarface: The World Is Yours**<br><sub>SLUS-21111</sub> | 27 consoles<br>firmware 10.20 to 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Scarface: The World Is Yours (PAL)**<br><sub>SLES-54182</sub> | PS5 10.60 | Short test at 4x: about 60% speed. A fix for its graphics code came after the test and hasn't been re-tested. |
| **Shadow Hearts: Covenant**<br><sub>SLUS-21041</sub> | 6 consoles<br>firmware 13.42, 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Shadow of the Colossus**<br><sub>SCUS-97472</sub> | 26 consoles<br>firmware 11.20 to 13.60 | Mostly full speed at 4x, with dips (about 60 fps), 120 with frame generation. On the PS5 Pro with tuned settings (EE clock 180%, Instant DMA, fast MIN/MAX, clamp none) it reached 53–55 fps at 5x and 6x. |
| **Shadow the Hedgehog**<br><sub>SLUS-21261</sub> | 10 consoles<br>firmware 12.40 to 13.60 | Full speed at 8x, about 40 fps; frame generation needs a steady 30 or 60 fps, which this game doesn't keep. |
| **ShellShock: Nam '67**<br><sub>SLUS-20828</sub> | PS5 10.60 | Full speed at 4x, about 60 fps with the 60 FPS patch (30 without); 60 with frame generation instead of the patch, 120 with both. A fix for its graphics code came after the test and hasn't been re-tested. |
| **Shin Megami Tensei: Persona 3 FES**<br><sub>SLUS-21621</sub> | 6 consoles<br>firmware 12.70 to 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **Shinobi**<br><sub>SLUS-20459</sub> | 5 consoles<br>firmware 13.20, 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Shrek 2**<br><sub>SLUS-20745</sub> | 5 consoles<br>firmware 12.70, 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Silent Hill 2**<br><sub>SLUS-20228</sub> | 23 consoles<br>firmware 13.42, 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Silent Hill 2: Director's Cut (PAL)**<br><sub>SLES-51156</sub> | 10 consoles<br>firmware 12.70, 13.60 | Full speed at 6x, about 25 fps; 50 with frame generation or the 50 FPS patch, 100 with both. |
| **Silent Hill 3**<br><sub>SLUS-20622</sub> | 29 consoles<br>firmware 13.00, 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Silent Hill 4: The Room**<br><sub>SLUS-20873</sub> | 7 consoles<br>firmware 9.60, 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation or Gabominated's 60 FPS patch (*Get patches and cheats* on the game's sheet), 120 with both. |
| **Silent Hill: Origins**<br><sub>SLUS-21731</sub> | 17 consoles<br>firmware 13.00, 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Silent Hill: Shattered Memories**<br><sub>SLUS-21899</sub> | 7 consoles<br>firmware 10.60 to 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **The Simpsons Game**<br><sub>SLUS-21665</sub> | 6 consoles<br>firmware 13.60 | Full speed at 6x, about 55 fps with the 60 FPS patch (30 without); 60 with frame generation instead of the patch, 120 with both. |
| **The Simpsons: Hit & Run**<br><sub>SLUS-20624</sub> | 71 consoles<br>firmware 11.60 to 13.60 | Full speed at 5x, about 55 fps, 120 with frame generation. |
| **The Simpsons: Hit & Run (PAL)**<br><sub>SLES-51897</sub> | 23 consoles<br>firmware 12.60 to 13.60 | Full speed at 6x, about 50 fps, 100 with frame generation. |
| **The Simpsons: Road Rage**<br><sub>SLUS-20305</sub> | 8 consoles<br>firmware 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **The Sims 2 (PAL)**<br><sub>SLES-53718</sub> | 7 consoles<br>firmware 13.42, 13.60 | Full speed at 4x, about 50 fps with the 50 FPS patch (25 without); 50 with frame generation instead of the patch, 100 with both. |
| **SLUS_219.78.DBZBT4B14REV2**<br><sub>SLUS-21978</sub> | 45 consoles<br>firmware 12.60, 13.60 | Full speed at 8x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **Sly 2: Band of Thieves**<br><sub>SCUS-97316</sub> | 8 consoles<br>firmware 12.60, 13.60 | Slowdowns at 3x: full speed only 44% of the time; frame generation doesn't add frames while it's slow. |
| **Sly Cooper and the Thievius Raccoonus**<br><sub>SCUS-97198</sub> | 24 consoles<br>firmware 12.60, 13.60 | Mostly full speed at 4x, with dips (about 60 fps), 120 with frame generation. |
| **Sly Raccoon (PAL)**<br><sub>SCES-50917</sub> | 5 consoles<br>firmware 12.00, 13.60 | Full speed at 6x, about 50 fps, 100 with frame generation. |
| **SOCOM II: U.S. Navy SEALs**<br><sub>SCUS-97275</sub> | 7 consoles<br>firmware 12.02 to 13.60 | Recommended: 6x, online (see [Online play](#online-play)). Full speed at 5x, about 40 fps; frame generation needs a steady 30 or 60 fps, which this game doesn't keep. |
| **Sonic Gems Collection (PAL)**<br><sub>SLES-53350</sub> | PS5 12.00 | Slowdowns at 4x (about 90% speed); frame generation doesn't add frames while it's slow. |
| **Sonic Heroes**<br><sub>SLUS-20718</sub> | 12 consoles<br>firmware 13.20, 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Sonic Mega Collection Plus**<br><sub>SLUS-20917</sub> | 10 consoles<br>firmware 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Sonic Riders**<br><sub>SLUS-21331</sub> | 5 consoles<br>firmware 13.40, 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Sonic Unleashed (PAL)**<br><sub>SLES-55380</sub> | 6 consoles<br>firmware 12.70, 13.60 | Full speed at 4x, about 25 fps; 50 with frame generation or the 50/60 FPS patch, 100 with both. |
| **SoulCalibur II**<br><sub>SLUS-20643</sub> | 10 consoles<br>firmware 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **SoulCalibur III**<br><sub>SLUS-21216</sub> | 7 consoles<br>firmware 10.20, 13.20 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Spartan: Total Warrior (PAL)**<br><sub>SLES-53393</sub> | 7 consoles<br>firmware 10.01, 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Spider-Man**<br><sub>SLUS-20336</sub> | 7 consoles<br>firmware 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Spider-Man 2**<br><sub>SLUS-20776</sub> | 23 consoles<br>firmware 9.00, 13.60 | Full speed at 4x, about 60 fps with the 60 FPS patch (30 without); 60 with frame generation instead of the patch, 120 with both. |
| **Spider-Man 3**<br><sub>SLUS-21552</sub> | 5 consoles<br>firmware 12.70 to 13.60 | Mostly full speed at 4x, with dips (about 60 fps), 120 with frame generation. |
| **SSX 3**<br><sub>SLUS-20772</sub> | 14 consoles<br>firmware 12.60, 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **SSX Tricky**<br><sub>SLUS-20326</sub> | 15 consoles<br>firmware 8.00, 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Star Wars: Battlefront**<br><sub>SLUS-20898</sub> | 7 consoles<br>firmware 11.60, 12.00 | Full speed at 4x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Star Wars: Episode III - Revenge of the Sith**<br><sub>SLUS-21143</sub> | 6 consoles<br>firmware 9.60, 12.70 | Full speed at 6x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **The Suffering**<br><sub>SLUS-20636</sub> | 5 consoles<br>firmware 9.20 to 13.42 | Full speed at 4x, about 60 fps with the 60 FPS patch (30 without); 60 with frame generation instead of the patch, 120 with both. |
| **Tales of the Abyss**<br><sub>SLUS-21386</sub> | 9 consoles<br>firmware 13.42, 13.60 | Full speed at 4x, about 35 fps; frame generation needs a steady 30 or 60 fps, which this game doesn't keep. |
| **Teenage Mutant Ninja Turtles**<br><sub>SLUS-20716</sub> | 5 consoles<br>firmware 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Teenage Mutant Ninja Turtles (2007)**<br><sub>SLUS-21595</sub> | PS5 12.00 | Full speed at 6x, about 60 fps, 120 with frame generation. A crash at first start on firmware 12.00 has been fixed. |
| **Tekken 4**<br><sub>SLUS-20328</sub> | 16 consoles<br>firmware 13.00 to 13.40 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Tekken 4 (PAL)**<br><sub>SCES-50878</sub> | 7 consoles<br>firmware 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Tekken 5**<br><sub>SLUS-21059</sub> | 46 consoles<br>firmware 10.01 to 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Tekken 5 (PAL)**<br><sub>SCES-53202</sub> | 24 consoles<br>firmware 10.40, 13.60 | Full speed at 8x, about 60 fps, 120 with frame generation. |
| **Tekken Tag Tournament**<br><sub>SLUS-20001</sub> | 19 consoles<br>firmware 12.00 to 13.60 | Slowdowns at 4x: full speed only 14% of the time; frame generation doesn't add frames while it's slow. |
| **Tekken Tag Tournament (PAL)**<br><sub>SCES-50001</sub> | 6 consoles<br>firmware 13.42 | Full speed at 5x, about 50 fps, 100 with frame generation. |
| **Tenchu: Fatal Shadows**<br><sub>SLUS-21129</sub> | PS5 10.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Tenchu: Wrath of Heaven**<br><sub>SLUS-20397</sub> | 6 consoles<br>firmware 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Test Drive Unlimited**<br><sub>SLUS-21490</sub> | PS5 12.00 | Full speed at 6x, about 60 fps, 120 with frame generation. Slowdowns at the start, probably shaders compiling. |
| **Test Drive: Eve of Destruction**<br><sub>SLUS-20910</sub> | PS5 12.00 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Tim Burton's The Nightmare Before Christmas: Oogie's Reveng (PAL)**<br><sub>SLES-53192</sub> | 7 consoles<br>firmware 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **TimeSplitters 2**<br><sub>SLUS-20314</sub> | 5 consoles<br>firmware 12.70 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Tom & Jerry: War of the Whiskers**<br><sub>SLUS-20355</sub> | 13 consoles<br>firmware 13.42, 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Tom Clancy's Rainbow Six: Lockdown (PAL)**<br><sub>SLES-53104</sub> | PS5 10.60 | Mostly full speed at 4x, with dips (about 30 fps); 60 with frame generation (no 60 FPS patch for it yet). |
| **Tom Clancy's Splinter Cell: Chaos Theory (PAL)**<br><sub>SLES-53287</sub> | PS5 10.60 | Full speed at 4x, about 45 fps; frame generation needs a steady 25 or 50 fps, which this game doesn't keep. |
| **Tom Clancy's Splinter Cell: Double Agent (PAL)**<br><sub>SLES-53826</sub> | PS5 10.60 | Full speed at 4x, about 40 fps; frame generation needs a steady 25 or 50 fps, which this game doesn't keep. |
| **Tom Clancy's Splinter Cell: Pandora Tomorrow**<br><sub>SLUS-20958</sub> | PS5 10.60 | Full speed at 4x, about 35 fps; frame generation needs a steady 30 or 60 fps, which this game doesn't keep. |
| **Tony Hawk's Pro Skater 3**<br><sub>SLUS-20013</sub> | 14 consoles<br>firmware 13.20, 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Tony Hawk's Pro Skater 4**<br><sub>SLUS-20504</sub> | 7 consoles<br>firmware 13.20, 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Tony Hawk's Project 8**<br><sub>SLUS-21444</sub> | PS5 10.01 | Full speed at 4x, about 60 fps, 120 with frame generation. With its 60 FPS patch. |
| **Tony Hawk's Underground**<br><sub>SLUS-20731</sub> | 8 consoles<br>firmware 5.50, 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Tony Hawk's Underground 2**<br><sub>SLUS-20965</sub> | 15 consoles<br>firmware 7.00 to 13.20 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **Transformers (2004)**<br><sub>SLUS-20668</sub> | 6 consoles<br>firmware 12.70, 13.60 | Slowdowns at 4x: full speed only 19% of the time; frame generation doesn't add frames while it's slow. |
| **True Crime: New York City**<br><sub>SLUS-21106</sub> | 9 consoles<br>firmware 13.40, 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **True Crime: Streets of LA**<br><sub>SLUS-20550</sub> | 13 consoles<br>firmware 13.42, 13.60 | Full speed at 4x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **Turok: Evolution**<br><sub>SLUS-20333</sub> | 5 consoles<br>firmware 13.00 to 13.60 | Full speed at 4x, about 55 fps, 120 with frame generation. |
| **Twisted Metal: Black**<br><sub>SCUS-97101</sub> | 10 consoles<br>firmware 7.61 to 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Ultimate Spider-Man**<br><sub>SLUS-20870</sub> | 10 consoles<br>firmware 13.42 | Mostly full speed at 4x, with dips (about 30 fps); 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Ultimate Spider-Man (Limited Edition)**<br><sub>SLUS-21285</sub> | 16 consoles<br>firmware 12.02 to 13.60 | Full speed at 5x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Urban Chaos: Riot Response**<br><sub>SLUS-21390</sub> | 5 consoles<br>firmware 10.01 to 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation or the 60 FPS patch, 120 with both. |
| **Urban Reign**<br><sub>SLUS-21209</sub> | 13 consoles<br>firmware 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Valkyrie Profile 2: Silmeria**<br><sub>SLUS-21452</sub> | 7 consoles<br>firmware 12.02 to 13.60 | Mostly full speed at 4x, with dips (about 60 fps), 120 with frame generation. |
| **Virtua Tennis 2 (PAL)**<br><sub>SLES-51232</sub> | 5 consoles<br>firmware 11.60, 13.20 | Full speed at 8x, about 60 fps, 120 with frame generation. |
| **The Warriors**<br><sub>SLUS-21215</sub> | 15 consoles<br>firmware 12.02, 13.60 | Full speed at 8x, about 30 fps; 60 with frame generation or Gabominated's 60 FPS BETA patch (*Get patches and cheats* on the game's sheet), 120 with both. |
| **The Warriors (PAL)**<br><sub>SLES-53443</sub> | 8 consoles<br>firmware 11.60, 13.60 | Full speed at 2x, about 25 fps; 50 with frame generation (no 50 FPS patch for it yet). |
| **World Soccer Winning Eleven 10 (Japan)**<br><sub>SLPM-66374</sub> | 15 consoles<br>firmware 13.00 to 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **WWE SmackDown! Here Comes the Pain**<br><sub>SLUS-20787</sub> | 36 consoles<br>firmware 12.40, 12.70 | Full speed at 8x, about 60 fps, 120 with frame generation. |
| **WWE SmackDown! Shut Your Mouth**<br><sub>SLUS-20483</sub> | 12 consoles<br>firmware 12.40, 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **WWE SmackDown! vs. RAW**<br><sub>SLUS-21060</sub> | 7 consoles<br>firmware 13.40, 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **WWE SmackDown! vs. RAW 2006**<br><sub>SLUS-21286</sub> | 8 consoles<br>firmware 4.50 to 13.42 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **WWE SmackDown! vs. RAW 2007**<br><sub>SLUS-21427</sub> | 9 consoles<br>firmware 10.20, 13.60 | Full speed at 8x, about 60 fps, 120 with frame generation. |
| **WWE SmackDown! vs. Raw 2011**<br><sub>SLUS-21939</sub> | 14 consoles<br>firmware 13.20 to 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **The X-Files: Resist or Serve**<br><sub>SLUS-20179</sub> | PS5 12.00 | Short test at 4x: full speed, about 30 fps; 60 with frame generation or Gabominated's 60 FPS patch (*Get patches and cheats* on the game's sheet), 120 with both. |
| **X-Men Legends**<br><sub>SLUS-20656</sub> | 5 consoles<br>firmware 12.40, 13.60 | Full speed at 6x, about 60 fps, 120 with frame generation. |
| **X-Men Legends II: Rise of Apocalypse**<br><sub>SLUS-21138</sub> | 3 consoles<br>firmware 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **X-Men Origins: Wolverine**<br><sub>SLUS-21880</sub> | 7 consoles<br>firmware 12.40, 13.42 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **X-Men: Next Dimension**<br><sub>SLUS-20279</sub> | PS5 12.00 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **X-Men: The Official Game**<br><sub>SLUS-21107</sub> | PS5 12.00 | Full speed at 4x, about 60 fps with the 60 FPS patch (30 without); 60 with frame generation instead of the patch, 120 with both. |
| **X2: Wolverine's Revenge**<br><sub>SLUS-20337</sub> | 3 consoles<br>firmware 12.20, 13.60 | Full speed at 4x, about 35 fps; frame generation needs a steady 30 or 60 fps, which this game doesn't keep. |
| **Xenosaga Episode I: Der Wille zur Macht**<br><sub>SLUS-20469</sub> | 18 consoles<br>firmware 13.00 to 13.60 | Full speed at 6x, about 40 fps; frame generation needs a steady 30 or 60 fps, which this game doesn't keep. |
| **Xenosaga Episode III: Also Sprach Zarathustra**<br><sub>SLUS-21389</sub> | 5 consoles<br>firmware 12.70 | Full speed at 6x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **Yu-Gi-Oh! Capsule Monster Coliseum**<br><sub>SLUS-20940</sub> | PS5 12.00 | Full speed at 4x, about 60 fps, 120 with frame generation. |
| **Yu-Gi-Oh! The Duelists of the Roses**<br><sub>SLUS-20515</sub> | 12 consoles<br>firmware 13.00, 13.60 | Full speed at 6x, about 30 fps; 60 with frame generation (no 60 FPS patch for it yet). |
| **Zone of the Enders**<br><sub>SLUS-20148</sub> | 5 consoles<br>firmware 10.20, 13.60 | Full speed at 4x, about 60 fps, 120 with frame generation. |

## Known limitations

- **Some games are too heavy for 6x on a regular PS5.** [Tested games](#tested-games) shows what ran at full speed where, and [PERFORMANCE.md](PERFORMANCE.md) what to change for a slow game.
- **RetroAchievements is softcore only:** hardcore mode isn't available.
- **USB keyboard and mouse don't work on firmware 11.x and 12.00** yet. [The keyboard and mouse section](#usb-keyboard-and-mouse) has the details.
- **Restart needed for a few settings:** the renderer and MTVU only change when the game restarts.
- **Covers need the PS5SX2 Helper,** which gives the app `/data` before it starts. Without it, nothing downloads.

## Building from source

The PS5 layer lives in [`ps5/`](ps5/). [`ps5/README.md`](ps5/README.md) covers the layout, dependencies and build steps. Everything else in this repository is PCSX2, with the port's changes as commits on top.

## Credits

- **The PCSX2 Dev Team,** for PCSX2, which does all the emulating.
- **[Mihawk-99](https://github.com/mihawk-99),** for the Vulkan driver all of PS5SX2 runs on: a modified version of ps5vk, his native Vulkan driver for the PS5's GPU from [PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan), tweaked specifically for PS5SX2. PCSX2's hardware renderer, the upscaling and the 4K output all go through it. He also brings Mesa's RADV to the PS5 in [PS5_Mesa](https://github.com/mihawk-99/PS5_Mesa).
- **BlackBearReloaded,** for ps5-native-app-boilerplate.
- **John Törnblom,** for the ps5-payload-dev SDK.
- **[xlenore/ps2-covers](https://github.com/xlenore/ps2-covers)** and the **[LaunchBox Games Database](https://gamesdb.launchbox-app.com),** for the covers the shelf downloads (the LaunchBox ones are box fronts, backs, spines and discs, fetched one at a time and kept on the console; the art belongs to its makers).
- **Gabriel Fonseca ([gbfonseca](https://github.com/gbfonseca)),** for the RetroAchievements groundwork PS5SX2's achievements are built on.
- **[RetroAchievements](https://retroachievements.org),** for the achievements and its rcheevos library.
- **The makers of the [PCSX2 HD Texture Packs](https://archive.org/details/pcsx2-hd-texture-packs),** for the packs the shelf downloads.
- **[PS Rewired](https://psrewired.com),** for keeping PS2 online games alive.
- **OnionHEN,** which the PS5SX2 Helper is based on.
- **drakmor,** for [ShadowMountPlus](https://github.com/drakmor/ShadowMountPlus), and **VoidWhisper,** for ShadowMount, which it's based on.
- **Tamariba Devs,** for [OpenPS2BIOS](https://github.com/TamaribaEmu/OpenPS2BIOS) (MIT), the open-source BIOS PS5SX2 ships for players without their own.
- **The [Eden](https://git.eden-emu.dev) emulator project** and **lsfg-vk,** whose port of Lossless Scaling's frame generation PS5SX2's is based on (GPL-3.0-or-later). Lossless Scaling itself is not included: its shaders come from the player's own Lossless.dll.
- **Project Nayuki's QR Code generator and Font Awesome Free:** see [`ps5/README.md`](ps5/README.md) for their licences; **Mbed TLS, libarchive** and the other libraries in [`ps5/third_party/`](ps5/third_party/README.md): see its README.

## Contributors

Thanks to everyone who sent a pull request. These went into PS5SX2 2.50, ported by hand into the release's commits:

- **[heni0xyz](https://github.com/heni0xyz):** the Polish translation ([#62](https://github.com/Swordpdf/PS5SX2/pull/62))
- **[dann1k](https://github.com/dann1k):** the Russian translation ([#63](https://github.com/Swordpdf/PS5SX2/pull/63))
- **[Gtes](https://github.com/Gtes):** the Ukrainian translation ([#80](https://github.com/Swordpdf/PS5SX2/pull/80))
- **[phoenixbearded](https://github.com/phoenixbearded):** the PS2 HDD image settings ([#60](https://github.com/Swordpdf/PS5SX2/pull/60))
- **[Shadow1363](https://github.com/Shadow1363):** Buzz! buzzer support ([#91](https://github.com/Swordpdf/PS5SX2/pull/91))
- **[bobrass](https://github.com/bobrass):** achievements on discs whose files are flagged multi-extent ([#98](https://github.com/Swordpdf/PS5SX2/pull/98))

## Licence

PS5SX2 is GPL-3.0-or-later, like PCSX2. The licence text is [`COPYING.GPLv3`](COPYING.GPLv3). Third-party parts keep their own licences.

## Disclaimer

PS5SX2 is an independent project. It isn't affiliated with or endorsed by the PCSX2 team or Sony Interactive Entertainment.

"PlayStation", "PS2" and "PS5" are trademarks of Sony Interactive Entertainment. Game names belong to their owners.

Please use your own BIOS and your own games.

---

<p align="center">
  Made by swordpdf: Discord <b>sword.pdf</b> · X <a href="https://x.com/sword_pdf">@sword_pdf</a>
</p>
