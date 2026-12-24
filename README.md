# Capicola for disting NT

Capicola is a stereo time-stretching and pitch-shifting effect for the
[Expert Sleepers disting NT](https://www.expert-sleepers.co.uk/distingNT.html).
It can process live audio or play a sample from the NT's SD card through the
same Capicola engine.

This is an independently maintained disting NT wrapper around
[Capicola by Heavylight Industries](https://github.com/heavylight-industries/capicola),
not an official Heavylight Industries release.

- **Release in this source:** v1.3.0
- **Supported baseline:** disting NT firmware 1.16.0, plug-in API v13
- **Plug-in GUID:** `ThCa`

Developers and reviewers can find the build, architecture, provenance, and
release information in the shorter [technical reference](docs/TECHNICAL.md)
and [release notes](docs/RELEASE_NOTES.md).

## Install

### With nt_helper

1. Download [`capicola.o`](https://github.com/thorinside/capicola-nt/releases/latest/download/capicola.o).
2. Connect the disting NT to your computer and open `nt_helper`.
3. Open **Plugin Manager** and choose **Install from File**.
4. Select the downloaded `capicola.o`. `nt_helper` uploads it to
   `/programs/plug-ins/` and asks the NT to rescan its plug-ins.
5. On the disting NT, add an algorithm and select **Capicola** from the effect
   plug-ins.

If Capicola does not appear in the NT algorithm list after installation, rescan
or restart the NT and confirm that the module is running the supported firmware
baseline.

### Manual installation

1. Download `capicola.o` from the
   [latest release](https://github.com/thorinside/capicola-nt/releases/latest).
2. Copy it to `/programs/plug-ins/` on the disting NT SD card.
3. Rescan plug-ins or restart the disting NT.
4. Add a **Capicola** algorithm to a preset.

The adjacent `capicola-nt-source.tar.gz` release asset is the corresponding
source archive; it is not the installable plug-in.

## Start with live audio

The factory routing is ready for a basic stereo patch:

| Parameter | Default | Meaning |
| --- | --- | --- |
| Left input | Input 1 | Left live source |
| Right input | Input 2 | Right live source |
| Left output | Bus 13 / output 1 | Processed left output |
| Right output | Bus 14 / output 2 | Processed right output |
| Output modes | Add | Add Capicola to anything already on those buses |
| Source | Live | Process the selected input buses |
| Input Gain | 0 dB | Attenuate the active source before processing |

1. Patch a stereo source to inputs 1 and 2. For mono, set **Right input** to
   `None`; the left input will feed both processing channels.
2. Listen to outputs 1 and 2.
3. Begin with **Input Gain** at 0 dB, **Pitch** at +50%, **Stretch** at +100%,
   **Feedback** at 0%, and **Mix** at 100% for forward unity.
4. If these output buses are dedicated to Capicola, change both output modes to
   **Replace**. Leave them on **Add** only when you intentionally want to mix
   Capicola with other algorithms on the same buses.

Live and Sample are replacement source modes. They are never mixed together
inside Capicola. Switching source clears the engine's old history and blends
from the last audible output voltage into the new output over 10 ms to soften
the switch.

## Use the performance screen

Capicola keeps its normal controls on one screen. The three pots have a MAIN
bank and an ALT bank:

| Hardware control | MAIN | ALT |
| --- | --- | --- |
| Left pot | Stretch | Pitch |
| Centre pot | Threshold | Grain Size |
| Right pot | Feedback | Quality |
| Press any pot | Switch the whole pot bank between MAIN and ALT | Switch back |
| Left encoder | Select Live or Sample | — |
| Press left encoder | In Sample mode, open the folder/sample selector | — |
| Right encoder | Mix | — |
| Press right encoder | Trigger Slice | — |

The three visible control names show which pot bank is active. The bottom line
shows only the current Mix. After switching banks, each pot must reach or pass
its displayed value before changing it. This pickup behavior prevents a small
movement from jumping the newly selected control. Pressing Slice before the
engine has received its first audio block is ignored.

The title line always keeps the plug-in identity visible:

- **CAPICOLA LIVE** — the selected input buses are being processed.
- **CAPICOLA _name_** — that sample is streaming and looping. The display
  removes repeated trailing audio file extensions and shortens names longer
  than 32 characters with a middle ellipsis.
- **CAPICOLA WAIT** — Sample mode is selected, but no stream is available.

## Select and play a sample

Capicola uses the sample catalogue provided by the disting NT. It does not scan
arbitrary paths itself.

1. Put the sample in a folder that appears in the NT sample catalogue.
2. Turn the left encoder until the source changes to **Sample**. Capicola
   immediately opens the currently selected valid folder/sample as a stream.
3. To choose something else, press the left encoder. On **SELECT FOLDER**,
   turn to choose a folder and press to continue.
4. On **SELECT SAMPLE**, turn to choose a sample and press **LOAD** to start it.
5. The performance screen returns immediately. Its title keeps **CAPICOLA**
   followed by the compact name of the sample that is currently audible. During
   a replacement it keeps the old name until the silent handoff, then changes to
   the new name. **CAPICOLA WAIT** means that no sample stream is available.

Samples loop forward from the beginning. In Sample mode, changing Folder opens
the current valid Sample in that folder; if the old Sample number is outside the
new folder's range, the NT value is moved into range before opening. Changing
Folder or refreshing the SD catalogue while Live is selected leaves the live
audio and its processing history intact. To reload
and restart the same file, reopen the selector and press **LOAD**. Mono samples
feed both channels; stereo samples keep their left/right order. Capicola streams
the full file instead of copying it into a large memory buffer. Use a
loop-prepared file when the wrap point needs to be seamless; Capicola does not
edit loop points or add a boundary crossfade. The NT renderer is authoritative
for the opened stream: Capicola does not restart merely because the catalogue's
reported frame count has been reached while valid stream frames are still
arriving. This prevents a longer physical variant from being cut into a short
loop. If a stream has already played but then supplies no further frames for
100 ms, Capicola retries it from the beginning. Any returned frames reset this
wait; initial loading waits for its first frames without repeatedly restarting.

The NT streaming API does not distinguish end-of-file from an underrun. A
physical variant shorter than its catalogue entry can therefore have a 100 ms
gap before looping, and an underrun lasting 100 ms can restart playback.
Seamless looping is not guaranteed, even with a prepared file.

When a different sample is opened, Capicola keeps the old stream audible until
the new stream has actually returned its first frames. It then fades the old
stream down over 50 ms, switches to the buffered first frame of the new stream
at the silent midpoint, and fades the new stream up over 50 ms. The switch can
happen inside an audio block, so there is no extra silent block and the new
stream cannot arrive early as a click. The processing engine remains warm. This
fixed click-safety transition is separate from the **Fade** processing control.
Selecting the currently audible sample again cancels a pending replacement.

The Source, Folder, and Sample selections are ordinary NT preset parameters.
Keep the SD sample catalogue stable when a preset depends on a sample. If the
saved catalogue indices are invalid or the selected file is unreadable,
Capicola remains in Sample mode and outputs silence—it does not switch to Live.
The SD card must remain available during playback. A temporary stream underrun
drops or fades the affected audio block rather than crashing. After inserting
or remounting the card, reopen the sample selector and press **LOAD** if the
stream does not resume. The audio callback performs no catalogue scans or
parameter-definition changes; its only SD operation is the NT's bounded stream
renderer and at most one reopen per audio block for looping or stalled-stream
recovery.

The SD-file player streams forward. Capicola can reverse the captured DSP
history with the bipolar controls; it adds no file scrubbing, regions, chopping,
polyphony, recording, or live/sample mixing.

## Controls

The hardware screen presents the six primary controls above. The remaining
continuous controls are on the NT **Performance** parameter page.

| Control | Range/action | Default | What it does |
| --- | ---: | ---: | --- |
| Input Gain | -60–0 dB | 0 dB | Attenuates Live or Sample before the engine; it also affects the dry path |
| Pitch | -100–100% | +50% / 1.00× | Sets a signed pitch-head rate from -2× to +2× |
| Stretch | -100–100% | 0% / Freeze | Sets a signed stretch-grid rate from -1× to +1× |
| Threshold | 0–100% | 22% | Sets the automatic transient threshold; 100% disables automatic triggers |
| Grain Size | 32–4096 | 128 | Sets the analysis grain length in keyframes |
| Quality | 0–100% | 100% | Moves from coarse to fine analysis |
| Pristine | 0–100% | 0% | Blends from the analysed sound to the recorded audio itself |
| Feedback | 0–150% | 0% | Feeds processed audio back into the engine |
| Envelope Smoothing | 0–100% | 42.59% | Moves from slower/smoother to faster envelope tracking |
| Fade | 0–100% | 21.53% | Maps from a short 10 ms fade to a long 250 ms fade |
| Drive | 0–100% | 14.29% | Maps to 0.5–4.0 keyframe drive |
| Drive Character | 0–100% | 100% | 0% Quake, 50% Clean, 100% Sinc |
| Mix | 0–100% | 100% | Dry to wet |
| Stereo Mode | Linked, Locked, Mid/Side, Mono | Linked | Sets how left and right are sliced and processed |
| Feedback Tone | 0–100% | 37.69% | Moves the feedback band-pass centre from low to high |
| Comb Size | 0–100% | 0% / off | Adds a tuned echo inside the feedback loop and sets its length |
| Comb Spread | 0–100% | 0% | Spreads that echo into a cloud of repeats |
| Slice | Right encoder press | — | Forces a manual splice |

Pitch and Stretch use their original positions on the **Performance** page
and ordinary NT parameter mapping. Fresh **Pitch** defaults to **+50% / 1.00×**;
**Stretch** still defaults to **0% / Freeze**. Pitch at 0% holds the pitch head.
Negative values reverse the captured history; positive values move it forward.
For forward unity in both controls, set **Stretch to +100%**. The performance
and host Pitch displays show the signed rate to the nearest 0.01× (ties away
from zero); only exact zero reads `HOLD`. Small nonzero rates can read `+0.00x`
or `-0.00x` without stopping. Stretch shows its time factor or `FREEZE`; Freeze
holds the grid while grains continue. Set Threshold to 100% to prevent automatic transient
catches while exploring slow or reverse history.

Unversioned presets use a one-time linear range conversion: old Pitch
-12…+12 semitones becomes -100…+100%, and old Stretch 0…100% becomes -100…+100%.
For example, old Pitch 0 becomes 0% / Hold; old Stretch 0, 50 and 100 become
-100%, 0% / Freeze and +100%. Converted presets use the new sound and CV
response and save an internal format version. All 26 original parameters keep
their saved positions. The two controls appended in v0.6.0 are removed;
v0.6.0 preset compatibility is outside this update's scope.

At the default Drive and Drive Character, Feedback starts to sustain itself at
about 100%, or slightly above it with Pristine up. Other Drive, Character, Feedback Tone and comb settings move that point.
Feedback above 100% can grow rapidly and become loud. Reduce Feedback and your
monitoring level before experimenting in that range.

### Pristine

Capicola normally rebuilds the sound from the points its analysis keeps, shaped
by **Drive** and **Drive Character**. **Pristine** blends towards a 16-bit
recording of the input instead: at 100% you hear only that recording, still
moved by Pitch, Stretch, Grain Size and Slice. Quality still sets how closely
the sound is analysed, which also decides where grains splice. Drive and Drive
Character have no effect on the recorded part.

- Capicola always keeps the last 30 seconds of its input (at 48 kHz), even at
  0%, so you can raise Pristine during a Freeze. This is not a limit on sample
  length.
- Audio older than that fades to the normal analysed sound over 20 ms.
- Looping or changing samples keeps the recording. Switching between Live and
  Sample clears it, and so does switching Stereo Mode between Linked or Locked
  and Mid/Side or Mono.
- The recording clips above full scale, which is 5 V in Live mode. Lower
  **Input Gain** if a hot signal sounds clipped at high Pristine settings.
- Changes glide over up to 20 ms, so Pristine can be modulated.

Each instance uses about 6.3 MB of the NT's DRAM, most of it for this recording.

### Stereo Mode

- **Linked:** each side slices on its own hits, and both slice together on a
  shared hit.
- **Locked:** a hit on either side slices both.
- **Mid/Side:** the centre and the stereo difference are processed separately,
  then turned back into left and right. Slices are locked.
- **Mono:** left and right are summed, and both outputs carry the same wet
  signal. The dry signal set by Mix stays stereo.

Switching between Linked or Locked and Mid/Side or Mono restarts the wet signal:
it fades out in 2 ms, stays silent for one **Fade** length and then fades back
in. The audio held until then is dropped, including a frozen sound. Other
changes keep it.

### Comb Size and Comb Spread

The comb only works while Feedback is above 0%. At 0% **Comb Size** the feedback
sounds as it does without a comb. Just above 0% the echo is about one cycle of
the incoming sound long, which rings at its pitch. Turning it up lengthens the
echo towards the grain length set by **Grain Size**. The length follows the
material, and lengths over about 170 ms are halved until they fit.

**Comb Spread** has no effect while Comb Size is 0%. At 0% all eight echoes land
together as one clean repeat. Turning it up moves them to uneven times.

Presets saved before Pristine, Stereo Mode and the comb existed load with
Pristine at 0%, Linked stereo and the comb off. The exception is a preset saved with v0.6.0, whose removed controls
used the same slots: check Stereo Mode and Comb Size after loading one.

### Level and startup

Drive and Drive Character are level matched: they change the distortion much more
than the loudness. After a source change the wet signal is silent for one
**Fade** length, then fades in over another.

At 0 dB Input Gain and 0% Mix, Capicola is level-transparent: the output is the
same voltage as the selected input. Lower Input Gain when the wet engine sounds
overdriven. Input Gain changes are smoothed to avoid zippering, while a restored
preset starts directly at its saved value. Add mode can still make the final
shared bus louder by summing Capicola with signal already on that bus; use
Replace when the output bus is dedicated to Capicola.

### Hear a longer stretch

Stretch already reaches its maximum at **FREEZE**. Capicola also follows
transients: each accepted transient catches the read head up toward the current
audio, which preserves rhythm but can make a slow stretch sound much shorter.

For an obvious sustained stretch, set Mix to 100%, move Stretch from +100%
towards 0%, set Threshold to 100% to disable automatic transient catches, and
try a larger Grain Size. At +50% the screen shows about **5.7×**; at center it
shows **FREEZE**. Below center the captured history runs in reverse. Grain Size
changes the distance between adaptive splices. Press the right encoder only
when you intentionally want a manual Slice to catch up.

In the default **Linked** Stereo Mode, channels follow their own transients. When
a hit slices one channel and the other is close to a hit of its own within
250 ms, both realign to it. They also realign when one slices while they are more
than one second apart, or when they stay more than 50 ms apart for two seconds.

## CV modulation and analysis outputs

There are no dedicated Pitch CV, Stretch CV, or other processing-control input
parameters. To modulate a continuous control, select it in the disting NT
parameter-mapping interface and assign a CV source. Mapped values work in both
Live and Sample modes.

The **Routing** page also provides four optional analysis outputs. All are
`None` by default:

| Output selector | Signal |
| --- | --- |
| Input Transient output | 10 ms, 5 V pulse for an accepted automatic or manual Slice |
| Output Transient output | 10 ms, 5 V pulse for a kept post-mix transient |
| Input Envelope output | 0–5 V envelope |
| Output Envelope output | 0–5 V envelope |

Assign each signal to an unused bus, or select `None` to disconnect it. Analysis
outputs replace their selected bus, so do not assign two analysis signals—or an
analysis signal and an audio output—to the same bus.

Transient pulses do not extend when another event arrives while they are high.
Upstream v1.3 keeps natural detector events at least 23 ms apart; Fade can
further limit automatic slices. Startup, direction changes and stereo catch-up
do not create extra Input Transient pulses.

## Troubleshooting

- **Capicola is not in the algorithm list:** confirm `capicola.o` is in
  `/programs/plug-ins/`, then rescan plug-ins or restart the NT.
- **No sound in Live mode:** check Left/Right input and output routing, set Mix
  to 100%, Pitch to +50%, Stretch to +100%, Feedback to 0%, and use Replace on
  dedicated outputs.
- **A mono patch is only on the left:** set Right input to `None` to normalize
  Left input to both channels.
- **The display says CAPICOLA WAIT:** make sure the SD card is mounted and the
  selected folder/sample still exists, then reopen the selector and press LOAD.
- **The level keeps increasing:** set Feedback below 100%, preferably to 0%
  while diagnosing the patch.
- **The sound is clipped or harsh:** set Mix to 0% and Input Gain to 0 dB to
  confirm dry unity, then lower Input Gain before raising Mix again. Also use
  Replace on a dedicated output bus so another signal is not being summed.
- **CV is not changing a control:** use the NT parameter-mapping interface;
  Capicola does not expose dedicated modulation input parameters.

When reporting a problem, include the Capicola release, disting NT firmware
version, Source mode, routing, sample details if applicable, and a minimal
preset or reproduction sequence.

## License and attribution

Capicola for disting NT and the incorporated Capicola DSP are free software
under the [GNU Affero General Public License, version 3](LICENSE). There is no
warranty. See [NOTICE](NOTICE), [third-party notices](THIRD_PARTY_NOTICES.md),
the completed [license audit](docs/LICENSE_AUDIT.md), the
[corresponding-source instructions](docs/SOURCE_OFFER.md), and the
[technical reference](docs/TECHNICAL.md) for attribution, corresponding source,
and pinned dependency details.
