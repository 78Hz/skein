# SKEIN

A raw scanned-synthesis MPE synth for the M-VAVE FM-1. Six voices.

Each note is a simulated string of 64 weights, read from end to end at the note's pitch. The string moves fast enough that its motion is heard as partials *between* the note's harmonics. There is no filter and no effect.

| On the Osmose | Does |
| --- | --- |
| Strike | plucks the string |
| Press | bows it |
| Push deep (CC74) | what the HAND page says |
| Bend | pitch |

A keyboard without pressure bows with its mod wheel. The FM-1's own keys pluck with velocity and bow with pressure (the lower 20 keys).

## Pages

| Page | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| STRING | TENSION: how fast it moves | UNEVEN: stiffness varies along it | HARDEN: stiffens when pushed far | LOSS: how fast it dies |
| TOUCH | STRIKE | BOW | POINT: where it is touched | WIDTH |
| SCAN | PATH: straight, return, skip, weave | EDGE: smooth to stairs | SPREAD: stereo | LEVEL |
| HAND | press > tension | deep > tension | deep > leash | deep > point |
| TUNE | TRACK | LEASH | RELEASE | FINE: 49 cents either way |
| SETUP | KEYS VEL: the FM-1's keys | MIDI VEL: the Osmose | PAPER: ink or smoked | USB: device or host |

## Tuning

The reading speed sets the pitch, in equal temperament at A = 440 Hz. The string's own motion is free, unless you ask:

- **TRACK** makes the string's time run with the note. At 0 it moves at the same speed on every key, so the clang changes across the keyboard. At 99 it moves twice as fast an octave up, so the clang keeps its intervals. The two meet at A2, where TRACK changes nothing.
- **LEASH** ties every weight to its place by a spring of its own, tuned to the note, while the string's tension lets go. It adds nothing to the sound. On the way up it rests at 1/4, 1/3, 1/2 and 2/3 of the note, then reaches the note itself, where every partial is a harmonic.

| Control | Does |
| --- | --- |
| SEL, SELECT | next page |
| HOME | the first page |
| ALGORITHM | LEASH, from any page |
| PRESET | twelve factory sounds, then yours |
| SAVE | keeps an edited sound in the next of twelve user places, and starts with the sound shown. On SETUP: the settings alone |
| GLO | USB port: device or host |
| PLAY | all notes off |
| OCT-, OCT+ | the FM-1's own keys |

The screen is a chart recorder. What the string does is drawn in ink; what acts on it or measures it is the red needle. SMOKED is the dark version, after the smoke-blackened paper of early seismographs.

The velocity curves are SOFTER, SOFT, LINEAR, HARD, HARDER, S-CURVE and FIXED (100).

LOAD is the audio processor's share of its time. Over 90 %, SKEIN drops a voice, down to three, and shows V and the number left. A power cycle brings them back. TRACK costs the most, on high notes: they take shorter steps.

MPE: lower zone, 48 semitones of bend unless the controller sets its own, MPE+ (CC87) supported.

SKEIN keeps its sounds at 0xB0000 in the flash, away from those of KIST, MASQUE and GARDENIA.

## Build and test

Every push tests it and builds `skein.fwsc` (the run's `firmware` artifact). Take a whole-flash backup before the first install.

For the simulator: `sh get_base.sh`, `python3 fm1-base/tools/build.py . --host`, `build/host/skein_host tests/host/basic.txt build/host`.

MPL-2.0, as fm1-base. Scanned synthesis: Verplank, Mathews and Shaw, 1999.
