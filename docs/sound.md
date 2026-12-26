# Sound and music

nengine plays **sounds** (short effects: a jump, a door), **recorded music**
(songs that stream while they play) and **sequenced music** (songs made of
notes, played with instruments by the engine). The mixing is the same C code
on every platform, so a sound sounds the same on PC, Wii and 3DS.

| | Sounds | Recorded music | Sequenced music |
|---|---|---|---|
| Files | `assets/audio/sounds/<name>.wav` | `assets/audio/music/<name>.qoa` (or `.wav`) | `assets/audio/seq/<name>.nseq` + samples |
| Table | `tables/wav_table.h` | `tables/music_table.h` | `tables/music_table.h` |
| Editor | **Tools > Wavs** | **Tools > Music** | **Tools > Sound Editor** |
| Code | `Wav_Play(&pos, reverb, WAV_JUMP)` | `Music_Play("field", 1000)` | `Music_Play("field", 1000)` or `Audio_PlaySequence(...)` |
| In memory | the whole sound | streamed: about 120 KB, however long the song | the notes and the instruments' samples |

The mix runs at 32000 Hz in stereo. Up to 24 engine sounds play at once,
counting recorded music as one; sequenced music has 32 notes of its own. When
more start, the quietest one makes room.

## The 8-bit set that comes with every project

A new project gets the engine's own 8-bit sounds, made by
`tools/make_chip_sounds.py` (computed, nothing recorded). They are free to
use in any game, sold or not, with no credit needed (CC0). Change them or
delete them as you like.

| Where | What |
|---|---|
| `assets/audio/sounds/` | Sound effects, already in `tables/wav_table.h`: `WAV_JUMP`, `WAV_COIN`, `WAV_SELECT`, `WAV_CONFIRM`, `WAV_CANCEL`, `WAV_SHOOT`, `WAV_POWERUP`, `WAV_HURT`, `WAV_EXPLOSION`, `WAV_THUD` |
| `assets/audio/samples/chip/` | Instruments for the Sound Editor: `square_50`, `square_25`, `square_12`, `triangle`, `saw`, `noise`, `noise_metal` (looping, base note C4) and drums: `kick`, `snare`, `hat_closed`, `hat_open`, `tom`, `crash` |
| `assets/audio/songs/chip_demo.nsong` | A demo song with lead, arpeggio, bass and drums: open it in **Tools > Sound Editor** to see how it is made |
| `tables/music_table.h` | `chip_demo`: `Music_Play("chip_demo", 0)`, or pick it in a scene header |

The drums are on General MIDI keys (kick 36, snare 38, closed hat 42, tom 45,
open hat 46, crash 49), so a MIDI drum track plays on the demo's drum
instrument as it is.

To make them again, or into another project:
`python3 tools/make_chip_sounds.py <project>/assets` (the song's `.nseq` is
made when you open it in the Sound Editor and press Save).

## Sounds

### Adding sounds: Tools > Wavs

1. **Import...** and pick one or more `wav`, `mp3` or `ogg` files. Each becomes
   `assets/audio/sounds/<name>.wav` and a line in the table:
   ```c
   DEFINE_WAV(WAV_JUMP, jump, 1.0f, WAV_ONCE)
   //         ID        file  volume WAV_ONCE or WAV_LOOP
   ```
2. Before you import, pick:
   - **Mono:** half the memory. Sounds in the world are placed left and right
     by where they are anyway, so most sounds should be mono.
   - **Rate:** 32000 Hz is full quality (what the game mixes at). 22050 and
     16000 are smaller and duller. Fine for footsteps and clicks.
3. In the list: **Play** to hear it, the volume, **Loop** (plays until stopped),
   and **Copy**, which copies the line of code that plays it.
4. **Room** (at the bottom): how the reverb sounds. Small room or big hall,
   bright or dull.

Keep sounds short and small. The Wii and 3DS have little memory, and every
sound is loaded whole.

### Playing sounds

```c
#include "wav.h" // at the top of the actor's file

Wav_Play(&this->actor.world.pos, 0.0f, WAV_JUMP);   // at the actor, no reverb
Wav_Play(NULL, 0.5f, WAV_MENU_OPEN);                // everywhere (menus), some reverb
Wav_PlayEx(&this->actor.world.pos, 0.2f, WAV_STEP, 0.8f, 1.1f); // volume 0.8, pitch 1.1
Wav_Stop(WAV_ENGINE_HUM);                           // every voice of it
if (!Wav_IsPlaying(WAV_ENGINE_HUM)) { ... }
Wav_Preload(WAV_BOSS_ROAR);                         // load now, so the first play has no hitch
```

