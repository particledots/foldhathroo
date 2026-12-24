# Changelog

## 0.1.0 (milestone 1)

The first build: everything in the approved plan, with the real panel and the complete control list (32 controls,
`check/golden/layout-0.1.0.txt`).

- The folder: four shapes (Triangle from COMPLICATOR; Round, Body and Soft are new), band-limited, at 2x, 4x or 8x
  oversampling; the exponential Fold fader with Fold mod (LFO, Follower, side chain at audio rate).
- Bias with the module's switch (Offset / Outside), the outside sound (side chain, or a sine an octave under the note), Bias mod.
- Drive on the input or the output. Automatic loudness make-up.
- Strike by notes, hits in the track or side chain, the LFO or the button; Decay, Opens, Velocity, Burst with Spacing.
- One LFO (free or synced) and the Follower. The note oscillator (sine, triangle).
- Gain, Level, Mix, Limit, Quality, Zoom. 12 factory presets besides Init, four from the manual's patches.
- The panel in the gold sections look, as the approved draft 1, with the live wave in, fold curve and wave out.
- Checks: the engine self-test with loudness, aliasing and CPU limits, the plugin-layer check, auval and pluginval as hard
  gates.

Logic test (both Macs, 2026-12-24, run 51618020273): works. The whole test list passed on the M4 Mac mini (macOS Tahoe, Logic
Pro 11.2.2) and the Intel Mac (macOS 12.7.8, Logic Pro 10.7.8); the list is in the README's Test results.
