# The Simpsons: Hit & Run English Subtitles

![Krusty speaks in the Buzz Cola cutscene with English subtitles displayed by the mod.](docs/subtitles-in-action.png)

An unofficial accessibility mod for the 32-bit Windows PC edition of *The Simpsons: Hit & Run*. It adds English captions during gameplay and story movies. You need your own installed copy of the game with the original English audio.

## Download and install

1. Download `hit-and-run-subtitles-v0.1.0-preview.zip` from the repository's **Releases** tab, under **Assets**.
2. Close the game. Find the folder containing `Simpsons.exe`. If it already has a `d3d8.dll` or `Subtitles` folder, move those files to a backup before installing. This mod needs its own `d3d8.dll` and may conflict with other graphics wrappers or mods that use the same file.
3. Extract the ZIP and copy `d3d8.dll` and the entire `Subtitles` folder next to `Simpsons.exe`.
4. Launch the game. Captions start enabled. Press **F10** while the game has focus to toggle them. To disable them on every launch, set `Enabled=0` in `Subtitles/settings.ini`.

On Wine or Whisky, set the `d3d8` DLL override to **native, then builtin**. For a command-line Wine launch, set `WINEDLLOVERRIDES="d3d8=n,b"`. This DLL loads with the game and has no Lucas Launcher checkbox. Launcher compatibility still needs testing.

If the mod fails to start or captions are missing, check the folder layout and confirm that the game uses its original English audio. For a bug report, set `Diagnostic=1` in `Subtitles/settings.ini`, reproduce the issue, and include the relevant portion of `Subtitles/runtime.log` along with your game version, platform, and the scene or line affected.

## Coverage

- Includes captions for all 3,885 entries in the English dialogue archive used to build this release.
- Includes the seven story movies and selected character vocals in animations and sound effects.
- Gameplay caption page breaks use estimated timing within each recording. Some lines remain unclear and some supplemental speech still needs review.
- The mod identifies the English recordings by audio fingerprint. Dubbed, re-encoded, or replaced audio and alternate movie codecs may fail to match.

This preview has Wine integration coverage for rendering, DirectSound playback, and movie timing. A full seven-level playthrough and native Windows compatibility pass are still pending.

## Uninstall

Close the game, remove the mod's `d3d8.dll` and `Subtitles` folder, and restore your backups if you made any.

## Build from source

Install [LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw) and put its `bin` directory on your PATH. Set `SUBTITLE_CXX` to the path to its `i686-w64-mingw32-clang++` compiler if needed. From the repo root:

```sh
./tools/build.sh
python3 tools/package_release.py dist/hit-and-run-subtitles-v0.1.0-preview.zip
```

The ZIP uses the checked-in subtitle tables and audio fingerprints. This build needs no game files. The runtime needs no Python or network connection.

The Python tools and integration tests document the original data pipeline. Regenerating the caption data requires a local English game installation, the source transcript, and local transcription and review inputs. Those inputs and extracted game media are outside the release. [Verification notes](data/TEST-RESULTS.md)

## Credits

The English dialogue document supplied with the development project provided the main subtitle text. Cornholio309 and Mavis Walker's Proof of Concept Subtitles informed the project.

Game assets and dialogue belong to their respective rights holders. The ZIP contains the mod DLL, subtitle data, documentation, and third-party runtime notices.
