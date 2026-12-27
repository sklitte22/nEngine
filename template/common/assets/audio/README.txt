The sounds in this folder are nengine's own 8-bit set, computed by
tools/make_chip_sounds.py in the engine (nothing recorded or copied).
They are free to use in any game, sold or not, changed or not, with no
credit needed (CC0 1.0: https://creativecommons.org/publicdomain/zero/1.0/).

  samples/chip/   instruments for the Sound Editor: square_50 / _25 / _12,
                  triangle, saw, noise, noise_metal (looping, base note C4)
                  and drums: kick, snare, hat_closed, hat_open, tom, crash
  sounds/         sound effects (tables/wav_table.h): jump, coin, select,
                  confirm, cancel, shoot, powerup, hurt, explosion, thud

  songs/demo_01.nsong   a demo song made with these instruments: open it in
                        Tools > Sound Editor to see how it is made
  seq/demo_01.nseq      ... what the game plays: Music_Play("demo_01", 0)

Your own songs: Tools > Sound Editor saves them in songs/<name>.nsong and
seq/<name>.nseq (what the game plays); list them in tables/music_table.h.
demo_01 is free to use like the sounds (CC0), or to delete.
