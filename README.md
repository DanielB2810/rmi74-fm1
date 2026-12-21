# RMI-74 for the M-VAVE FM-1

A harmonic synthesizer inspired by the 1974 RMI Harmonic Synthesizer, on
[fm1-base](https://github.com/charlesvestal/fm1-base) and [felucca-bsp](https://github.com/hugelton/felucca-bsp).
Unofficial: not made or endorsed by RMI, Allen Organ, Electro-Harmonix or M-VAVE.

**Status: feature complete, tested in the simulator only. Not yet tested on a real FM-1.**
Custom firmware is installed at your own risk.

## Sound

Two digital generators of 16 harmonics with five stacking presets each (8 or 10 bit, no interpolation), sync,
FM, AM, white or pink noise, stepped noise modulation, amplifier and filter ADSR, LFO, glide, a 4-pole filter that
morphs from low-pass over band-pass to high-pass, and a flanger. Monophonic; with the split active there is one
voice for the arpeggiator (generator 1) and one for the keys (generator 2). Audio runs at 44.1 kHz.

## Controls

| Control | Function |
|---|---|
| Keys | play; legato notes glide |
| SELECT | choose the panel page |
| K1 to K4 | the four knobs of that page |
| ALGO | filter cutoff, from any panel page |
| PRESET | load slot 1 to 8 (unsaved changes are lost; `*` marks them) |
| SAVE, PRESET, SAVE | store in the chosen slot; HOME cancels |
| GLO | edit generator 1 or 2 |
| FX / SEL / ENV / LFO / EDIT | Clarinet / Flute / Horn / Reed / Pulse on or off |
| ARP | arpeggiator on/off |
| SEQ | Hold (latch) on/off |
| PLAY | flanger on/off |
| REC | put the factory OXY4 SOLO LEAD in the edit buffer |
| HOME | flanger page and back |
| OCT- / OCT+ | octave |

### Panel pages

| Page | K1 | K2 | K3 | K4 |
|---|---|---|---|---|
| Harmonics | harmonic | level | generator volume | bits |
| Generator 2 | semitones (±24) | detune (±50 cent) | sync | volume |
| Cross mod | FM | AM | FM envelope | pitch envelope |
| Noise | level | white/pink | noise mod depth | noise mod rate |
| Filter | cutoff | resonance | envelope amount | LP to BP to HP |
| Amp envelope | attack | decay | sustain | release |
| Filter envelope | attack | decay | sustain | release |
| LFO | rate | vibrato | filter sweep | tremolo |
| Glide and bite | glide | legato | bite decay | |
| Arpeggiator | on | Up/Random | rate | hold |
| Split and clock | split | split note | clock auto/internal | |

Sync, FM and AM link the two generators, so they are off while the split is active. Both voices share the filter.

**Flanger page:** K1 speed, K2 depth, K3 edge (feedback), K4 sweep or still, PLAY on/bypass.

## Arpeggiator and split

- Split on (default): with ARP on, keys below the split note (C4) make the arpeggio on generator 1, keys from the
  split note up play generator 2. Split off: all keys feed the arpeggio and it drives both generators.
- Hold keeps the chord after release; the next chord replaces it.
- Internal rate: 1 to 25 steps a second.
- Clock AUTO follows MIDI Clock when it arrives. The rate knob then picks 1/4, 1/8, 1/8 triplet or 1/16.
  Start restarts the pattern, Stop halts it. Without clock for half a second the internal rate takes over.

## Patch slots

| Slot | Factory sound |
|---|---|
| 1 | OXY4 SOLO LEAD |
| 2 | BUBBLE ARP (arpeggiator and Hold on) |
| 3 | HOLLOW BRASS |
| 4 | 1974 ORGAN |
| 5 to 8 | start sound |

The factory sounds are new designs for this firmware, not original RMI settings. A patch holds the whole sound,
the arpeggiator and the flanger. Slots are written to flash only by SAVE (the sound stops for a moment).
fm1-base handles both flash chips found in the FM-1 (JEDEC 856014 and B36014).
Settings saved by an earlier build of this firmware are replaced by the factory sounds.

## MIDI

In (USB and TRS): Note On/Off, Pitch Bend (±2 semitones), Clock, Start, Continue, Stop, All Notes Off.
Out (USB only): the notes of the keys. The FM-1 has no MIDI out jack.

## Update and recovery

- Normal update: with the FM-1 running and connected over USB, use the FM-1 Firmware Hub's installer.
  It can also put M-VAVE's own firmware back.
- Firmware does not start: after two failed starts it opens SAFE MODE; press PLAY to retry.
- Hold **REC** while switching on: update mode. With m-bootloader installed, the web installer reaches it.
  Without it, this is the chip's own update mode, which needs felucca-bsp's `tools/fm1_rescue.sh` (macOS).

## Build and test

Every push to `main` runs `make test` and builds the package (Actions tab, artifact `packages`). A tag such as
`v1.0` also creates a release with `rmi74-1.0.fwsc` and `SHA256SUMS`.

On your own computer (Python 3.11+, Pillow, a C compiler):

    make test       # engine tests and a scripted run in the simulator
    make firmware   # also needs JieLi's toolchain and SDK files: see fm1-base

## Before publishing on the Firmware Hub

1. Replace `YOUR NAME` and `YOUR-USER` in `app/fm1.toml`, `app/words.tsv` and `fmhub.json`.
2. Check that identity `FM-1_974` is free, on thefirmwarehub.com.
3. Test on a real FM-1: install from stock and from another firmware, then install another one again.

## Roadmap

All planned features are built. Open:

- testing on real hardware: sound, CPU load, key feel, flash saving, MIDI clock from real devices
- tuning the factory sounds and harmonic presets by ear

## Licence

MPL-2.0 (see LICENSE). The package includes felucca-bsp's and fm1-base's code under their own licences.