- **Position:** a sound with a position gets quieter with distance and is
  heard left or right of the camera. It follows the position while it plays,
  so pass the actor's own `&this->actor.world.pos`. When the actor is removed,
  its sounds stop by themselves.
- **Reverb:** 0 is dry, 1 is all room. Use it for caves and halls.
- **Pitch:** 1 is as recorded, 2 is an octave up. A small random pitch
  (0.95 to 1.05) makes repeated sounds less tiring.

The room for the reverb can also be set from code:
`Audio_SetReverb(room, damping)`, where room is 0 (small) to 1 (big hall) and
damping is 0 (bright) to 1 (dull).

### Without the table

For quick tests, a sound can be played by its file name, without a table entry:

```c
#include "audio.h"
Sound_Play("jump");                     // assets/audio/sounds/jump.wav, everywhere
Sound_PlayAt("door", &this->actor.world.pos);
```

The table is better for a real game: a typo gives a build error instead of
silence.

### Loops inside a sound

A `.wav` with a loop in its `smpl` chunk (most sound editors write one, such
as Audacity with a loop set) plays its start once and then repeats the loop
part, for an engine sound that starts up and then hums.

## Music

### Adding songs: Tools > Music

1. **Import...** and pick `mp3`, `wav` or `ogg` files. Each becomes
   `assets/audio/music/<name>.qoa` and a line in `tables/music_table.h`:
   ```c
   DEFINE_MUSIC(field, "Field")   // the file's name, the title
   ```
   QOA is about five times smaller than a wav. The game reads it bit by bit
   while it plays, so a long song costs no more memory than a short one.
   Importing again with the same name replaces the song.
2. **Mono** halves the size, but music usually sounds best in stereo.
   **32000 Hz** is full quality and **22050 Hz** is smaller.
3. In the list:
   - **Play** previews it.
   - **Title** is what the music player shows.
   - **Loop from** is where the song goes back to when it ends, in seconds.
     0 loops the whole song. Use it for a song with an intro: set it to where
     the intro ends.
   - **^ v** change the order, and **X** takes it out of the table (the file stays).

### Music per scene

In the editor, a scene header picks its music: **Scene Header > Music**.

- **Keep what plays:** what plays goes on (silence if nothing plays).
- **A song:** plays it. If that song is already playing (from the last
  scene), it goes on without starting over.
- **Silence:** stops the music.

### Music from code

```c
#include "music.h"

Music_Play("boss", 500);       // fade in over 500 ms; the same song already playing goes on
Music_Restart("boss");         // from the start, even if it plays
Music_Stop(2000);              // fade out over 2 seconds
if (Music_IsPlaying()) { ... }
const char* now = Music_Current(); // the file name, or NULL
```

### The music player

Debug builds have a music player that plays any song in the table: **F7** on
PC, **L + R + Right** on Wii and 3DS. Enter plays, Backspace stops.

## Sequenced music

A sequenced song is notes, not a recording: the engine plays them with
instruments made of short `.wav` samples. It is small (a song is a few KB plus
its samples), and the game can change it while it plays: quiet a track, speed
it up, play a melody of its own with the song's instruments.

### Tools > Sound Editor

The window has the sounds on the left and the song on the right.

**Samples** (left, second tab):

1. **Import wav...** (or drop `.wav` files on the window). Each becomes a 16-bit
   mono wav in `assets/audio/samples/`. With **as instrument** on, each also
   becomes an instrument at once.
2. Click a sample to see it. **>** plays it. **Loop** with a start and an end
   makes it keep sounding while a note is held (strings, organs, pads);
   **Apply loop** writes the loop into the wav.

**Instruments** (left, first tab):

- **+ from sample**: the sample selected under Samples.
- **+ from .sf2...**: an instrument from a SoundFont 2 file (or drop the `.sf2`
  on the window). Pick a preset from the list: its samples are copied to
  `assets/audio/samples/<font>/`, with its key zones, tuning and envelope.
  Drum kits (bank 128) work too: each drum is a zone.
- **normal / low / high**: the sample, and two more for the low and high
  notes (a key split: a sample sounds best near the note it was recorded at).
  The **base note** is the note the sample sounds at as recorded. An
  instrument from a soundfont shows its zones instead.
