<img src="docs/icon.png" width="96" alt="RetroArch Simple icon">

# RetroArch Simple

**RetroArch, made simple for your phone.**

RetroArch Simple is a version of
[RetroArch](https://github.com/libretro/RetroArch) for Android phones. It has
the same emulators underneath, with a guided setup, a cleaner menu and touch
controls you can arrange yourself.

<table>
  <tr>
    <td align="center"><img src="docs/simple-menu/quick-setup.png" width="200" alt="Quick Setup asking what kind of menu layout, Touchscreen or Controller"><br>Quick Setup</td>
    <td align="center"><img src="docs/simple-menu/home.png" width="200" alt="Home, with the last game to continue, Games, Downloads, Settings and Help"><br>Home</td>
    <td align="center"><img src="docs/simple-menu/games.png" width="200" alt="Games, with rows of recent and favorite games"><br>Games</td>
    <td align="center"><img src="docs/simple-menu/editor.png" width="200" alt="The touch controls editor over a game, with its bar and grid"><br>Touch controls editor</td>
  </tr>
</table>

> **Note:** this fork was made with [Claude Code](https://claude.com/claude-code),
> Anthropic's AI coding tool. Its changes to RetroArch were written by
> Claude Code at the repository owner's direction. It is not affiliated
> with or supported by the RetroArch/libretro project.

## What's special about it

### Get started quickly

Quick Setup opens the first time you start the app. It's four short steps:

1. **Your menu:** touchscreen or controller.
2. **Your games:** pick a folder, and your games are found and sorted by system.
3. **Your emulators:** it suggests one (a "core") for each system it found, and
   downloads any you don't have.
4. **Play:** your games are ready. If a system needs extra BIOS files, it tells
   you first.

<table>
  <tr>
    <td align="center"><img src="docs/simple-menu/quick-setup.png" width="200" alt="Step 1: What kind of menu layout? Touchscreen or Controller"><br>1. Your menu</td>
    <td align="center"><img src="docs/simple-menu/quick-setup-games.png" width="200" alt="Step 2: Where are your games? Choose games folder"><br>2. Your games</td>
    <td align="center"><img src="docs/simple-menu/quick-setup-cores.png" width="200" alt="Step 3: Cores for your games, for the 10 systems found"><br>3. Your emulators</td>
    <td align="center"><img src="docs/simple-menu/quick-setup-done.png" width="200" alt="Step 4: You're all set, 370 games in 10 systems are ready to play"><br>4. Play</td>
  </tr>
</table>

You can run it again from **Help**. Games and BIOS files are not included.

### Easy to understand, easy to find what you need

Menus use plain names and put what matters most up front, so you spend less time
in menus and more time playing.

Home has just four choices: **Games**, **Downloads**, **Settings** and **Help**,
plus **Continue** for your last game. Less-used options are under **More**, and
RetroArch's full settings are still there, under **All Settings**.

- **Cores** lists systems by name, with a suggested emulator for each, instead
  of one long list of emulators.
- **A game's page** has what you'd do with a game: play it, favorite it, or
  pick its emulator.
- **The menu in a game** starts with resuming, saving and loading.

<table>
  <tr>
    <td align="center"><img src="docs/simple-menu/settings.png" width="200" alt="Settings, in short groups"><br>Settings</td>
    <td align="center"><img src="docs/simple-menu/cores.png" width="200" alt="Cores, a list of systems with the suggested emulator beside each"><br>Cores</td>
    <td align="center"><img src="docs/simple-menu/game-page.png" width="200" alt="A game's page, with Play, Favorite, Emulator and Information"><br>A game's page</td>
    <td align="center"><img src="docs/simple-menu/game-menu.png" width="200" alt="The menu in a game, with Resume, Save State and Load State"><br>Menu in a game</td>
  </tr>
</table>

### A new design

The menu was redesigned for phones, with large text and your games' box art.

- **Light and dark modes**, and a choice of highlight colors.
- **Gamepad Mode**, a layout made for using the menu with a controller.
- RetroArch's other menus are still included, if you prefer one of them.

<table>
  <tr>
    <td align="center"><img src="docs/simple-menu/light-home.png" width="200" alt="Home in light mode"><br>Home, light mode</td>
    <td align="center"><img src="docs/simple-menu/light-games.png" width="200" alt="Games in light mode"><br>Games, light mode</td>
    <td align="center"><img src="docs/simple-menu/light-settings.png" width="200" alt="Settings in light mode"><br>Settings, light mode</td>
    <td align="center"><img src="docs/simple-menu/gamepad-mode.png" width="200" alt="Home in Gamepad Mode, above the touch gamepad"><br>Gamepad Mode</td>
  </tr>
</table>

### Touch controls you can edit

- **Move and resize** any button, and the game screen too.
- **Add your own buttons**, such as fast-forward or save state, and turn off
  the ones you don't use.
- **Change the style** to outlined or filled buttons, which stay sharp at any size.
- **Save different layouts**, and use one for a single game or emulator.
- **Start with 20 built-in gamepads.** Games start on the one for their system
  when there is one.

<table>
  <tr>
    <td align="center"><img src="docs/simple-menu/in-game.png" width="200" alt="A Game Boy Advance game with its touch controls"><br>In a game</td>
    <td align="center"><img src="docs/simple-menu/editor-size.png" width="200" alt="The face buttons selected, with Size and Shape sliders"><br>Size and shape</td>
    <td align="center"><img src="docs/simple-menu/editor-controls.png" width="200" alt="The list of controls, each on or off"><br>Turn controls on or off</td>
  </tr>
</table>

See the [touch layout editor guide](docs/touch-layout/README.md) for everything
it can do.

## Get the app

**[Download the latest release](https://github.com/Ocelot08/retroarch-simple/releases/latest)**,
then open the `.apk` file on your phone. Allow installs from your browser or file
manager if Android asks.

It needs a 64-bit (arm64) phone with Android 5 or later. It installs beside
RetroArch from the Play Store, but both keep their files in the same `RetroArch`
folder in the phone's storage. This is an early version. You can also
[build it yourself](#building-the-android-apk).

For help with RetroArch itself, see the
[libretro documentation](https://docs.libretro.com/).

## Details

- The app's id is `com.retroarch.custom.simpletest`.
- Menu assets, touch controls, controller profiles and core info files are
  bundled in the APK.
- Saves, save states and game lists are kept in the `RetroArch` folder in the
  phone's storage.
- The built-in gamepads are made by
  `pkg/android/phoenix/system_overlays/make_overlays.py`. The Nintendo DS and
  3DS ones follow the layouts of RetroArch's DS and 3DS overlays. All use
  pictures from, or drawn after, RetroArch's
  [common-overlays](https://github.com/libretro/common-overlays) (CC BY 4.0).
- How the menu was designed and built is in
  [docs/menu-redesign](docs/menu-redesign/README.md).

## Building the Android APK

Needs the Android SDK and NDK 29.0.14206865.

```sh
cd pkg/android/phoenix
./bundle_assets.sh          # fetches and stages the bundled assets
./gradlew assembleCustomRelease \
   -PRELEASE_STORE_FILE=<keystore> -PRELEASE_STORE_PASSWORD=<password> \
   -PRELEASE_KEY_ALIAS=<alias> -PRELEASE_KEY_PASSWORD=<password>
```

The APK is written to `build/outputs/apk/custom/release/`. Sign every
build with the same key, or Android will not install it over the
previous one.

## License

RetroArch is licensed under the GNU General Public License v3; see
[COPYING](COPYING). This fork is under the same license.
