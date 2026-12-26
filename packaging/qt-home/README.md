# Optional Qt Home window

The standalone window displays confirmed Klicky playback and output state and offers Pause, Resume, Mute and volume. The output picker lists devices and changes routing through the existing CLI when the engine advertises those capabilities. When the engine reports an unavailable output and supports retry, Home offers Retry output while keeping manual Pause independent. It uses the existing CLI for each request. Open the window after starting Klicky through its usual desktop or service controls.

Build with a C++17 compiler, CMake 3.21 or later and Qt 6.4 or later with Qt Quick, Qt Quick Controls 2, Qt Quick Dialogs, Qt Concurrent and Qt Multimedia:

```sh
cmake -S packaging/qt-home -B build/qt-home -DCMAKE_BUILD_TYPE=Release
cmake --build build/qt-home --config Release
```

Run the resulting `klicky-home` executable with `klicky` on PATH, or pass `--cli` with the absolute path to the installed CLI. Windows developer builds can use the Qt environment to load the matching Qt libraries and QML modules.

Pack previews use short clips from the published prototype, converted to PCM WAV for Qt SoundEffect. On Windows, previews use the engine-confirmed WASAPI endpoint and confirmed volume. Preview requires a confirmed endpoint and is unavailable on platforms where an exact device match is unverified. The preview does not start the engine or request keyboard access.

Windows uses Qt Quick software rendering by default to limit idle memory. An explicit Qt Quick renderer setting overrides this default.

## Import a local sound pack

Use a matching checkout build of the CLI with `paths --json` and
`validate-pack`. The window can import while the engine is stopped.

1. Select **Import a folder**, then **Choose folder**. Pick a private local
   copy containing `config.json` and `sound.ogg`. Keep its files and parent
   paths unchanged while checking and adding the pack.
2. Check the folder name and file count. **Close** or Escape discards the
   review. **Add pack** copies the reviewed files into a new folder in your
   user library. It leaves the source, current selection, Pause and settings
   alone. Use **Pack folder** to inspect the result.
3. Use `klicky list` to confirm discovery. Select the pack separately when
   ready. If a name is taken, rename your source copy and check it again.

The window checks a temporary copy with the platform's ordinary
[offline validator](../../docs/CLI.md#offline-pack-validation). Its acceptance
rules differ by platform. A pass does not test live playback. On confirmation,
the window compares all files with the review and validates the staged copy
again. A single directory rename installs the pack without replacing an
existing folder. Keep the library and its parent on the same filesystem.
Finish any bundled pack updates before importing. The window checks for
conflicts again after validation, but cannot lock external installers.
Home stops each validation after two minutes. A separate CLI check can
diagnose a slow pack, but cannot bypass that limit. If the CLI accepts the
pack and Home still times out, follow the
[manual installation guide](../../docs/SOUND_PACKS.md) instead.

This first importer accepts flat folders with up to 64 regular files. The
limits are 1 MiB for JSON, 32 MiB for audio and 4 MiB combined for other files
such as attribution and recording notes. Check all files, including hidden
ones, before choosing a folder. Links and subfolders are refused. For Store
installations with redirected data, follow the
[Windows pack guide](../../docs/SOUND_PACKS.md#windows-powershell).

To run the isolated import tests, configure with `-DKLICKY_HOME_TESTS=ON`
and Qt Test, build, then run `ctest --test-dir build/qt-home -C Release --output-on-failure`.

## Playback controls

The window refreshes state while visible. Playback controls become available after the engine confirms its state. A failed or timed-out write triggers a fresh read before another change can be sent. Closing the window ends its queries while leaving the existing engine running.

For the engine commands and status formats, see the [CLI reference](../../docs/CLI.md). For setup, see the [Windows guide](../../docs/WINDOWS.md) or [Linux installation guide](../../docs/INSTALLATION.md#linux-from-source).
