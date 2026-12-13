# SGS 312 Design — Spectral Processor

Build-ready design based on the Model 296e specification in the workspace guidelines (`Buchla Effects and Timbre Design Spec.md`, Model 296e section) plus owner decisions locked during co-design on 2026-12-11. Items labelled **clone decision** are deliberate choices where sources are silent; implement as written.

## 1. Identity and packaging

- Module spoken name: **SGS 312**. Description field subtitle: "Spectral Processor — sixteen-band spectral processor with morphing levels and spectrum transfer, in the Buchla 296e manner."
- Plugin slug: `SGS312`. Brand: Warrior Audio Labs. Test build file: `SGS312-mac-arm64.vcvplugin`.
- Package lives in `SGS Buchla-style Modules/SGS312/`. Monophonic audio path (channel 1 only if polyphonic cables arrive).

## 2. Panel

- Size: **28HP wide (420 px) × standard Rack height (380 px)**.
- Top: global controls band (y ≈ 48–104). Middle: focused Band editor (y ≈ 150–230). Bottom: inputs row (y ≈ 292) and outputs row (y ≈ 340).
- Global widgets (tab order): Morph knob (60,56), Morph CV Input (140,56), Morph CV Attenuverter (220,56), Spectrum Transfer switch CKSS (300,56), Freeze switch CKSS (365,56), Pre-Emphasis knob (60,104), Freeze CV Input (140,104).
- Band editor widgets: Band selector knob (60,170), Level A knob (140,170), Level B knob (220,170), Decay Time knob (300,170), Band CV Attenuverter (365,170); Band CV Input jack (60,222) labelled as the selected band's CV input.
- Bottom rows: Inputs All (60,292), Odd (140,292), Even (220,292); Outputs All (60,340), Odd (140,340), Even (220,340), Envelope Follower Output (300,340). (Band CV Input is in tab order with the inputs, §4, although its jack sits with the editor.)
- Screws: standard four corners. SVG (`res/SGS312.svg`, 420×380): title "SGS 312", subtitle "Spectral Processor", labels (Morph, Transfer, Freeze, Pre-Emphasis, Band, Level A/B, Decay, Band CV, All/Odd/Even, Env Out) and band numbers 1–16 indicative tick labels if space allows. All text inside panel; artwork secondary.
- Widget creation order is the §4 tab order, independent of coordinates.

## 3. Architecture summary

Sixteen fixed-centre bandpass filters (constant Q, §5). Each band: input sum (All + parity input) → bandpass → envelope-follower tap → synthesis VCA (level from A/B morph, band CV, pre-emphasis tilt, or Spectrum Transfer) → summed outputs (All and parity sums). One focused Band editor edits the selected band's stored levels/decay/CV attenuator; the single Band CV jack routes to the selected band only. Freeze captures envelope follower values; Spectrum Transfer cross-couples adjacent odd/even envelopes to synthesis VCAs (§8).

## 4. Tab order (creation order, exact)

Globals: Morph Amount knob, Morph CV Input port, Morph CV Attenuverter knob, Spectrum Transfer switch, Freeze switch, Freeze CV Input port, Pre-Emphasis knob.
Band editor: Band selector knob, Level A knob, Level B knob, Decay Time knob, Band CV Attenuverter knob.
Inputs: All Input port, Odd Input port, Even Input port, Band CV Input port.
Outputs: All Output port, Odd Output port, Even Output port, Envelope Follower Output port.

Totals: **10 parameters, 6 inputs, 4 outputs** (20 tab stops).

## 5. Band centres (locked clone table)

Centres follow `f_i = 50 × 250^((i/15)^1.15)` Hz for band i = 0…15 (bands spoken 1–16), constant Q = 2.0:

| Band | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|
| Hz | 50 | 64 | 86 | 119 | 168 | 239 | 343 | 497 |

| Band | 9 | 10 | 11 | 12 | 13 | 14 | 15 | 16 |
|---|---|---|---|---|---|---|---|---|
| Hz | 728 | 1073 | 1595 | 2390 | 3575 | 5390 | 8200 | 12500 |

The Band selector quantity speaks the selected band's number and centre frequency (e.g. "Band 9, 728 Hz") from this table.

## 6. Parameters (IDs are build contract)

Tab-order parameter IDs: Morph Amount 0, Morph CV Attenuverter 1, Spectrum Transfer 2, Freeze 3, Pre-Emphasis 4, Band Selector 5, Level A 6, Level B 7, Decay Time 8, Band CV Attenuverter 9. `PARAMS_LEN = 10`.

