# Capicola for disting NT — Technical reference

This is the compact maintainer reference for Capicola for disting NT. Players
should start with the [installation and user guide](../README.md).

## Released implementation

This source targets v0.7.0. See the [release notes](RELEASE_NOTES.md) for the
upstream v1.3.0 DSP update and its audible changes.

| Item | Value |
| --- | --- |
| Factory name | `Capicola` |
| GUID | `ThCa` |
| Factory tag | Effect |
| Supported firmware baseline | disting NT 1.16.0 |
| Plug-in API | v13 (`kNT_apiVersion13`) |
| Audited audio rate | 48 kHz |
| Installable asset | `capicola.o` |
| Corresponding-source asset | `capicola-nt-source.tar.gz` |

The wrapper is deliberately narrow. It links the pinned Capicola DSP, provides
one stereo engine for mutually exclusive Live and Sample sources, exposes the
audited processing controls, and uses ordinary NT parameter mapping for CV.
Changing source resets the engine. A 10 ms linear bridge retains only the last
audible stereo voltage and blends it into the new output, accounting for the
different Live and Sample output gains. It does not retain the old source's
playback history. Inactive Folder changes and SD mount-state refreshes leave
the Live engine intact.

Live mode reads the selected logical buses, with optional left-to-right mono
normalization. Sample mode uses the API v13 folder catalogue and streaming API.
Entering Sample mode and changing Folder open the exact valid selection outside
the audio callback. Folder changes also synchronize Sample into the new legal
range through the callback-safe host setter. `NT_streamRender()` converts and
advances the source at the file-rate/host-rate ratio. The opened renderer remains
authoritative if it supplies valid frames beyond the catalogue entry's reported
count, which can differ from a resolved physical variant. After the stream has
returned its first frames, a short render at or beyond the reported boundary
permits a loop reopen. A stream that stalls before that boundary is reopened
after 100 ms of missing host frames. The missing-frame count resets on any
progress, reopen, or replacement handoff; startup never reopens before its first
progress. Reopening remains limited to once per audio block. API v13 reports
only a frame count, with no EOF status: shorter physical variants can have a
100 ms gap, and an underrun lasting at least 100 ms may restart the stream.
This is bounded recovery, not a seamless-EOF guarantee.
Both channels render to private scratch buffers before Add/Replace audio output
writes. Four optional analysis signals replace their selected CV buses and
default to `None`.

The wrapper treats disting NT audio buses as volts and the pinned Capicola
engine as normalized audio. Live audio is divided by 5 before the engine and
multiplied by 5 at the audio-output boundary. Streamed WAV frames first receive
processing in their native normalized float domain, then receive the API
sample-player's established 8x output scaling after the engine. The appended
**Input Gain** parameter is an attenuation-only
-60–0 dB wrapper trim shared by Live and Sample. Its changes use a bounded
10 ms smoothing state; the first block starts directly at the restored value.
At 0 dB and 0% Mix, the round trip is voltage-transparent. No limiter is added,
and Add mode may raise the final shared-bus level beyond this plug-in's own
contribution.

Stereo coordination is upstream's `StereoAlign`, run after both recorders each
block. In the default Linked mode, when one channel fires, the other follows onto
the same grid and head at once if they are over 48,000 frames apart, or within a
12,000-frame window if its own envelope reaches half its keep level. Drift over
2,400 frames that lasts 96,000 frames also ends in a follow. A manual Slice
is ignored until the recorder enters `LIVE_EFFECT`, preserving the queued
startup request while a sample is still waiting for its first frames.

Stereo Mode follows upstream's four modes. Linked and Locked differ only in
`StereoAlign`'s lock; Mid/Side and Mono feed the recorders mid and side, locked,
and differ only in the side's 2 ms gain ramp at the decode. Crossing between
those pairs fades the wet signal out over 96 frames and re-requests
`LIVE_EFFECT`, the same constant-time restart a source change uses. Upstream only
slices there, which leaves left/right history to be decoded as mid/side; with
Freeze and no further hit that would last indefinitely. The fade counts frames,
not blocks, because Sample playback can split a block into very short segments.

The comb is upstream's `AdaptiveComb`, one per channel after the feedback
band-pass, without its modulation inputs. Its two 8,192-sample lines add 66,320
bytes to the engine. It passes audio bit for bit at Comb Size 0, but keeps
writing its line while Feedback is up so that it comes on with history. When
Feedback reaches zero, the comb history and band-pass state are dropped so a
later rise cannot replay them.

