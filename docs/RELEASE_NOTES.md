# Capicola for disting NT release notes

## v1.3.0

This release adopts the upstream Capicola DSP version number, jumping from
v0.6.1 to v1.3.0.

Updates the portable Capicola DSP to upstream **v1.3.0**, commit
`551a511c2e9a32a93a7d77d6d05b1e816f3e7f61`, and adds four controls. All 26
existing parameters keep their slots, ranges, defaults and preset meanings, and
format 1, format 2 and untagged presets load as before. Presets saved here still
use format 2.

New controls on the **Performance** page, all without effect by default:

- **Stereo Mode** (slot 26): Linked, Locked, Mid/Side or Mono.
- **Comb Size** (slot 27): a tuned echo inside the feedback loop; 0% is off.
- **Comb Spread** (slot 28): spreads that echo into a cloud of repeats.
- **Pristine** (slot 29, beside Quality): blends towards a 16-bit recording of
  the last 30 seconds of input, unaffected by Drive. Older audio plays as before.

Older presets load with their neutral defaults, except those saved with v0.6.0.
That release kept two since-removed controls in slots 26 and 27, so check Stereo
Mode and Comb Size after loading one of its presets. The comb adds about 65 KB of
DRAM per instance and Pristine's recording adds 5,760,000 bytes (5.49 MiB),
which is reserved even at 0%.

The new engine changes some sounds:

- **Level:** Drive and Drive Character are now level matched. The default wet
  signal is about 8 dB quieter than v0.6.1 and sits close to the input level.
  Turn up downstream gain if a preset relied on the old boost.
- **Slices:** Hits can now be as little as 23 ms apart instead of 150 ms, and a
  wobble on a decaying hit no longer counts as a new one. The timing and number
  of automatic slices and transient pulses can differ on the same material.
- **Stereo:** Both channels realign to a shared hit, and lasting drift between
  them ends after two seconds.
- **Clicks and silence:** Crossfades always run their full length, rapid Slices
  wait for the running fade, and gaps no longer draw a slow false wave between
  sounds.
- **Startup:** After a source change the wet signal is silent for one Fade
  length and then fades in, instead of briefly playing invalid history.
- **Feedback after silence:** Raising Feedback from 0% no longer replays the last
  sound the loop held.
- **Feedback:** 100% remains about the point where the loop sustains itself at
  the default Drive and Drive Character. Upstream's higher panel gain is not
  used.

The comb modulation page and the Contour and Pulse sources from upstream's
hardware firmware are not included.

Validation: the upstream host suite, unmodified and with the seven NT patches;
wrapper DSP and exported-host integration tests; capability and license audits;
and an inspected Cortex-M7 ARM object. CPU load and memory with one and
two instances on a physical NT, firmware preset loading and listening have not
been checked.

## v0.6.1

Simplifies the upstream v1.0 controls by reusing **Pitch** and **Stretch** in
their original parameter slots 9 and 10. Both now range from -100% to +100%
with fresh Pitch at +50% / unity and Stretch at 0% / **Freeze**. Pitch center
remains **Hold**; performance and host Pitch displays show signed multipliers.
Pitch spans signed rates -2…+2; Stretch spans -1…+1 with the signed magnitude
taper `sign(x) * abs(x)^2.5`. Forward unity is Pitch +50%, Stretch +100%.

- Removes the two appended v0.6.0 bipolar controls. All 26 pre-v0.6.0 parameter
  indices and page positions remain; the other 24 definitions are unchanged.
- Defaults unversioned presets to original format 1, including presets with no
  custom data. Every save carries a version tag matching its stored values.
  Old Pitch -12…+12 semitones maps linearly to -100…+100%; old Stretch 0…100%
  maps linearly to -100…+100%. Old center Pitch becomes Hold, while old Stretch
  0/50/100 becomes reverse/freeze/forward. Converted presets use the new sound
  and CV response.
- Converts old values once before the first audio block. Fresh instances start
  at unity Pitch and Freeze Stretch; saved format 2 presets and later edits use
  native bipolar values. Saving before the first audio block also reloads correctly.
- Retains the upstream v1.0 DSP fixes and event-based transient outputs from
  v0.6.0. v0.6.0 preset compatibility is explicitly outside this update's scope;
  its published tag and assets remain intact.