| Parameter | Widget | Range | Default | Randomize |
|---|---|---|---|---|
| Morph amount | RoundBlackKnob | 0…1 | 0 (A curve) | On |
| Morph CV attenuverter | RoundBlackKnob | −1…+1 | +1 | On |
| Spectrum transfer | CKSS switch | Off/On | Off | **Off** |
| Freeze | CKSS switch | Off/On | Off | **Off** |
| Pre-emphasis | RoundBlackKnob | −12…+12 dB | 0 dB | On |
| Band selector | RoundBlackSnapKnob | 1–16 (stored 0–15) | 1 | **Off** |
| Level A / Level B (selected band) | RoundBlackKnobs | 0…1 | 1 (100%) | **Off** (custom randomize §11) |
| Decay time (selected band) | RoundBlackKnob log normalised→1 ms–10 s (`0.001×10000^v`) | §7 display | 100 ms (v=0.5) | **Off** (custom randomize) |
| Band CV attenuverter (selected band) | RoundBlackKnob | −1…+1 stored per band | +1 per band | **Off** |

Names (exact): "Morph amount", "Morph CV attenuverter", "Spectrum transfer", "Freeze", "Pre-emphasis", "Band selector", "Level A", "Level B", "Decay time", "Band CV attenuverter". Level display percent; Pre-emphasis decibels; Decay ms/s per §7.

## 7. Ports (IDs are build contract)

Inputs in tab order: Morph CV 0, Freeze CV 1, All 2, Odd 3, Even 4, Band CV 5. `INPUTS_LEN = 6`. Outputs: All 0, Odd 1, Even 2, Envelope Follower 3. `OUTPUTS_LEN = 4`.

Names (exact): "All input", "Odd input", "Even input", "Band CV input (selected band)", "All output", "Odd output", "Even output", "Envelope follower output".

## 8. DSP (locked model)

Per sample, all inputs sanitised (`isfinite` → 0) and clamped ±10 V; parameters sanitised/clamped per §6.

1. **Band input:** `allIn + (band odd-indexed (1-based odd bands 1,3,…15) ? oddIn : evenIn)`, each term 0 when unpatched. Band index parity: bands 1,3,…,15 (indices 0,2,…,14) are Odd; bands 2,4,…,16 are Even.
2. **Filter:** RBJ constant-peak-gain bandpass at the §5 centre, Q=2, Direct Form II transposed state per band. Centre clamped to 0.45×sampleRate in coefficient computation only (highest centre 12500 Hz is unaffected at ≥28 kHz sample rates; at lower rates it is clamped safely).
3. **Envelope follower tap (pre-VCA, locked):** tap = filter output. If not frozen: if `abs(tap) > env`, `env = abs(tap)` (fast attack); else `env += (1−exp(−dt/decaySec)) × (abs(tap) − env)` with the band's decay seconds. If frozen, env does not update.
4. **Freeze:** active level = Freeze switch On OR Freeze CV ≥1 V. On the rising edge of the combined active level, copy all `env` values into `frozenEnv` and hold them as the follower values while active (env states themselves are also held — followers do not update, §8.3). On release, followers resume from the frozen values.
5. **Synthesis level per band:**
   - Manual: `base = (1−m)×levelA + m×levelB`, where `m = clamp(morphAmount + (morphCvConnected ? morphAtten×clamp(morphCv/10,−1,1) : 0), 0, 1)` (effective Morph snapshot for display).
   - Band CV: only the selected band receives it: `base += bandAttenStored[selected] × clamp(bandCv/10,−1,1)` when Band CV is connected, then clamp base 0–1. (Attenuator is the editor param of §6, stored per band via the editor apply pattern.)
   - Pre-emphasis tilt: `base ×= 10^((preDb × tilt_i)/20)`, `tilt_i = 2×(log2(f_i/50)/log2(250)) − 1` ∈ [−1,1].
   - Spectrum Transfer (when On, replaces manual+CV base before tilt): even-indexed bands take the follower value of the adjacent lower odd band; odd-indexed bands take the follower value of the adjacent higher even band; ends clamp inward (band 0 ← band 1, band 15 ← band 14). Follower values are normalised by /10 and clamped 0–1. Tilt then applies as above.
   - Final level clamped 0–4 (tilt can exceed unity at the top with positive pre-emphasis; output safety clamps below bound the result).
6. **Outputs:** band output = filterOut × level. All = clamp(sum all bands, ±10); Odd = clamp(sum odd bands, ±10); Even = clamp(sum even bands, ±10).
7. **Envelope Follower Output:** per the menu source (§10): Selected Band → `env[selected]`; Odd Sum → mean of odd bands' env values (0–10 V); Even Sum → mean of even bands. Clamped 0–10 V.

## 9. Stored band data and editor (locked)

- `dataToJson`: `{ "bands": [{a, b, decayPos, cvAtten} ×16], "envFollowSource": 0..2 }`. Positions normalised 0–1 (decay is the §6 log position); all fields type-checked/clamped on load.
- Editor sync/apply (suite pattern): Band Selector change syncs Level A/B, Decay, and Band CV Attenuverter params from stored band data; every sample they apply back into the selected band. Band Selector quantity speaks band number + centre Hz (§5).
- Defaults: every band A=B=1.0, decay position 0.5 (100 ms), cvAtten +1.