- **Play the whole sample**: the sound plays to its end, however short the
  note (drums, effects). Off: it stops with the **release** when the note ends.
- **attack / decay / sustain / release**: how a note rises, falls to the
  level it holds, and dies away.

**Keys** (bottom left): play the selected instrument with the computer keys.
`Z S X D C V ...` is one octave, `Q 2 W 3 E ...` the one above, `[ ]` change
the octave. Click the piano to play it with the mouse.

**Song** (right):

- **Tracks**: up to 16, each with its instrument, volume, pan, **M**ute and
  **S**olo. A track is a channel in code (the first track is channel 0).
- **Import MIDI...** (or drop a `.mid`): the file's notes go into the selected
  track (all its channels together), with volume, pan, pedal and pitch bend.
  Notes keep their own length, so they can overlap. **oct** moves the next
  import up or down. MIDI note 60 is C4 here, which some programs (Ableton)
  call C3.
- **The time line** shows every track's notes. Click a note to select it.
- **Commands**: the selected track as a list. **+Note**, **+Rest**,
  **+Instrument**, **+Volume**, **+Pan**, **+Transpose**, **+Vibrato**,
  **+Bend**, **+Tempo** and **+Loop** (repeats what is between Loop Start and
  Loop End). A note can be a chord of up to 4 notes. **len** is how long the
  step is (1/4 = a beat), **hold** how much of it the key is held.
  Turn on **Write with keys** to add a note for each key you play.
- **Play** (Space) plays the song, and changes are heard at once. Right-click
  a command for **Play from here**. **Loop** makes the song start again when
  it ends.

**Save** (Cmd+S) writes `assets/audio/songs/<name>.nsong` (the song, for the
editor) and `assets/audio/seq/<name>.nseq` (what the game plays). Cmd+Z undoes.

### Playing songs in the game

A saved song is music like any other: add it in **Tools > Music** (it is in the
list under the table) and pick it in a scene header, or play it from code:

```c
#include "music.h"
Music_Play("field", 1000);   // on the music player (player 0)
```

Four players can play songs at once. For more control, play them yourself:

```c
#include "sequence.h"

Audio_PlaySequence(SEQ_PLAYER_FANFARE, "item_get");   // on top of the music
Audio_PlaySequenceFadeIn(SEQ_PLAYER_MUSIC, "cave", 2000);
Audio_FadeOutSequence(SEQ_PLAYER_MUSIC, 1000);
if (!Audio_IsSequencePlaying(SEQ_PLAYER_FANFARE)) { ... }

Audio_SetChannelVolume(SEQ_PLAYER_MUSIC, 3, 0.0f);    // track 4 quiet (drums in when the boss appears...)
Audio_SetChannelVolume(SEQ_PLAYER_MUSIC, 3, 1.0f);
Audio_SetSequenceTempo(SEQ_PLAYER_MUSIC, 1.25f);      // a quarter faster (time running out)
Audio_SetSequenceVolume(SEQ_PLAYER_MUSIC, 0.5f);
u32 tick = Audio_GetSequenceTick(SEQ_PLAYER_MUSIC);   // where it is: 48 ticks a beat

// a melody of your own with the song's instruments (60 = C4)
int note = Seq_NoteOn(SEQ_PLAYER_MUSIC, 2, 64, 100);  // instrument 2, E4, velocity 100
Seq_NoteOff(note);
```

### Your own sound system (audio packs)

A game can also bring a whole sound system of its own as an **audio pack**
(`include/audio_pack.h`), mixed under the engine's sounds:

```c
const AudioPack* Game_AudioPack(void) { return &sMyPack; }
```

The pack gets the audio thread (`mix`), a frame update, and the first answer
to `Music_Play`. A song the pack does not know falls back to the engine's
songs. Its own versions of the `Audio_...Sequence` functions replace the
engine's, and `.cpp` files in an `editor` folder inside the pack's folder
replace the Sound Editor window. No pack comes with the engine.

## Testing and limits

- **The stats overlay** (debug builds) shows the mix's CPU use, voices,
  memory and stream underruns: **L + R + Start** on Wii and 3DS, **F4** on PC.
- **Status:** sounds, reverb, streamed music and sequenced music are tested
  on PC (sequences also in an automatic test: pitch, rests, chords, loops,
  fades, soundfont import). On the Wii and 3DS they build, but they have not
  been listened to on real hardware yet. The Sound Editor window itself has
  not been tried by hand since it moved into the engine.
