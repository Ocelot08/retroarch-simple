# Status of the menu redesign

Updated 28 Dec 2026. Branch `claude/nice-johnson-2sqx2f`. Update this file
when work lands; `CLAUDE.md` has the rules, `docs/menu-redesign/` the detail.

## Built

The Simple layout and driver: Home, Games (shelves, lists, Systems, a game's
page), Downloads, Settings, Help, Quick Setup's first pass, Light Mode, and
Gamepad Mode.

## Done on 28 Dec

Four bugs seen on the emulator on 29 Nov:

- Back from System Files goes to Downloads, not Home.
- Favorites' covers no longer show under the hint bar in Gamepad Mode.
- Show Box Art reads BOX ART, not BOXART.
- Systems: covers that do not load are left out; if none loads, the
  system's first letter is on a tile.

Using Games with a gamepad:

- Recent and Favorites have the line at the left, as other rows do.
- Down from either goes to its covers: an outline that is not in the
  highlight colour, left and right between games, OK for the game's page.
- The line at the left is in the highlight colour in touch mode too.

Checked in a Mac build against the build before, in touch and Gamepad Mode,
dark and light. The Android test app builds. **Not yet seen on a phone.**

## Not committed, on Nick's Mac

Leave these alone until Nick says otherwise:

- `configuration.c`: keeps which controller a player uses.
- `simple_fonts/WorkSans-Light.ttf`: a larger dot under letters such as ệ.

## Next

- Try the above on the phone, with a physical controller.
- Content Downloader (Downloads, More Downloads) has the Back code System
  Files had, so it probably goes Home too. Not tried.
- `docs/menu-redesign/next.md` has the rest: ideas, decisions for Nick, and
  what is not tested.
