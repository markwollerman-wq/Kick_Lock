# Low Lock (WOLLER)

Makes the kick and bass work together. Put it on the bass track, feed it the kick, press **AUTO LOCK**. It listens for about four seconds, then sets the phase, the ducking and the bass level.

![Low Lock](screenshot.png)

## Set it up in Ableton

1. Put **Low Lock** on the **bass** track or bass group. Not on the kick, drum bus or master.
2. Click the small triangle in the device's title bar to unfold it. Under **Sidechain**, set **Audio From** to your kick track. If the kick track has effects on it, choose **Post FX**, so Low Lock hears the same kick you do.
3. Check that both the KICK and BASS meters move.
4. Loop a part where both play and press **AUTO LOCK**. Keep it playing until the ring fills. Slow tracks can take up to eight seconds.
5. Use **BYPASS** to compare. **UNDO AUTO** puts back what you had.

Nothing changes until you press AUTO LOCK or move a control.

## Controls

**PHASE**
- **Delay:** moves the bass earlier or later, up to 10 ms.
- **Rotate:** turns the phase without moving the timing or changing the tone.
- **FLIP:** reverses the polarity.

**DUCK**
- Drag the three dots, or use the knobs: **Amount**, **Length**, **Hold** (how long it stays down) and **Curve** (how it comes back).
- **Kick / Every beat:** follow the real kick, or duck on every beat of the project.
- **Lows only / Whole bass:** Lows only ducks below **Lows below** and leaves the rest of the bass alone.

**BASS**
- **Level**, and **MONO SUB**, which folds everything below 100 Hz to mono.

**AUTO buttons:** turn one off and AUTO LOCK leaves that panel as you set it.

**Bass type:** a hint for AUTO LOCK. Rolling and Offbeat keep the duck shorter, Sustain ducks less, and 808 only gets phase and level.

**In phase:** how much of the shared low end adds up. 100% is perfect, 50% is unrelated, 0% cancels. Kicks slide down in pitch, so 80 to 90% is about as good as it gets. The boxes show the last eight kicks, and "clear" means there was no bass under that kick.

## Good to know

- **Basses that change notes:** one phase setting can't suit every note. Low Lock says BEST FIT when that happens, and the duck does more of the work.
- **Latency:** about 63 ms at 48 kHz. Ableton compensates on playback, but turn the device off while you play the bass live.
- **Bass level:** AUTO LOCK aims for the bass about 4 dB under the kick in the low end, and moves it by 6 dB at most. Treat it as a starting point.

## Get the Mac plugin (GitHub build)

1. Create a new **private** GitHub repository, for example `LowLock`.
2. Click **uploading an existing file** and drag in everything *inside* this folder (`Source`, `Tools`, `CMakeLists.txt`, `README.md`, `screenshot.png`), not the folder itself. Commit.
3. The browser skips the hidden `.github` folder, so add the build script by hand: **Add file > Create new file**, named exactly `.github/workflows/build.yml`. Paste in the separate `build.yml` file and commit. The build starts now.
4. Open the **Actions** tab and wait for the green check (about 10 to 15 minutes). The Package step should say `Universal build OK`.
5. Download **LowLock-macOS**, unzip it, then double-click **LowLock-VST3-mac.zip**. If the download times out, the same zip is under **Code > Releases**.
6. If GitHub has no free Mac, click **Re-run failed jobs**. If it keeps failing, change `macos-latest` to `macos-15-intel` in build.yml. The result is still universal.

## Install on your Mac

1. Move **Low Lock.vst3** into `~/Library/Audio/Plug-Ins/VST3/`.
2. In Terminal:
   ```
   xattr -cr ~/Library/Audio/Plug-Ins/VST3/"Low Lock.vst3"
   lipo -archs ~/Library/Audio/Plug-Ins/VST3/"Low Lock.vst3/Contents/MacOS/Low Lock"
   ```
   The second line should print `x86_64 arm64`.
3. Quit Ableton (Cmd+Q) and reopen it. In **Settings > Plug-Ins**, hold **Option** and click **Rescan**. It appears under **Plug-Ins > WOLLER > Low Lock**.

If Ableton won't load it, check its log first:
```
grep -i "low lock" ~/Library/Preferences/Ableton/Live*/Log.txt | tail -30
```

## Test tool

```
cmake -B build -DCMAKE_BUILD_TYPE=Release -DLL_BUILD_TESTS=ON
cmake --build build --target LowLockTest
```
Run `LowLockTest out`. It checks the sound processing with a made-up kick and bass, then saves screenshots.

## Versions

- **v1.0.0:** first release.

## Licence note

Built with JUCE (AGPLv3 or JUCE's commercial licences). Fine for personal use; check JUCE's licence before selling it.
