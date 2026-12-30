# Status of the menu redesign

Updated 30 Dec 2026. Branch `claude/nice-johnson-2sqx2f`. Update this file
when work lands; `CLAUDE.md` has the rules, `docs/menu-redesign/` the detail.

## Built

The Simple layout and driver: Home, Games (shelves, lists, Systems, a game's
page), Add Folder, Downloads, Cores, Settings, Help, Quick Setup, the in-game
menu, Light Mode, and Gamepad Mode.

## One app, RetroArch Simple (29 Dec)

The test app is now the app: RetroArch Simple, with a blocky violet icon,
using the phone's `RetroArch` folder. RetroArch Custom is no longer built.
On the phone, it installs over the last build, shows the new name and icon,
and lists the same systems and cores from the new folder.

Release 0.1.0 (29 Dec) is on GitHub, built from `54e58ff7e8` and signed with
`ra-tester.keystore`. `test_simple_menu.sh` passed with it on the phone. A
first start on a phone with no RetroArch files has not been tried.

Quick Setup was run through on the phone (29 Dec) with cores already
installed: it scanned 1,909 files, found the same 370 games in 10 systems,
and changed no list. With every core already there, its Cores step says
"Continue" in place of "I'll do it later" (after 0.1.0). Downloading cores
from it was not tried.

## Done on 30 Dec

Release 0.2.0 has all of this, built from `710949fc57`. On the phone it
installs over the last build, and `test_simple_menu.sh` passes with it.

- **Quick Setup asks about box art**: a new step after Cores and the BIOS
  reminder, so five steps. Yes starts Box Art's "Download for all systems" in
  the background, once the scan has ended if one is running. It is left out
  when no games were found.
- **The Cores page's headline** follows what it is doing: "Scanning
  folders...", then "Download your cores". The text under the first says
  cores can be added later in Downloads > Cores. With every core already there, or no
  games found, it is still "Cores for your games".
- **D-pad and RetroArch button**: in portrait, the D-pad's touch area ended
  past the button on 14 system gamepads, so a touch there pressed both. Its
  right side is shorter; the directions are the same. A gamepad already on a
  phone keeps the old area until Reset Gamepad.
- **Progress messages** are see-through in Simple's menu, so the rows behind
  them can be read. In a game, and in the other menus, they are as before.

- **Touch Layout** names the gamepad in use beside Edit Layout, in the
  highlight, and how many there are beside Load Gamepad.
- **Home's header**: with a game to continue or one paused, a tap anywhere on
  its picture opens it, from under the top line down.
- Loading a gamepad whose file is gone no longer copies a path onto itself,
  which stopped the Mac build.

Seen on the phone: Quick Setup's steps and scanning text, the see-through
messages and Touch Layout's texts. The D-pad's areas were checked on the Mac.
Not yet checked on a phone: box art downloading from Quick Setup.

## Done on the night of 28 to 29 Dec

Pushed 29 Dec. Checked in a Mac build against the build before. On
the phone (29 Dec, RetroArch Simple), `test_simple_menu.sh` passes: Home, Settings,
Help, Quick Setup's first step and Cancel, Games, Add Folder, Downloads with
More open, Interface, and Gamepad Mode with the touch gamepad.

- **In-game menu and paused Home** (`d9c4636f0c`): the game's name and picture
  at the top, tapped to resume.
- **Add Folder and Cores** (`00fc0c5d9d`): pages of their own, in Simple only.
  Cores is a list of systems, each with its cores, the suggested one first.
- **Quick Setup** (`cb26d102e8`): the final four steps and the BIOS reminder.
  It opens by itself once, then is in Help. Menu Format is at the end of
  Interface.
- **Downloads, Systems, headings** (`a5aa16fb9c`): Downloads is in new groups,
  with System Files and Content Downloader under More; Back from both goes to
  Downloads. A system with no covers has an empty
  card. The four All pages have headings, in RetroArch's own order. Lists end
  above the "Extracting" message. More room at the top in Gamepad Mode.
- **Simple's options stay in Simple** (`46b489fc7b`): XMB and Ozone show the
  same rows as RetroArch before the redesign. On Android, "fullscreen over
  notch" goes back to what it was when Simple is left.

## Done on the day of 29 Dec