**Pristine** (slot 29) sets the share of upstream's `PcmRing` in every head read,
through its own 960-sample ramp. Each channel's ring holds 1,440,000 signed
16-bit samples, 30 s at 48 kHz, in instance DRAM that is reserved and cleared at
construction. Both rings record on every processed frame, even at 0%, in step
with the keyframe timeline, and are emptied with it in constant time. History
therefore survives stream loops, file handoffs and underruns, and ends on a
source switch, a stop or a change between left/right and mid/side recording. In
the mid/side modes the rings hold the mid and side signals. The capture clips at
normalized full scale, 5 V in Live, as upstream's does; feedback is recorded with
the input.

A head outside the valid history plays keyframes. Upstream switches between the
two from one sample to the next, which stepped by up to 1.5 of full scale in host
tests. Here a head starts a 960-sample fade 3,200 samples before the writer can
overtake it, enough for a head at -2× and one block. The margin applies before
the ring first wraps too, because held and slow heads are overtaken as soon as it
does; a reversing head also keeps it from the start of the timeline. A head
seated by a splice, a direction change or a rise of Pristine from 0% is silent
at first, so it takes its side of the edge afresh rather than inheriting an
older fade.

A preset without slots 26–29 leaves them at their constructed defaults (Linked,
0%, 0%, 0%), which reproduce the engine without these controls exactly. They need no
new format version, and older plug-in versions can still read the format tag.

All persistent DSP, stream, and block storage comes from the memory supplied at
construction; the audio path performs no heap allocation. Two opaque stream
slots use `NT_globals.streamSizeBytes`, and their two host buffers use
`NT_globals.streamBufferSizeBytes`; no full-file buffer is reserved. One slot
remains audible while the other waits for and buffers its first host block. Typed
objects and scratch buffers are explicitly aligned within those byte
allocations. Engine reset is constant-time with respect to the large sparse
rings: it resets their live range and sentinel rather than clearing roughly half
a megabyte of DRAM. Since upstream v1.3 the recorders only reference their
keyframe storage, so the adapter owns one persistent 16,384-frame ring per
channel beside them. The captured-audio rings follow the engine in the same
allocation. The engine takes 559,056 bytes and the captured audio 5,760,000. The ARM build rejects any function whose static stack
requirement exceeds 1 KiB. The audio callback performs no SD catalogue queries
or parameter-definition updates. Its only file operation is the bounded host
stream render, plus one possible reopen for looping or stalled-stream recovery. A stream underrun,
missing source block, or non-finite DSP result ramps or drops toward silence;
catalogue refresh and explicit recovery wait for a parameter/UI event.

The custom UI owns three pressable pots and two pressable encoders. Its two
labelled pot banks and temporary folder/sample selector are documented in the
[user guide](../README.md). The title always retains **CAPICOLA** and follows it
with a sample stem limited to 32 characters using a middle ellipsis; repeated
trailing audio extensions are removed. During a prepared replacement, the title
continues naming the audible old stream until the zero-gain handoff. The footer
contains only Mix, with analysis activity left to the optional CV outputs.
Stretch uses the signed upstream magnitude taper and is rendered as a time factor or
**FREEZE**. Pot-originated values are
mirrored immediately for display while the host commits the parameter update.
After an internal pot-bank change, each pot waits until its physical position
crosses the current displayed target or comes within 0.005 of it on the
normalized sweep. The bank-press callback itself does not write pot values.
Targets follow current host or pending UI values while pickup is pending;
normal host takeover still handles initial screen entry. All twelve upstream
continuous processing controls and the wrapper's Input Gain
remain ordinary host parameters on the Performance page, as do Pristine, Stereo Mode,
Comb Size and Comb Spread. Input Gain (25), Stereo Mode (26), Comb Size (27), Comb
Spread (28) and Pristine (29) are appended to the underlying parameter array so every released
parameter index remains preset-stable. The page array shows them beside related
controls instead.

