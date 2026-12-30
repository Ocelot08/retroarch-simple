<img src="docs/icon.png" width="96" alt="RetroArch Simple icon">

# RetroArch Simple

**RetroArch, a bit more simple.**

RetroArch Simple is a version of
[RetroArch](https://github.com/libretro/RetroArch) for Android phones. It has
the same emulators underneath, with a guided setup, a cleaner menu and touch
controls you can arrange yourself.

Quick trailer below, **[watch the two-minute demo](#see-it-in-use)**, or [download the app](https://github.com/Ocelot08/retroarch-simple/releases/latest).

https://github.com/user-attachments/assets/0a1aa0b4-a124-46be-9b94-c8d4189b375e

> **Note:** this fork was made with [Claude Code](https://claude.com/claude-code),
> Anthropic's AI coding tool. Its changes to RetroArch were written by
> Claude Code at the repository owner's direction. It is not affiliated
> with or supported by the RetroArch/libretro project.

## What's special about it

### Get started quickly

Quick Setup opens the first time you start the app. It's five short steps:

1. **Your menu:** touchscreen or controller.
2. **Your games:** pick a folder, and your games are found and sorted by system.
3. **Your emulators:** it suggests one (a "core") for each system it found, and
   downloads any you don't have. If a system needs extra BIOS files, it tells
   you.
4. **Your box art:** download covers for your games, or keep it clean.
5. **Play:** your games are ready.

<table>
  <tr>
    <td align="center" width="20%"><img src="docs/simple-menu/quick-setup.png" width="150" alt="What kind of menu layout? Touchscreen or Controller"><br>Your menu</td>
    <td align="center" width="20%"><img src="docs/simple-menu/quick-setup-games.png" width="150" alt="Where are your games? Choose games folder"><br>Your games</td>
    <td align="center" width="20%"><img src="docs/simple-menu/quick-setup-cores.png" width="150" alt="Download your cores, a suggested core for each system found, with Download 5 cores and I'll do it later"><br>Your emulators</td>
    <td align="center" width="20%"><img src="docs/simple-menu/quick-setup-art.png" width="150" alt="Do you want box art? Gimme that art, or No, keep it clean"><br>Your box art</td>
    <td align="center" width="20%"><img src="docs/simple-menu/quick-setup-done.png" width="150" alt="You're all set, 10 games in 5 systems are ready to play"><br>Play</td>
  </tr>
</table>

You can run it again from **Help**. Games and BIOS files are not included.

### A new design

The menu was redesigned for phones, with large text and your games' box art.

- **Light and dark modes**, and a choice of highlight colors.
- **Gamepad Mode**, a layout made for using the menu with a controller.
- RetroArch's other menus are still included, if you prefer one of them.

<table>
  <tr>
    <td align="center" width="25%"><img src="docs/simple-menu/home.png" width="180" alt="Home, with the last game to continue, Games, Downloads, Settings and Help"><br>Home</td>
    <td align="center" width="25%"><img src="docs/simple-menu/light-home.png" width="180" alt="Home in light mode"><br>Light mode</td>
    <td align="center" width="25%"><img src="docs/simple-menu/games.png" width="180" alt="Games, with rows of recent and favorite games"><br>Games</td>
    <td align="center" width="25%"><img src="docs/simple-menu/gamepad-mode.png" width="180" alt="Home in Gamepad Mode, above the touch gamepad"><br>Gamepad Mode</td>
  </tr>
</table>

### Easy to understand, easy to find what you need

Menus use plain names and put what matters most up front, so you spend less time
in menus and more time playing.

Home has just four choices: **Games**, **Downloads**, **Settings** and **Help**,
plus **Continue** for your last game. Less-used options are under **More**, and
RetroArch's full settings are still there, under **All Settings**.

- **Cores** lists systems by name, with a suggested emulator for each, instead
  of one long list of emulators.
- **Systems** sorts your games by console, with covers and a count for each.
- **The menu in a game** starts with resuming, saving and loading.

<table>
  <tr>
    <td align="center" width="25%"><img src="docs/simple-menu/settings.png" width="180" alt="Settings, in short groups"><br>Settings</td>
    <td align="center" width="25%"><img src="docs/simple-menu/cores.png" width="180" alt="Cores, a list of systems with the suggested emulator beside each"><br>Cores</td>
    <td align="center" width="25%"><img src="docs/simple-menu/systems.png" width="180" alt="Systems, a card for each console with its covers and number of games"><br>Systems</td>
    <td align="center" width="25%"><img src="docs/simple-menu/game-menu.png" width="180" alt="The menu in a game, with Resume, Save State and Load State"><br>Menu in a game</td>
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
    <td align="center" width="25%"><img src="docs/simple-menu/in-game.png" width="180" alt="A Game Boy Advance game with its touch controls"><br>In a game</td>
    <td align="center" width="25%"><img src="docs/simple-menu/editor-size.png" width="180" alt="The face buttons selected, with Size and Shape sliders"><br>Size and shape</td>
    <td align="center" width="25%"><img src="docs/simple-menu/editor-controls.png" width="180" alt="The list of controls, each on or off"><br>Turn controls on or off</td>
  </tr>
</table>

See the [touch layout editor guide](docs/touch-layout/README.md) for everything
it can do.

## See it in use

A two-minute walkthrough on a real phone, from Quick Setup to playing a game
and moving the touch controls.


https://github.com/user-attachments/assets/69313337-d97d-4b96-b678-4c7df58fc681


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
