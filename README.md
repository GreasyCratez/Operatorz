# GreasyCratez Operatorz 0.2.7

![Operatorz](docs/screenshots/operatorz.png)

Standalone instrument • two six-operator FM synthesizers under one keyboard • reads old .syx voice files

In 1983 there was one FM synthesizer above all the others: a stage flagship that put **two** complete six-operator machines under one
keyboard, with a display for every setting. Operatorz has that whole control set, on twelve pages of data-entry sliders and green liquid-crystal read-outs, and then goes on.

## The flagship's settings, all of them

- **Two channels, A and B.** Play one, both on every key (**Dual**, with detune), or one each side of a **Split**. A Balance knob between them.
- **Six operators a channel, 32 algorithms, feedback.** The picture on the ALGORITHM page shows who bends whom.
- **Every operator:** ratio or fixed frequency (coarse, fine, detune), level, velocity, amp mod, a four-rate four-level envelope, rate
  scaling, and keyboard level scaling with a break point, two depths and four curves.
- **LFO** with six waves, delay, key sync, pitch and amp depth; a **pitch envelope**; oscillator sync; transpose.
- **Performance settings per channel:** mod wheel, foot pedal, breath and key pressure, each with a range and a destination (pitch, amp,
  EG bias); pitch bend range and step; portamento (retain, follow, fingered, full time; smooth or in steps); output level; sustain.
- **Key touch:** press one held key harder and each operator of that note rises by its own amount.
- **MIDI source for each channel**, key shift, master tune.

## What we added

- **Link.** Channel B stops being a second synth and plays *into* channel A's operators: twelve operators for one note.
- **Eight waves for every operator**, not only the sine.
- **A filter for each channel** (low 12, low 24, band, high) with its own envelope, velocity, LFO, key follow and pressure.
- **Stack**: up to four copies of a voice, detuned and spread across the stereo field, and a pan for each channel.
- **Twice the polyphony:** 32 notes with one channel, 16 with both.
- **Bright, Attack, Decay, Release**: four knobs that move all twelve operators at once.
- **Converter**: Clean, 12 Bit or 8 Bit. **Engine**: Classic or Fine 2x (twice the sample rate inside, for cleaner high notes).
- **Mutate** rolls variations of a voice by as much as you ask, **Go Back** undoes it. Also copy A to B, swap A and B, copy an operator, init.
- **Chorus, tempo delay, reverb, drive and tone** after both channels.
- **MPE**: every note its own bend, press and slide. Press and Slide have destinations of their own (MPE button on page TOUCH).
- **Live lamps** for what each of the twelve operators is playing.

## Your old voice files

Operatorz reads **.syx voice files**: the 32-voice banks that six-operator FM synths of the 1980s send, thousands of which are in circulation.
Banks without a header, banks cut short and single voices load too. Four-operator banks do not, and the page says so.

**Any folder:** open page **FILES** (F1). Tap a drive, then folders, then a `.syx` or `.sysex` file, and press **LOAD** (or tap the file again).
Its first voice loads into the channel you picked with **A | B**; the other voices are on page VOICES.
**UP** goes back one folder, **<** and **>** show the other names.

**A file for each channel:** press **A** and load a file, then press **B** and load another. Each channel keeps its own bank and voice, and Bank and
Voice show those of the channel you picked. If the channel was off, Key Mode goes to **Dual** so that both play. The song remembers both files.

**Or the plugin's own folder:** put the files in `Content/Banks`. They appear on the Voice Bank knob. Updating the plugin replaces that folder, so keep a copy of your files.

**Or a fixed folder**, to have your banks on the Voice Bank knob from the start:

1. On an MPC drive (a USB stick, an SD card, the SSD), make a folder named **`Operatorz Voices`** at the top and put your `.syx` or `.sysex` files in it. Folders
   inside it are fine.
2. Turn **Voice Bank** on page VOICES past House II. The bank's 32 voices appear as 32 keys: tap one and it loads into the channel you picked
   with **A | B**.

Files are looked for when the plugin loads; after adding some, turn Voice Bank back to House I and it looks again. The settings are saved in your song, so the song does not need the file again.
Single-voice files work too. No voices from other makers are included: the 64 house voices are our own. Check that you may use the
files you find.

## Status (honest)

- **0.2.7**: finds .syx files in a `Banks` folder in the plugin folder. Tested on the MPC Key 61 (MPC OS 3.11.0.12).
- **0.2.6**: factory preset volumes evened out, so this plugin matches the other GreasyCratez instruments. Saved projects keep their volume.
- **0.2.5 was tested on an MPC Key 61** (MPC OS 3.11.0.12), 2026-12-28. Not tried on a 64-bit MPC. The measurements below were made on a PC.
- PC measurements (`python tools/probe.py`): pitch within 0.1 cent; all 32 algorithms match a separate high-precision calculation; no clicks
  when voices, programs or algorithms change; damaged voice files are refused; hundreds of random settings without a bad sample or a hanging note.
- **Processor:** 32 voices (192 operators) took about 3.1 % of one PC core in Classic and 4.8 % in Fine 2x. There is no MPC figure yet. If a 32-bit
  MPC (Live, One, X, Force) struggles, lower Voices or use Classic.