Pushed 29 Dec. Checked in the Mac build, and on the phone (RetroArch Simple): the
menu, a game's menu, the layout editor (left with Cancel) and Close Game.

- **Cores for playlists**: in Simple, a system's playlist with no core gets
  the suggested one if it is installed, or the only one there is for it. It
  runs after a scan, after a core is downloaded, and at the first start for
  lists that are there already. A core set by hand is kept, and so is a list
  set back to none. With several cores and no suggested one, nothing is set.
- **In-game menu**: a softer fade over the game's picture, the name on one
  line, and the last options under More, which opens in place. Text over a
  bright picture has less contrast than before, by choice.
  Its Controls page's Touch Layout is now named Load Gamepad, as the page it
  opens is.
- **Layout editor**: the pause icon is hidden while it is open; it touched the
  bar's Controls.
- **Prompts** (Close Game and the like): the page under one stays still.
  Their corners are rounded as the cards are, and the question is set as a
  section heading, apart from its answers.
- **Highlights** on Games' covers and Systems' cards are rounded as they are,
  both in the highlight color.
- **Box Art** is on Games under More, and no longer in Systems.
- **Get Missing Box Art** starts with Download for All Systems, which goes
  through the lists one after another. Cancelling one cancels the rest.
- Games with no games leads with Add Folder's own Auto-scan folder row.
- **Toggle Controls** (touch layout): offers a Right Analog Stick on gamepads
  that only have a left one. A control is offered and added once, also after
  it was moved. Sticks are added side by side. A control added before the
  overlay was ever on the screen no longer gets lost.
- **Gamepads for 17 more systems**, 20 in all, each edited, reset or deleted
  like the others. A game starts on its system's one unless another gamepad was
  chosen. This takes back the 10 Nov decision (`d265c2c505`) that a system's
  gamepad is only picked by an override. An app that is updated gets the new
  ones; ones that were deleted stay deleted. Reset Gamepad, in a game on its
  system's gamepad, resets that one. The buttons were
  checked against the cores' documentation, not in each system's games.
- **Bugs found by random input**: the runtime log and the on-screen keyboard
  read past the end of short strings (`63fe524b7e`); a gamepad's OK did nothing
  on Reading Speed. Fixed.
- **Mac test kit** (kept outside this repo): opens the menu's pages, presses
  each row in Touch and Gamepad Mode, then sends random input to a build that
  checks memory. It runs without internet.
- Covers in Systems' cards are rounded on both sides; Add Folder's headline is
  in the text color; Home counts "systems", not "lists".
- **Quick Setup**: shorter copy; step 3 is "Cores for your games".

## To test on the phone

- Quick Setup: Android's folder picker, the scan of a real folder, fetching
  the databases, downloading the cores, and Cancel by finger.
- The suggested cores **azahar** (3DS) and **armsx2** (PlayStation 2): that
  each downloads, is marked as downloaded, and starts a game.
- The system gamepads: that a game of each system starts on its own, and the
  buttons, by finger. Arcade's 1 to 6 follow the core's order, which may not be
  the usual order in every fighting game.
- The notch: the setting coming back after leaving Simple, also after a
  restart; and the new Gamepad Mode spacing beside a camera cutout.
- The game's picture in the in-game menu, with real cores.

Also not tried anywhere: the Slang and Cg shader rows, cover files that are
damaged, and a core that needs no game.

## Known

- If `custom/Default.cfg` itself is the gamepad for all content (not Neo
  RetroPad's own file, as on the phone), choosing Default in one game and
  saving an override does not keep it: the game goes back to its system's.
- After adding a file to `simple_fonts/` or `simple_images/`, run
  `bundle_assets.sh` before building the APK, or the file is not in it.
- Four highlight colors are under 4.5:1 for text in Light Mode: yellow,
  orange, blue and green.
- In Gamepad Mode, Quick Setup's cards are cut off at the bottom of the menu.
- `configuration.c` has one check of `menu_layout` that does not look at the
  menu driver. It was left alone, as that file has the change below.

## Not committed, on Nick's Mac

Leave these alone until Nick says otherwise:

- `configuration.c`: keeps which controller a player uses.
- `simple_fonts/WorkSans-Light.ttf`: a larger dot under letters such as ệ.

## Next

- Play Online and About have no Simple version yet.
- `docs/menu-redesign/next.md` has older ideas and decisions; some are done.
