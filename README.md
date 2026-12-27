# spiffyTuner

A strobe-style guitar and bass tuner built on the Cycfi libraries:
[Q](https://github.com/cycfi/Q) for pitch detection and audio input,
[Elements](https://github.com/cycfi/elements) for the window.

<img src="docs/in_tune.png" width="720" alt="The tuner with a guitar's A string in tune: a large green A2, 110.02 Hz, +0.3 cents, over a strobe and a cent scale">

- Reads from B0 on a 5-string bass (about 31 Hz) to the 24th fret of a guitar
- A4 reference from 380 to 480 Hz, in steps of 0.1 Hz, with common presets
- Quarter tones, or any equal division of the octave (EDO) from 5 to 72
- Chromatic, or a fixed tuning: guitar (standard, drop D, Eb, D, DADGAD,
  open G, 7-string) and bass (4, 5 and 6 strings, drop D)
- Any input of the audio interface, or automatically the one being played
- Settings are remembered, in `~/.config/spiffyTuner/settings`, or
  `%APPDATA%\spiffyTuner\settings` on Windows

## Build and run

The Cycfi libraries are downloaded, at fixed versions, the first time, which
takes a few minutes.

### Linux

Needs CMake 3.21, a C++20 compiler, and the development files for GTK 3,
Cairo, fontconfig, freetype, libwebp and JACK (PipeWire's will do).

    cmake -S . -B build
    cmake --build build -j8
    ./build/app/spiffyTuner

### Windows

Needs Git, CMake 3.21, and Visual Studio 2022 with its C++ tools, version
17.14 or later: older compilers get Elements' Direct2D drawing wrong.

    cmake -S . -B build
    cmake --build build --config Release -j8
    build\app\Release\spiffyTuner.exe

The program is `spiffyTuner.exe` and the `resources` folder beside it. Copy the
two together to wherever they should live; there is nothing to install.

    powershell -ExecutionPolicy Bypass -File packaging\windows\make-zip.ps1

builds it and leaves a zip of the two, ready to pass on, in `build-windows`.

It starts on the input chosen in Windows' sound settings. The Input menu has
the others, as Windows divides them: often one entry for each pair of an
interface's inputs. If some are missing, look for them in the interface's own
control panel. ASIO is not used.

### macOS

Runs on macOS 11 or later, on Intel and Apple silicon. Building needs Apple's
command line tools (`xcode-select --install`) and CMake 3.21.

    packaging/macos/make-dmg.sh

leaves `spiffyTuner.app`, for both kinds of Mac, and a disk image of it in
`build-macos`. The app needs nothing installed beside it: open the disk image
and drag it to Applications. For this Mac alone:

    cmake -S . -B build
    cmake --build build -j8
    open build/app/spiffyTuner.app

The first time, macOS asks whether spiffyTuner may use the microphone, by which
it means any input. If that was refused, allow it in System Settings, under
Privacy & Security, Microphone.

Unless it was signed with an Apple developer certificate, a downloaded copy is
stopped the first time it is opened. System Settings, Privacy & Security, then
has an Open Anyway button.

### Checking an input

`spiffyTuner --listen 10` prints readings in the terminal for ten seconds
instead of opening a window. It is the quickest way to check an input. On
Windows the prompt comes back at once and the readings follow it. In a Command
Prompt, `start /wait spiffyTuner --listen 10` holds it until they are done. On
a Mac the program is `spiffyTuner.app/Contents/MacOS/spiffyTuner`.

On a Scarlett, plug into input 1 or 2, switch that input to INST, and turn the
gain up until the bar at the bottom moves well past the middle.

## Reading it

The strobe turns by the difference between the string and its target: right
when sharp, left when flat, still when in tune. The upper rings turn two and
four times as fast, so they show the last fraction of a cent. The display goes
green within 1 cent.

## Quarter tones and other EDOs

<img src="docs/quarter_tone.png" width="720" alt="The tuner in quarter tones: A half sharp 3, 226.60 Hz, 1.2 cents sharp, with the cent scale 25 cents either way">

The Scale menu has the common ones, 24-EDO being quarter tones; the buttons
beside it reach the rest one at a time. A4 is always a note of the scale, at
the reference pitch, and the cent scale narrows to about half a step: 25 cents
either way for quarter tones.

Notes get their names from the scale's own best fifth, so C# and Db are
different notes in 17, 19 or 31. Where a step is half a sharp it is drawn with
a half sharp or half flat sign. Any other step without a plain name is counted
from its neighbour, one arrow before the letter for each step up or down. The
line under the target frequency gives the step's number, counted from A.

A fixed tuning follows the scale too: its strings are the scale's notes of
those names. In 19-EDO a guitar's low E is 82.16 Hz, not 82.41. In 12 and 24
they are where they always were.

## How it measures

Q's BACF detector finds the note quickly, but it follows the whole waveform. A
real string's overtones are slightly sharp of exact multiples, so BACF alone
reads sharp and moves as they fade. `src/tuner_engine.cpp` therefore uses it
only as a starting point:

1. Measure up to eight partials by how far the phase of each advances across a
   window of 0.2 to 0.5 s.
2. Fit the stiff-string law `f_k = k f0 sqrt(1 + B k^2)` through them.
3. Report the first partial. The partials present also show when BACF has
   settled an octave (or more) too low or too high, which is corrected.

With two strings ringing at once it reads one of them, and keeps its last reading
while it cannot tell which. Of 3,360 synthetic pairs, 12 showed a note that
neither string was playing at some moment.

Errors on synthetic strings of known pitch, from `ctest`. Worst is the largest
single reading over six takes of each of 13 strings:

| Signal | Q's BACF alone, rms | spiffyTuner, worst |
|---|---|---|
| Clean, 60 dB signal to noise | 0.8 to 5.8 cents, plus octave errors | 0.03 cents |
| Peaks at -40 dBFS, 50 dB signal to noise | 0.9 to 5.8 cents, plus octave errors | 0.02 cents |
| 40 dB signal to noise, and mains hum 40 dB down | 1 to 6 cents, plus octave errors | 0.15 cents; 1.4 on B0 |

In practice the limits are the string, whose pitch falls by several cents after
a hard pluck, and the interface's clock. A clock error of 50 parts per million,
for example, is 0.09 cents.

## Tests

    ctest --test-dir build -j4                # on Windows add -C Release

The window can be drawn to PNG files without a display:

    cmake -S . -B build-headless -DELEMENTS_HOST_UI_LIBRARY=headless
    cmake --build build-headless -j8
    ctest --test-dir build-headless -j4      # pictures land in build-headless/app

On Windows add `--config Release` and `-C Release` here as well.

The pictures on this page are made that way.

## Layout

| Path | What |
|---|---|
| `src/tuner_engine.*` | Pitch measurement; no audio I/O or UI |
| `src/notes.hpp` | Scales, note names, reference pitch, tunings |
| `app/audio_input.*` | Capture through q_io, analysis thread |
| `app/tuner_display.*`, `app/tuner_panel.*` | The Elements UI |
| `app/microphone.*` | macOS's permission to record |
| `cmake/deps.cmake` | Pinned versions of Q, Elements and RtAudio |
| `packaging/macos/` | The Mac app's properties and icon, and its disk image |

## Licence

MIT, see `LICENSE`. Q and Elements (MIT) and RtAudio (a similar licence of its
own) are downloaded by the build and are not part of this repository.