## 10. Envelope follower source menu (locked)

Context menu check items under the label "Envelope follower output": "Selected band" (default), "Odd sum", "Even sum". Stored in JSON (§9), restored on load (clamped 0–2), changed inside a `history::ModuleChange` action named "change envelope follower source". Reset returns it to Selected Band.

## 11. Defaults, reset, randomize (locked)

- New module: §9 band defaults, Morph 0, Morph attenuverter +1, Spectrum Transfer Off, Freeze Off, Pre-Emphasis 0 dB, Band selector 1, follower source Selected Band.
- `onReset`: Rack restores parameter defaults; module additionally resets stored bands to §9 defaults, clears all filter/envelope/freeze states (frozen cleared, freeze edge history cleared), band selector to 1, follower source to Selected.
- `onRandomize` (custom): randomize every band's A/B levels uniform 0–1 and decay positions uniform 0–1 (band CV attenuators unchanged), then base `Module::onRandomize` for global continuous params (Morph Amount always randomizes through base despite the stored-band pass). Spectrum Transfer, Freeze, Band Selector, Level A/B, Decay, and Band CV Attenuverter editor params have `randomizeEnabled=false` (editor params are overwritten by the stored-data pass + resync).

## 12. Factory presets (four, locked set)

Files in `presets/SGS312/*.vcvpreset` (params + bands data + follower source Selected). Common: Morph attenuverter +100%, decays 100 ms, band CV attenuators +1.

| Preset | Bands A/B levels (bands 1–16) | Globals |
|---|---|---|
| Flat EQ | A=B=100% all bands | Morph 0%, Transfer Off, Pre-Emphasis 0 dB |
| Vocal Formant | A: .15,.30,.55,.85,1,.90,.65,.45,.75,1,.85,.55,.35,.55,.30,.15 · B: .10,.20,.40,.65,.85,1,.95,.70,.50,.65,.90,1,.80,.50,.30,.15 | Morph 0% (A vowel; morph to B) |
| Telephone | A=B: 0,0,.10,.40,.80,1,1,1,1,1,.80,.40,.10,0,0,0 | Morph 0%, Transfer Off |
| Vocoder Ready | A=B=100% all bands | Transfer On, Pre-Emphasis +6 dB |

## 13. Package file structure and verification (build contract)

```
SGS312/
  Makefile
  plugin.json               (slug SGS312, name "SGS 312", brand Warrior Audio Labs, version 2.0.0, GPL-3.0-or-later)
  src/plugin.cpp
  src/SGS312.cpp            (module + widget per §§2–11)
  src/BandpassFilter.hpp    (shared RBJ bandpass from SGS 306/311, Rack-free)
  res/SGS312.svg            (420×380 panel per §2)
  presets/SGS312/*.vcvpreset (four files per §12)
```

Per `docs/Build-Checklist.md`, plus SGS 312-specific tests:

1. Centres: sine sweep peak for each band within ±5% of the §5 table; Q≈2 measured −3 dB bandwidth ratio.
2. Morph: levels at Morph 50% equal the A/B midpoint per band; Morph CV +5 V at +100% attenuator moves position by +0.5.
3. Transfer: with band inputs driven so only band 4's follower is hot, band 3 and 5 synthesis levels follow it (adjacent mapping trace); manual levels ignored while On.
4. Freeze: followers hold captured values while active despite input changes; release resumes decay from captured values.
5. Pre-emphasis: +12 dB raises the top band's effective level ×4 relative to centre tilt 0 at band 1 (tilt −1: ×0.25), verified via band output with DC-ish bandpassed signals.
6. Sums: All = Odd + Even sums (pre-clamp) on a driven test; follower source menu values match Selected/mean definitions.
7. Persistence: JSON round-trip of bands + source; corrupt values clamp (levels 0–1, decayPos 0–1, source 0–2).
8. Static: 10 params / 6 inputs / 4 outputs once each in §4 order; no duplicates; widgets inside 420×380.
9. Compile clean + `-Wall -Wextra` syntax clean. Owner VoiceOver/ear test at build-cycle end.

## 14. Clone decisions and deviations summary

- Band centre table and constant Q=2 (§5) are published clone choices; the hardware table was not extracted in the sources.
- Follower tap pre-VCA (§8) is the locked clone signal order avoiding transfer feedback; hardware tap arrangement is described differently in prose sources.
- Spectrum Transfer adjacent-band mapping and pre-emphasis tilt law (§8) are clone formalisations of the documented cross-coupling and smoothing behaviour.
- Comb-filter outputs of the Eurorack 296t variant are deliberately excluded (200e-style output set only), per the source specification's warning against mixing variant naming.

## 15. Acceptance criteria

Complete when implemented exactly as above, Build Checklist Gates 1–8 pass (including §13 tests), the four presets load, packaging/installation is hash-verified on go-ahead, and the plain-English completion report is delivered with owner runtime testing pending at build-cycle end.