Upstream supports signed pitch-head and stretch-grid rates. **Pitch** and
**Stretch** reuse indices 9 and 10, with raw ranges -10000…10000 and scaling
by 100. Native Pitch defaults to 5000 (+50%, unity); Stretch still defaults to
0 (Freeze). Pitch uses the SDK's `kNT_unitHasStrings` presentation so the host
requests its multiplier; numeric values and mapping remain unchanged.
Pitch rate is `raw * 0.0002`; Stretch rate is
`sign(raw) * pow(abs(raw) * 0.0001, 2.5)`. Both clamp to their declared range.
The custom screen retains its two banks and shows signed pitch rates or **HOLD**, and signed stretch time factors or **FREEZE**. Pitch's host
and performance strings share rounding to the nearest 0.01×, ties away from
zero, computed exactly as rounded `abs(raw) / 50` hundredths. Only raw zero is
**HOLD**; smaller nonzero rates retain their sign even when rounded to 0.00×.
The host callback formats its supplied value before SD/catalogue checks and
returns the bounded null-terminated string's actual length. Rate changes
do not reset the warm processor. The file stream still advances forward.
Quality retains epsilon 0.1–0.001 even though upstream's new panel uses
0.08–0.001 and blends to PCM in its top half. The other 24 definitions and every pre-v0.6.0 parameter/page index
remain unchanged. The v0.6.0 appended slots 26 and 27 are removed.

The plug-in starts in original format 1. Missing custom data or a missing marker
means format 1; skipping `deserialise()` for an old preset retains the startup
format. A loaded `capicolaFormatVersion: 2` tag selects native bipolar
values. Every save includes the current version: 1 before conversion, 2 after.
The one-time affine conversion uses saved base values, obtained from
`_NT_slot::parameterPresetValue()` with `NT_parameterOffset()`:

- Pitch: `round(clamp(oldRaw, -120, 120) * 10000 / 120)`;
- Stretch: `clamp(oldRaw, 0, 100) * 200 - 10000`.

Rounding is symmetric to the nearest integer. These formulas preserve range
position. All presets then use the new bipolar rates and CV behavior; there is
no stored old taper or compatibility interpretation. Host mapping settings are
left in place and now operate on the new parameter definitions.

Deserialization records only the format version and performs no host reads or
setters. Parameter and custom-state restoration both finish before the plug-in
operates. At the first valid `step()`, before DSP processing, the wrapper reads
both saved BASE values and writes their converted values with
`NT_setParameterFromAudio()`. It marks version 2 before the setter callbacks,
so notifications cannot trigger a second conversion. If the slot is unavailable,
processing stays inactive and initialization waits for a valid slot. Subsequent
blocks and edits use ordinary native parameters. Presets store only the version
marker; there are no temporary target fields, acknowledgments or migration mode.

Fresh construction publishes Pitch 60 and Stretch 50 in the old number range.
The first valid step converts these to native Pitch 5000 (unity) and Stretch 0
(Freeze), and restores their public defaults to 5000 and 0. Tagged native loads
also restore these defaults without changing saved values. No value-equality
heuristic identifies freshness. Later default resets
and source changes retain format 2. A save before the first step retains version
1 and the old numbers, so it reloads correctly too.

The inactive-load lifecycle is a platform constraint supplied by the owner for
this update. The pinned SDK explicitly permits the audio setter in `step()` and
`parameterChanged()`, while the latter does not signal completed restoration.
The SDK does not specify parameter availability or generic/custom ordering inside
`deserialise()`, so first-step initialization avoids early reads and a later
restore overwriting the conversion. The owner's lifecycle constraint and SDK
callback permissions are separate evidence. Original-preset detection requires
no absent-data callback. No actual firmware preset load or listening test was
performed.

The transient adapter follows upstream's event semantics. An accepted
natural slice or valid manual Slice fires one block-quantized input pulse;
startup seeding, pitch flips and stereo realignment do not count. The output
detector fires sample-timed follower pulses. Both are non-retriggerable 480-frame
(10 ms) pulses and continue across blocks and warm replacement segments. Two
additional host-sized DRAM arrays hold CV frames. Missing source frames write
zero and age timers; cold engine reset clears them. See [ANALYSIS_CV.md](ANALYSIS_CV.md).

Replacing or explicitly reopening a sample prepares a second fixed stream slot.
The old stream remains audible until `NT_streamRender()` returns the replacement's
first frames. The already-warm Capicola processor then receives the old stream
during a 50 ms fade-out, switches to the buffered replacement at the zero-gain
midpoint, and receives the new stream during a 50 ms fade-in. The phases can meet
inside one audio block, so only one midpoint sample is forced to zero and there
is no cold-engine or block-boundary silence gap. The stream state, prefetch block,
counters, and failure-path held stereo values live in the instance, and the
per-sample work is bounded. This transition does not alter the user-facing
**Fade** processing parameter. Selecting the still-active stream again cancels a
pending handoff. Entering Sample mode from another source still resets the engine
at that source boundary.

