#ifndef ANIMATION_H
#define ANIMATION_H

#include "types.h"

struct nSkeleton;
struct Player;
struct PlayState;

/*
 * An animation clip as it is kept in memory (Anim_Load). The .nanm file has a
 * key for every bone on every frame, with position, rotation and scale; most of
 * that never changes (only the root moves, scale stays 1). So each bone's
 * channels are kept one of two ways:
 *   - animated: one value per frame (frame_count values)
 *   - constant: one value for the whole clip
 * Position and scale can be animated on any bone, they just cost nothing when
 * they are not. The whole clip is one allocation.
 *
 * Read a bone's pose with Anim_Sample (frames are whole numbers apart, so the
 * frame is found directly, not searched for).
 */
#define ANIM_CH_POS 0x01   // AnimTrack.animated: the position has a value per frame
#define ANIM_CH_ROT 0x02   // the rotation has a value per frame
#define ANIM_CH_SCALE 0x04 // the scale has a value per frame

typedef struct AnimTrack
{
    u16 bone_index;
    u8 animated;      // ANIM_CH_*; a channel not set holds one value
    u8 pad;
    const f32* pos;   // x y z: 3 floats, or 3 per frame
    const f32* rot;   // quaternion x y z w: 4 floats, or 4 per frame
    const f32* scale; // x y z: 3 floats, or 3 per frame
} AnimTrack;

typedef struct AnimClip
{
    const char* name;  // the file it came from
    f32 frame_duration; // frames in the clip (frame_count)
    u16 frame_count;    // values per animated channel
    s16 track_count;
    AnimTrack* tracks;
    u16 refs;           // Anim_Load calls not yet given back with Anim_Free
    struct AnimClip* next; // the loaded clips (one load per file)
} AnimClip;

/* A bone's pose at `frame` (0 .. frame_count - 1, between frames is blended):
 * pos and scale may be NULL when not wanted; rot is always filled. */
void Anim_Sample(const AnimClip* clip, const AnimTrack* track, f32 frame, f32* pos, f32* rot, f32* scale);

typedef enum AnimMode
{
    ANIM_MODE_ONCE,
    ANIM_MODE_LOOP,
    ANIM_MODE_PINGPONG
} AnimMode;

typedef struct
{
    Vec3f pos;
    Vec3f scale;
    f32 rot[4];
} BonePose;

typedef struct
{
    struct nSkeleton* skel;
    AnimClip* clip;
    f32 curFrame;
    f32 speed;
    AnimClip* prevClip;
    f32 prevFrame;
    f32 blend;
    f32 blendSpeed;
    u8 mode;
    u8 finished;
    u8 blending;
} AnimPlayer;

void Skel_MultiplyBonePos(struct nSkeleton* skel, f32 scaleFactor);
void Skel_ScaleBone(struct nSkeleton* skel, f32 scaleFactor, u16 bone);
void AnimPlayer_Update(AnimPlayer* this, struct PlayState* play);
void AnimPlayer_Init(AnimPlayer* this, struct nSkeleton* skel, AnimClip* clip);
void AnimPlayer_ChangeAnim(AnimPlayer* this, AnimClip* clip, u8 mode);
void AnimPlayer_ChangeAnimation(AnimPlayer* anime, AnimClip* clip, f32 blendFrames);
/* Loads a .nanm (a file already loaded is shared: the same clip comes back).
 * Anim_Free gives one load back; the clip goes when the last one is given back. */
AnimClip* Anim_Load(const char* path);
void Anim_Free(AnimClip* clip);
/* The clips of a folder ("objects/x/anim"), sorted by name, at most `max`:
 * all of its pack (read now if it was not), or else those loaded so far.
 * The pointers are borrowed (no Anim_Free); the pack keeps them loaded. */
int Anim_ListFolder(const char* dir, AnimClip** out, int max);

#endif