Validation: strict host DSP and factory integration suites, both restoration
orders before operation, original presets with no custom-data callback, fresh
defaults, one-time range conversion, mapped CV and save/reload before and after
the first audio block, capability/license audits, and an inspected Cortex-M7
ARM object.
Firmware 1.16.0, API v13 and 48 kHz remain the baseline. Physical NT preset loading
and listening have not been performed. The technical reference distinguishes the
owner-supplied inactive-load lifecycle from the SDK's callback permissions.

## v0.6.0

Updates the portable Capicola DSP to upstream **v1.0.0**, commit
`120b0b843c18bda373d96eb79d49805545f61556`.

- **Reverse processing:** Adds Bipolar Pitch and Bipolar Stretch to the end of
  the Performance page and parameter array. Both default to 0%, which preserves
  the legacy rate. -50% stops the pitch head or freezes the stretch grid;
  -100% reaches full reverse (-2× pitch, -1× stretch), and +100% reaches the
  forward limit. The SD-file stream remains forward; these controls act on the
  captured DSP history in both Live and Sample modes.
- **Upstream fixes:** Includes reverse window seeking, backward crossfades,
  buffer-edge re-anchoring and crossfaded pitch direction changes.
- **Transient outputs:** Uses upstream's accepted slice and follower events
  instead of its removed gate API. Assigned outputs produce non-retriggerable
  10 ms, 5 V pulses. Natural detectors have a 150 ms holdoff; valid manual Slice
  also produces an input pulse. Startup, pitch flips and stereo guard requests
  do not add musical trigger events.
- **Preset compatibility:** Retains all 26 original parameter definitions,
  their indices and every existing page entry. Legacy Pitch, Stretch and
  Quality tapers remain intact; the new controls occupy indices 26 and 27.
  There is no additional mode or preset format.

Validation covers the upstream host suite both unmodified and with the four NT
portability overlays, wrapper DSP and exported-host integration tests, literal
old preset vectors with defaulted appended values, mapped changes in both
sources, pulse timing, and an inspected Cortex-M7 ARM object. Physical NT preset
loading and listening were not performed for this release. Firmware 1.16.0,
API v13 and 48 kHz remain the supported baseline.

## v0.5.3

This release fixes six wrapper behaviors while retaining the pinned Capicola
DSP, parameter indices, control ranges, and firmware 1.16.0 / API v13 / 48 kHz
baseline.

- **Sample recovery:** A stream that has already played can recover after
  100 ms without further frames, including a physical variant shorter than its
  catalogue entry. Initial loading waits for first progress without repeatedly
  restarting. Reopens remain limited to one per audio block.
- **Slice during startup:** Pressing Slice before the first processed block
  is ignored and can no longer cancel engine startup or leave audio permanently
  unprocessed.
- **Live catalogue changes:** Changing an inactive Folder or refreshing SD
  mount state preserves the Live engine and its audio history.
- **Source switching:** A 10 ms linear bridge carries the last audible stereo
  voltage into the new source output while the engine resets. It accounts for
  the different Live and Sample output gains. The initial Sample fade waits for
  real audio before starting its 50 ms ramp. Sample-replacement fades retain
  their 50 ms fade-out and 50 ms fade-in.
- **Stereo timing:** Upstream coordination is restored: when one channel
  automatically catches up and the source-grid lags differ by more than one
  second, the other channel also receives a Slice.
- **Pot banks:** After switching banks, pots must reach or pass their displayed
  values before changing them. A bank press alone cannot change a control.

The streaming API reports frame counts without an EOF indicator. A shorter
physical variant can have a 100 ms gap before looping, and an underrun lasting
at least 100 ms may restart playback. Seamless looping remains unguaranteed;
this release adds no loop-point editing or loop-boundary crossfade.

See the [player guide](https://github.com/thorinside/capicola-nt/blob/v0.5.3/README.md),
[sample-source details](https://github.com/thorinside/capicola-nt/blob/v0.5.3/docs/SAMPLE_SOURCE.md),
and [technical reference](https://github.com/thorinside/capicola-nt/blob/v0.5.3/docs/TECHNICAL.md)
for the complete behavior.
