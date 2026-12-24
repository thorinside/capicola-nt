# Audited Capicola capability set

The machine-readable ledger is [`capability-set.json`](capability-set.json).
The original approved discovery Spec remains immutable historical evidence.
The v0.7.0 update moves the audited DSP to upstream v1.3.0. It keeps v0.6.1's use of the
original Pitch and Stretch slots for bipolar controls and one-time preset range
conversion. The default/display correction sets fresh Pitch to +50% / unity;
Stretch remains centered at Freeze.

## Pinned evidence baseline

| Component | Pinned revision | Meaning |
|---|---|---|
| Capicola | `551a511c2e9a32a93a7d77d6d05b1e816f3e7f61` (tag `v1.3.0`) | Audited portable DSP, signed head/grid rates and event API |
| distingNT_API | tag `v1.16.0`, commit `cd12d876dbe060859828053efab1cbc98c9df251` | Delivery SDK baseline |
| disting NT firmware | exactly `1.16.0` | Delivery/runtime baseline; no other firmware is implied supported |
| Plug-in API | `kNT_apiVersion13` | Custom UI, sample streaming, 64-bus constants, and dynamic parameter-page support |
| Audio rate | 48 kHz | Capicola constants and all Hz/ms conversions in this audit |

Both repositories are Git submodules under `vendor/`; the gitlinks, not branch
names, are authoritative. The SDK's `v1.15.0` and `v1.16.0` tags point to the same
commit, so the exact commit removes tag ambiguity. Host and ARM build checks are
recorded in the release notes; this audit makes no physical-runtime or firmware
preset-loading claim.

## First-release processing surface

The included user-facing processing capabilities are:

- **Pitch:** original slot 9 now ranges from -100…+100%, with signed head rate -2…+2 and fresh default +50% / unity. Zero remains Hold; performance and host strings show signed multipliers. Old saved values receive a one-time affine range conversion.
- **Stretch:** original slot 10 now ranges from -100…+100%, with signed grid rate -1…+1, `sign(x) * abs(x)^2.5` taper and center default 0% / Freeze. Old saved values receive a one-time affine range conversion.
- **Threshold:** adaptive transient ratio 0–8; the top disables automatic triggers.
- **Grain Size:** 32–4096 keyframes.
- **Quality:** preserves NT's analyzer epsilon 0.1 (coarse) to 0.001 (fine) for old presets. Upstream's panel coarse endpoint (0.08) and its blend to pristine PCM in the top half of the knob are not used; Pristine is a separate control.
- **Pristine:** 0–1 share of the captured 16-bit audio, default 0. Uses upstream's `PcmRing` and 960-sample ramp with 1,440,000 samples per channel (30 s at 48 kHz). Heads outside that history play keyframes.
- **Feedback:** loop gain 0–1.5; above 1 is deliberately unstable and upstream clamps injection to +/-1. The v1.3 unity-peak band-pass keeps 100% at the self-sustain point with default Drive and Character; upstream's 4/3 panel gain is not applied.
- **Envelope Smoothing:** normalized cutoff 0.00005–0.125 (about 1.2 Hz–3 kHz at 48 kHz).
- **Fade:** 10–250 ms; one value remains crossfade, wet latency, and trigger-refractory floor.
- **Drive:** 0.5–4.0, applied to keyframes.
- **Drive Character:** quake through clean to sinc.
- **Mix:** dry to wet, retaining the upstream wet-path delay behavior.
- **Feedback Tone:** normalized bandpass center 0.002–0.9 (about 48 Hz–21.6 kHz at 48 kHz).
- **Stereo Mode:** Linked, Locked, Mid/Side or Mono; default Linked. Crossing between the left/right and mid/side pairs restarts the recorders instead of only slicing them.
- **Comb Size:** 0–1, 0 = off; from one keyframe period to the grain length, up to about 170 ms. Acts only while Feedback is up.
- **Comb Spread:** 0–1, eight taps together to golden-ratio fractions of the comb length.
- **Slice:** momentary manual splice action, ignored until the engine has started processing.

Every control is stereo-linked, and ordinary modulation uses NT parameter mapping. The JSON ledger records a source symbol and an NT-specific constraint for every item.

Converted presets use the new control and CV behavior. The saved format marker
prevents repeat conversion; no old response curve is retained. The other 24
parameter definitions and all pre-v0.6.0 indices/pages stay unchanged. The two
v0.6.0 appended parameters are removed under the owner's compatibility waiver.

