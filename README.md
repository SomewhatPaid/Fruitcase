# Fruitcase

<img src="docs/images/icon.png" alt="Fruitcase icon: a suitcase with a fruit on it" width="120">

[![CI](https://github.com/SomewhatPaid/Fruitcase/actions/workflows/ci.yml/badge.svg)](https://github.com/SomewhatPaid/Fruitcase/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/SomewhatPaid/Fruitcase?include_prereleases)](https://github.com/SomewhatPaid/Fruitcase/releases)
[![License: AGPL-3.0](https://img.shields.io/badge/license-AGPL--3.0-blue)](LICENSE)

Use the FL Studio plugins installed on your computer (Sytrus, Harmor, FLEX, the Fruity effects, …) in any
DAW, as VST3 or CLAP plugins.

**On a Mac?** Fruitcase is Windows only for now. Try [FL Plugin Wrapper for Mac](https://github.com/sickbreakdowns/FL-Plugin-Wrapper-for-Mac) by sickbreakdowns, which
runs FL Studio's plugins as Audio Units. It's an independent project, I'm not
involved in it and can't take responsibility for it, so please send questions and bug reports to its own GitHub page.

![Harmor and Gross Beat running in Ableton Live 12 through Fruitcase](docs/images/ableton.png)

* **Fruitcase Instrument** hosts an FL generator.
* **Fruitcase Effect** hosts an FL effect.

Fruitcase uses your own FL Studio installation. It ships no Image-Line files and never
patches or fakes a plugin's licence checks. It isn't a way to get FL plugins without buying them.

## Requirements
* Windows 10 or 11, 64-bit
* FL Studio, installed on the same computer. Tested with FL Studio 2026; older versions (20 and up) may work
* A DAW that loads VST3 or CLAP plugins

**Pro Tools** isn't supported: it only loads AAX plugins, and Fruitcase has no AAX version yet. An AAX plugin that hosts
VST3 plugins, such as Blue Cat's PatchWork, may work as a bridge, but this hasn't been tested.

## Install
1. Download `Fruitcase-Setup-<version>.exe` from [Releases](https://github.com/SomewhatPaid/Fruitcase/releases).
2. Close your DAW.
3. Run the installer. It isn't code-signed, so SmartScreen may warn you: click **More info**, then **Run anyway**.
4. Open your DAW, rescan plugins, and add **Fruitcase Instrument** or **Fruitcase Effect** to a track.

The plugins go to `C:\Program Files\Common Files\VST3` and `...\CLAP`. To remove them, uninstall
Fruitcase from Windows Settings → Apps.

## Updates
From v0.1.1 on, Fruitcase tells you when there's a new version: an **Update** button appears in its window. It downloads
the installer and checks that the file is intact; then save your project and start the installer from the same button.
Versions before v0.1.1 have to be updated by hand from [Releases](https://github.com/SomewhatPaid/Fruitcase/releases).

To look for updates, Fruitcase asks GitHub for its list of releases when you open its window, at most once a day.
It sends nothing about you or your projects, but GitHub sees your IP address, as with any website. You can switch this
off in the **...** menu.

## Usage
* Pick an FL plugin from the list at the top. Its own editor opens below.
* Browse FL's presets with the preset menu or the arrows. **Save** writes a preset to FL's user preset
  folder, so FL Studio sees it too.
* Move a knob in the FL plugin's window and it appears as an automatable parameter in your DAW (up to 128 per
  plugin, in the order you first touch them). In Ableton, switch on **Configure** in the device panel first, then move
  the knob, to add it to the panel.
* **UI scale** in the **...** menu makes the FL plugins' windows larger, up to 200%. It changes when you restart your DAW.
  A few older plugins, such as GMS and Toxic Biohazard, keep their size.
* If Fruitcase doesn't find your FL Studio, for example on a second drive, choose its folder (the one with `FL64.exe`) under
  **FL Studio folder** in the **...** menu.
* Fruitcase Instrument: the **...** menu sets the pitch bend range (2 semitones unless you change it).
* The mod wheel can move a knob of your choice in an FL instrument: move the knob, then pick it under **Mod wheel** in the **...** menu.
* Fruity Granulizer, Fruity Slicer, Wave Traveller and 3x Osc (its custom shape) play your own samples: drop a WAV, AIFF, FLAC, OGG
  or MP3 file on the window. The audio is saved in your DAW project; of files above 64 MB, only the path is.
* Fruitcase Effect has a sidechain input: pick the source in your DAW first, then set the FL plugin's own sidechain field
  to 1. Pressure also needs its Detector menu set to "Sidechain".
* Fruitcase Effect has three extra stereo outputs. Output 1, 2 or 3 in the FL plugin is "Output 2", "Output 3" or
  "Output 4" in the DAW.
* Everything is saved with your DAW project. If the FL plugin is missing when a project opens, Fruitcase
  shows a message and keeps the settings unchanged.

## Status (2027-01-01)
Beta: the current version is v0.1.8. Tested in Ableton Live 12. DAW knobs and automation move FL parameters correctly, and undo (Ctrl+Z) of FL
knob moves works. Sustain pedal support is new and not tested in a DAW yet. 138 of FL Studio 2026's 141 plugins load.

v0.1.0 played FL instruments five octaves too high, so please update. If you moved your notes down to make up for it,
move them back up afterwards. See the [changelog](CHANGELOG.md) for what changed.

Known limitations:
* An FL plugin that crashes can take the DAW down with it. Save often. If only the plugin crashes, Fruitcase's window has a
  Reload button that starts it again with its settings.
* Wasp and Wasp XT can't work: they have no 64-bit version.
* Many FL plugins (Sytrus, Harmor, Gross Beat, …) can show as demo **even if you own them**. They ask the program they run in
  whether you have a licence. Fruitcase has no way to check that, and it doesn't fake the answer: that would unlock the
  plugins for people who never bought them. It says nothing about your licence, and FL Studio itself isn't affected.
* The demo versions of some FL plugins (Sakura, Sawer, PoiZone, GMS, Morphine, Toxic Biohazard) don't take back a saved
  sound: when you reopen the project, they start with their default sound. That's a limit of the plugin's demo.
* MIDI controllers other than the mod wheel only reach FL plugins that read MIDI themselves (Fruity LSD, Pitcher).
  For the others, map the controller to a Fruitcase parameter in your DAW, like "Link to controller" in FL.
* Harmor and Harmless don't play notes on MIDI channel 16: as with note colour 16 in FL Studio, those notes set the filter
  cutoff instead. Channels 14 and 15 (in Harmor also 12 and 13) have special functions too. Use channel 1 for normal notes.
* Undo (Ctrl+Z) in Ableton: several moves of the same FL knob in a row are undone together as one step.
* macOS isn't supported yet. [FL Plugin Wrapper for Mac](https://github.com/sickbreakdowns/FL-Plugin-Wrapper-for-Mac) is a separate project for it.

See the [roadmap](docs/ROADMAP.md) for what's next, and [Issues](https://github.com/SomewhatPaid/Fruitcase/issues)
to report a problem.

## Building
See [CONTRIBUTING.md](CONTRIBUTING.md). In short, with Visual Studio 2022 Build Tools, CMake and Ninja installed:

```
tools\build.cmd
```

## Documentation
* [Architecture](docs/ARCHITECTURE.md): layers, parameters, saved state format
* [FL plugin interface](docs/SDK.md): how FL plugins are hosted, and the undocumented behaviour they need
* [Roadmap](docs/ROADMAP.md)
* [Changelog](CHANGELOG.md)

## Credits
Thank you to everyone who contributes to Fruitcase:
* [davidcito303](https://github.com/davidcito303): the piano inside FL plugins' windows, Transistor Bass, fewer gaps in the
  sound while editing a plugin, and 128 automation slots

Want to help? See [CONTRIBUTING.md](CONTRIBUTING.md).

## Support
Fruitcase is free and will stay free. If you'd like to say thanks, you can [leave a tip on Ko-fi](https://ko-fi.com/somewhatpaid).
It's completely optional and doesn't unlock anything. Bug reports and testing help just as much.

## License
[AGPL-3.0](LICENSE).

Fruitcase is not affiliated with or endorsed by Image-Line. FL Studio is a trademark of Image-Line.
