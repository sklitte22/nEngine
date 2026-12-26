/* The game's sounds: DEFINE_WAV(ID, file, volume, WAV_ONCE / WAV_LOOP),
 * file = assets/audio/sounds/<file>.wav. Play one: Wav_Play(&pos, reverb, WAV_JUMP) (wav.h).
 * Edit it in the editor: Tools > Wavs. The ones below are the engine's 8-bit
 * set (tools/make_chip_sounds.py): free to use, change or remove. */
DEFINE_WAV(WAV_JUMP, jump, 1.0f, WAV_ONCE)
DEFINE_WAV(WAV_COIN, coin, 1.0f, WAV_ONCE)
DEFINE_WAV(WAV_SELECT, select, 1.0f, WAV_ONCE)
DEFINE_WAV(WAV_CONFIRM, confirm, 1.0f, WAV_ONCE)
DEFINE_WAV(WAV_CANCEL, cancel, 1.0f, WAV_ONCE)
DEFINE_WAV(WAV_SHOOT, shoot, 1.0f, WAV_ONCE)
DEFINE_WAV(WAV_POWERUP, powerup, 1.0f, WAV_ONCE)
DEFINE_WAV(WAV_HURT, hurt, 1.0f, WAV_ONCE)
DEFINE_WAV(WAV_EXPLOSION, explosion, 1.0f, WAV_ONCE)
DEFINE_WAV(WAV_THUD, thud, 1.0f, WAV_ONCE)