Stereo coordination is upstream's `StereoAlign`. In the default Linked mode the
quiet channel follows a hit it nearly detected within 250 ms, follows at once
past one second of drift, and never stays more than 50 ms apart for over two
seconds. The two detectors otherwise remain independent. Switching the
custom UI's pot bank requires each pot to cross its current displayed value or
come within 0.005 on its normalized sweep; initial screen entry retains host
takeover.

## Audited analysis outputs

Four upstream signals are eligible for optional output assignment: **Input Transient**, **Output Transient**, **Input Envelope**, and **Output Envelope**. Transients are 0/5 V and envelopes are 0–5 V. Each future selector must include and default to `0`/disconnected. The output transient is analysis-only and never splices the engine.

Upstream has no detector gates. The adapter uses actual
accepted natural/manual slices for Input Transient and kept output-follower
events for Output Transient, producing non-retriggerable 10 ms pulses. Natural
detectors have a 23 ms holdoff. Startup, direction flips and stereo
realignment are not musical trigger events.

This count fits the pinned platform's eight physical output buses, but allocation remains optional and must coexist with the two audio outputs. No bus is claimed by default.

## Sample-source boundary

Streamed-sample mode is an approved NT wrapper source adapter, not evidence that upstream Capicola is a sampler. The pinned API exposes host-catalogued files with `uint32` frame count/sample rate, mono or stereo channels, and 8-, 16-, 24-bit PCM or 32-bit float metadata. Its streaming API supplies stereo float frames at a caller-selected file-frame/host-frame rate.

Accordingly, the wrapper boundary is:

- accept only files that the NT host enumerates through its sample-folder API;
- duplicate mono into Capicola's two processing channels and preserve stereo order;
- reserve two API-sized per-instance stream states and buffers plus two host blocks of rendered frames rather than a full-file buffer;
- open the current valid selection when Sample mode is entered or Folder changes in Sample mode, synchronize Sample to a changed folder's legal range, and loop the full stream because this source has no transport trigger; inactive Folder changes and SD mount-state refreshes leave the Live engine intact;
- retain the refreshed catalogue metadata for validation while treating valid frames from the opened renderer as authoritative, so a longer resolved physical variant is not restarted at the catalogue entry's earlier reported boundary;
- preserve the warm processor across a valid sample-to-sample replacement, keep the old stream audible until the pending stream returns frames, switch streams at the zero-gain midpoint of a fixed 50 ms fade-out/50 ms fade-in, and leave the exposed Fade processing control unchanged;
- reset the engine on a Live/Sample source switch and linearly bridge its last audible stereo voltage into the new output over 10 ms, retaining the initial Sample 50 ms fade-in;
- after first stream progress, permit a loop reopen on a short render at or beyond the reported boundary, or recover an earlier stall after 100 ms of missing host frames; reset the missing-frame count on any progress, reopen, or handoff, and never reopen initial loading before its first progress;
- bound recovery to one reopen per audio block and leave unavailable frames silent rather than performing unbounded SD work;
- leave unsupported/unreadable resources to host error behavior; and
- add no recording, reverse SD-file playback, scrubbing, start/end editing, chopping, polyphony, source mixing, hidden file substitution, loop-point editing, or loop-boundary crossfade. Reverse DSP-history processing is supported by the bipolar controls.

The SDK header does not promise that every file with a `.wav` suffix is accepted, so this project does not make that broader claim.

API v13 supplies no separate EOF status. A shorter physical variant can
therefore have a 100 ms gap before restarting, and an underrun lasting at least
100 ms can restart playback. The recovery policy does not guarantee seamless
EOF or loop boundaries.

## Deliberate exclusions

The first release does not expose Capicola's Alchemy-panel modulation matrix, a dedicated trigger CV, `KeyframeRecorder` record/play transport states, CPU telemetry, the engine's uncapped TKEO resonance setter, or the v1.3 firmware additions: the comb's modulation page, and the Contour and Pulse sources. These are implementation details or excluded controls, not an invitation to create adjacent features.

## Reproduction

```sh
git submodule update --init --recursive
make verify-audit
make test-upstream
```

`verify-audit` checks the approved-Spec digest, submodule gitlinks/working commits, SDK API version, unique capability IDs, source locators, limits, analysis signal count, and the explicit sampler exclusions. `test-upstream` compiles the pinned host DSP tests with strict warnings against both the original headers and all five NT overlays, then runs them outside the repository build tree.