## Pinned source and platform

Vendor code is linked through Git submodules rather than copied into the
wrapper history:

| Component | Repository | Commit |
| --- | --- | --- |
| Capicola | `heavylight-industries/capicola` | `551a511c2e9a32a93a7d77d6d05b1e816f3e7f61` |
| distingNT_API | `expertsleepersltd/distingNT_API` | `cd12d876dbe060859828053efab1cbc98c9df251` |

The build applies seven small patches from `patches/capicola` to a copy of the
upstream headers:

- `0001` replaces 64-bit integer/floating-point conversions whose ARM runtime
  helpers the NT does not export;
- `0002` makes the keyframe ring reset constant-time;
- `0003` bounds incremental ring seeks, falling back to a binary search;
- `0004` computes the Drive level match from one quarter wave in single
  precision, giving the same result for a quarter of the work under mapped CV;
- `0005` makes the feedback comb's reset constant-time by treating unwritten
  history as silence, and expresses its logarithmic glide through `powf`, since
  the NT is not known to export `logf` or `expf`;
- `0006` reconnects both readers to the captured audio on every recorder reset.
  Upstream does so only while the share is moving, so a reset at a steady
  nonzero share dereferences a null ring;
- `0007` fades a head to the keyframes before it leaves the captured audio.

The earlier in-place shaper-table patch is gone because v1.3.0 does this itself.

[`SUBMODULES.lock`](../SUBMODULES.lock) is the concise provenance record. The
[capability audit](CAPABILITY_AUDIT.md) traces every exposed processing control
to the pinned upstream implementation and records the NT-specific boundaries.

## Build and verify

An ARM GNU toolchain with `arm-none-eabi-c++`, `readelf`, and `nm` is required.

```sh
git submodule update --init --recursive
make verify
```

`make verify` checks the capability and license ledgers, runs the upstream and
host integration tests with warnings as errors, builds the ARM object, and
verifies that it is an ELF32 little-endian ARM relocatable object exporting
`pluginEntry`. The result is `build/plugins/capicola.o`.

The upstream suite runs against both the untouched vendor headers and the NT
overlay, including reverse grid movement, backward-head fade completion,
back-edge re-anchoring, direction-change bounds, detector holdoff and small-ring
fuzz. Factory tests check all 30 definitions and page positions, one-time conversion of
old values with a skipped or empty custom-state callback, both custom-state/
parameter restore orders, fresh center defaults, new mapped-rate behavior in
both sources, BASE versus mapped values, common parameter offsets, exactly-once
initialization, versioned save/reload before and after the first step, malformed
custom data, native edits after initialization, source transitions and pulse
boundaries. These are host tests;
physical firmware preset loading and listening remain unverified.

To prepare both public release assets:

```sh
make release-assets
```

This also builds `build/release/capicola-nt-source.tar.gz`. GitHub's automatic
source snapshots omit submodule contents and are not the corresponding-source
download for this project.

## License and releases

The wrapper and incorporated Capicola DSP are released under
`AGPL-3.0-only`. The disting NT API dependency is MIT-licensed. See
[`LICENSE`](../LICENSE), [`NOTICE`](../NOTICE),
[`THIRD_PARTY_NOTICES.md`](../THIRD_PARTY_NOTICES.md), and the
[source offer](SOURCE_OFFER.md).

After owner approval, pushing a `v*` tag runs the release workflow.
It verifies the tagged commit and publishes `capicola.o` beside the complete
corresponding-source archive.

## Detailed records

These files retain the evidence and decisions that would make the player guide
unnecessarily technical:

- [Capability audit](CAPABILITY_AUDIT.md) — audited controls, ranges, sample
  boundary, and pinned baseline
- [Live routing](LIVE_ROUTING.md) — bus and Add/Replace behavior
- [Sample source](SAMPLE_SOURCE.md) — catalogue, streaming, preset, and remount
  lifecycle
- [Host modulation](HOST_MODULATION.md) — parameter-to-CV contract
- [Analysis CV](ANALYSIS_CV.md) — optional output voltages and bus behavior
- [Release notes](RELEASE_NOTES.md) — release changes and known playback limits
- [Approved discovery Spec](APPROVED_SPEC.md) and
  [implementation gate](IMPLEMENTATION_GATE.md) — product decisions and scope
- [License audit](LICENSE_AUDIT.md) and [source offer](SOURCE_OFFER.md) — release
  obligations
