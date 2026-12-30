# SKEIN

A raw scanned-synthesis MPE synth for the M-VAVE FM-1. Six voices.

Each note is a simulated string, read from end to end at the note's pitch. The string moves fast enough that its motion is heard as partials *between* the note's harmonics. There is no filter. LEASH is the one control that pulls the sound into tune.

| On the Osmose | Does |
| --- | --- |
| Strike | plucks the string |
| Press | bows it |
| Push deep (CC74) | what the HAND page says; on most sounds it snaps the clang into a clear note |
| Bend | pitch |

A keyboard without pressure bows with its mod wheel. The FM-1's own keys pluck with velocity and bow with pressure (the lower 20 keys).

## Pages

| Page | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| STRING | TENSION: how fast it moves | UNEVEN: stiffness varies along it | HARDEN: stiffens when pushed far | LOSS: how fast it dies |
| TOUCH | STRIKE | BOW | POINT: where it is touched | WIDTH |
| SCAN | PATH: straight, return, skip, weave | EDGE: smooth to stairs | SPREAD: stereo | LEASH: wild to in tune |
| HAND | press > tension | deep > tension | deep > leash | deep > point |
| SPACE | ROOM | DECAY | RELEASE | LEVEL |

| Control | Does |
| --- | --- |
| SEL, SELECT | next page |
| HOME | the first page |
| ALGORITHM | LEASH, from any page |
| PRESET | twelve factory sounds, then yours |
| SAVE | keeps an edited sound in the next of twelve user places, and starts with the sound shown |
| GLO | USB port: device or host (kept by SAVE) |
| PLAY | all notes off |
| OCT-, OCT+ | the FM-1's own keys |

LOAD is the audio processor's share of its time. Over 90 %, SKEIN drops a voice, down to three, and shows V and the number left. A power cycle brings them back.

MPE: lower zone, 48 semitones of bend unless the controller sets its own, MPE+ (CC87) supported.

SKEIN keeps its sounds at 0xB0000 in the flash, away from those of KIST, MASQUE and GARDENIA.

## Build and test

Every push tests it and builds `skein.fwsc` (the run's `firmware` artifact). Take a whole-flash backup before the first install.

For the simulator: `sh get_base.sh`, `python3 fm1-base/tools/build.py . --host`, `build/host/skein_host tests/host/basic.txt build/host`.

MPL-2.0, as fm1-base. Scanned synthesis: Verplank, Mathews and Shaw, 1999.
