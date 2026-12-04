# OpenRider

OpenRider automatically raises or lowers a vocal toward a loudness target. It can
hold an absolute target or follow the level of a music sidechain. It rides gain
instead of compressing peaks, and it can save the ride as editable automation
in your DAW.

## Install

From the repository’s [Actions page](https://github.com/arWai-CW/OpenRider/actions/workflows/build.yml),
open a successful run and download the artifact for your OS (GitHub sign-in
required). Extract the download; on macOS, extract the inner ZIP too.

| Platform | Plug-in files | Install location |
| --- | --- | --- |
| Apple Silicon macOS | `OpenRider.vst3` | `~/Library/Audio/Plug-Ins/VST3/` |
| Apple Silicon macOS | `OpenRider.component` (AU) | `~/Library/Audio/Plug-Ins/Components/` |
| Windows x64 | `OpenRider.vst3` (copy the whole bundle) | `C:\Program Files\Common Files\VST3\` |

Rescan plug-ins or restart the DAW. Use **VST3** for native REAPER envelope
writing. The macOS builds are ad-hoc signed, not notarized. If macOS blocks an
Actions download, build from source locally instead.

## Start a ride

1. Put OpenRider on the vocal track and play a loud and a quiet passage.
2. In **Absolute** mode, set **Target** to where the vocal should sit.
   In **Follow backing**, route your music to the **Backing** input and set
   **Backing offset** to how many dB above or below the backing you want the
   vocal. If the input is silent or unrouted, the absolute target is used.
3. Start with a modest **Range** (e.g. 4–8 dB). **Attack** controls how quickly
   gain comes down; **Release** controls how quickly it comes up. Raise
   **Vocal gate** if the ride is reacting to low-level noise; below the gate,
   the rider holds its last gain. Check peaks and use **Output trim** if
   needed; this isn't a limiter.

The Vocal and Backing meters use a K-weighted 400 ms moving loudness window.
The blue trace shows the last six seconds of ride gain before output trim.

### REAPER

**Route the backing:** In the vocal track’s routing window, set its channel
count to at least four. Add a send from the music bus to the vocal track with
audio **1/2 → 3/4**. In OpenRider’s VST3 pin connector, map **Vocal** to **1/2**
and **Backing** to **3/4**, with output on **1/2**. Select **Follow backing** and
check that both meters move. Don’t send the vocal itself back to its sidechain.

**Capture editable plug-in automation:** Show and arm **Rider Gain** from the
track’s envelopes panel. Set the track to **Touch** and OpenRider’s **Plug-in
automation** to **Write**. Keep the plug-in window open and play the section in
real time. Then stop, set REAPER back to **Trim/Read** or **Read**, and set
OpenRider to **Read**. This records the plug-in parameter, not the track fader.

**Capture editable track automation instead:** On a normal track FX (not a take
FX or input monitoring effect), enable a blank **Trim Volume** track envelope
in REAPER. Leave the track in **Trim/Read** or **Read** and turn off repeat.
Select **Trim Volume** in OpenRider (the default keeps the fader free), or enable
and select **Volume** to write the main volume envelope instead. With transport
stopped, position the cursor and click **Arm envelope pass**, then play the
section without seeking. Stop to finish the pass; the thinned points remain
editable in REAPER. Existing nonblank envelopes and automation items are
rejected rather than overwritten. Use a fresh envelope or undo the pass
before recording another. If REAPER restricts your envelope’s gain range,
lower OpenRider’s **Range** to suit your project.

**Use track envelope** remains on after a native pass so OpenRider passes
audio at unity (including no output trim) and won’t apply the gain twice.
To return to live riding, mute or remove the recorded track envelope before
unchecking it. Native capture is for real-time timeline playback, not offline
rendering, and is available from the VST3 only.

### Studio One and other hosts

Insert the VST3 on the vocal channel, enable its sidechain, and send the music
bus to that sidechain. Select **Follow backing**. For automation, add a lane
for OpenRider’s **Rider Gain** and put that lane in **Touch** or **Write**;
play once with OpenRider in **Write**, then return both the DAW lane and the
plug-in to **Read**. Host-native REAPER envelope controls don’t appear here.

| Plug-in automation mode | Behavior |
| --- | --- |
| **Off** | Ride live without sending automation. |
| **Read** | Play the DAW’s Rider Gain parameter instead of riding live. |
| **Write** | Ride live and send Rider Gain changes while the transport plays. The DAW must be configured to record them. |

## Build

Requires CMake 3.22+, Git, and a C++17 toolchain. CMake fetches pinned versions
of JUCE 8 and the REAPER SDK.

```sh
# macOS with Xcode Command Line Tools and Ninja, from the repo root
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build build
```

If you prefer Xcode, configure with `cmake -S . -B build-xcode -G Xcode
-DCMAKE_OSX_ARCHITECTURES=arm64` and build with `cmake --build build-xcode
--config Release`. On Windows with Visual Studio C++ tools, use
`cmake -S . -B build -A x64` and `cmake --build build --config Release`.
Look in `<build>/OpenRider_artefacts/Release/` for the bundles. Set
`-DOPENRIDER_BUILD_STANDALONE=ON` to also build a standalone app.

Linux VST3 builds require JUCE’s usual ALSA, FreeType, Fontconfig, X11,
OpenGL and related development packages. The JUCE-free DSP tests need only
the compiler; no audio interface or DAW is required:

```sh
cmake -S . -B build-core -DOPENRIDER_BUILD_PLUGIN=OFF
cmake --build build-core
ctest --test-dir build-core --output-on-failure
```

## License

OpenRider source is GPLv3 (see [LICENSE](LICENSE)). Plug-in binaries combine it
with JUCE under [AGPLv3](LICENSE-JUCE) as allowed by GPLv3 section 13.
Artifacts include the matching OpenRider source. CMake fetches the exact
dependency sources: [JUCE 8.0.12](https://github.com/juce-framework/JUCE/tree/29396c22c93392d6738e021b83196283d6e4d850)
and the [Cockos REAPER SDK](https://github.com/justinfrankel/reaper-sdk/tree/61cc0d4ada1e4d8438186ed8ba5e5f9d72b148b9).