- **No original instrument was measured by us.** The laws follow published descriptions and measurements, with our own reading where those are silent. An old voice should sound very close, but not bit for bit the same.
- Cartridge voices are read, not written: Operatorz does not save or send .syx files. Save your sounds as MPC presets.
- It is an **instrument**, so it does not run on the MPC Sample.

## Pages

Every page is laid out in columns of four, top to bottom, like the MPC's Q-Links. Press a function key again for its next page.

| Key | Pages |
|---|---|
| F1 | **OPERATORZ** (both channels at a glance), **VOICES** (32 names to tap), **FILES** (file browser) |
| F2 | **ALGORITHM**, **OPERATOR**, **ENVELOPE**, **MIX** (all six operators side by side) |
| F3 | **LFO** (and pitch envelope), **FILTER** (and stack) |
| F4 | **TOUCH**, **CONTROL** (wheel, foot, breath, bend, portamento), **MPE** |
| F5 | **FX** |
| F6 | **SETUP** (split key, engine, tools) |

The voice pages edit one channel and one operator at a time. The lamps in the header, **A | B** and **1 to 6**, say which; tap to change.

**Start here:** pick the program *Twin Tines*, hold a chord and turn **Bright**. Then go to ALGORITHM and switch operators off one by one.

## Programs (65)

The last one, **Init**, is both channels on the plain starting voice with chorus and reverb off.

Twin Tines, Both Pianos, Suitcase Reed, Quills And Silk, Brass In Two, Bowed Quartet, Vowel Choir, Air And Reed, Sunday Bars, Bell Tower, Rosewood
Room, Solid And Slap, Split Trio, Split Quartet, Split Brass, Split Night, Twelve Deep, Twelve Tines, Twelve Metal, Linked Bass, Linked Voices,
Linked Reeds, Linked Bells, Linked Growl, Glass Horizon, Slow Weather, Tide Machine, Metal Weather, Choir Of Glass, Warm Machines, First Frost, Long
Shadow, Green Wire, Coil Room, Fretless Night, Rubber Room, Slap Machine, Eight Bit Low, Torn Duo, Whistle Post, Vox Solo, Rave Yard, Party Of Two, Hit
The Hall, Village Bronze, Oil And Bells, Thumbs And Toys, Night Lullaby, Crown Of Metal, Harp In Mist, Nylon And Bow, Twelve Strings, Drone Garden, Funk
Pair, Harmonica Road, Wood And Skin, Drum Corner, Kettle Hall, Robot Choir, Dust On Disk, Pressed Brass, Pressed Bow, Glide Giants, The Flagship.

Each uses two of the 64 single voices in the banks House I and House II. They are matched in loudness; short, percussive ones measure up to 7 dB lower.

## Install

1. Copy the folder `GreasyCratez - VST - Operatorz` into `VST2 Plugins` at the top of an MPC drive.
2. The MPC needs **MPC OS 3.10.1 or later**, with **Preferences → Enhancements (Beta) → Enable Enhancements** and **External Plugin Support** switched on.

## Build

```bash
python tools/build_all.py
```

Needs the MPC Plugin SDK two folders up (or `MPC_SDK`), Python with Pillow and NumPy, and zig. Blender is only needed to bake the panels again
(`tools/panel_paint.py`, then `tools/render_plates.py`).

## Changes

- **0.2.5** (2026-12-28): channels A and B each keep their own voice file, bank and voice. A file opened for one channel no longer switches the
  other one off: Key Mode goes to Dual. A song remembers both files.
- **0.2.4** (2026-12-28): a new program, **Init** (number 65), gives a plain starting voice. The file browser opens folders correctly.
- **0.2.3** (2026-12-28): more voice files load: banks without a header, banks cut short, single voices saved from MIDI files. A voice opened for a
  channel that is switched off can now be heard. The page says how many more voices the file has, and why a file cannot load.
- **0.2.2** (2026-12-27): a LOAD key on page FILES. The page says which file is picked and what was loaded.
- **0.2.1** (2026-12-25): a FILES page opens voice banks from any folder on any drive.
- **0.2.1** (2026-12-25): voice banks named `.sysex` are found too, not only `.syx`.
- **0.2.0** (2026-12-25): first public release.

## Contact

Found a bug? Open an issue here with the plugin version, your MPC model and MPC OS version.
Anything else: [support@greasy.wtf](mailto:support@greasy.wtf). New releases and announcements:
[Discord](https://greasy.wtf/discord). Made something with it? We love being tagged:
[X @GreasyCratez](https://x.com/GreasyCratez) · [Instagram @greasy.wtf](https://instagram.com/greasy.wtf) ·
[Reddit u/GreasyCratez](https://www.reddit.com/user/GreasyCratez/),
or post it in #show-and-tell on [Discord](https://greasy.wtf/discord).
All GreasyCratez plugins: [greasy.wtf/cratez](https://greasy.wtf/cratez) and [mpcplug.com](https://mpcplug.com).
The plugins are free. [Leave a tip](https://ko-fi.com/greazy).

## Licence

MIT, Copyright (c) 2026 GreasyCratez. All code, pictures, voices and programs are our own. Fonts: Barlow Semi Condensed and Titillium Web (SIL Open Font
License, texts in `tools/fonts`). Not connected to or endorsed by any maker of synthesizers.
