#include "gfx.h"
#include "animation.h"
#include <math.h>
#include <string.h>
#include "play.h"
#include "matrix.h"
#include "config.h"
#include "files.h"

void Skeleton_UpdateWorld(nSkeleton* skel, u8 mask)
{
    for (int i = mask; i < skel->bone_count; i++)
    {
        nBone* b = &skel->bones[i];

        if (b->parent < 0)
        {
            b->world = b->local;
        }
        else
        {
            nBone* parent = &skel->bones[b->parent];
            nMtx_Multiply(&b->world, &parent->world, &b->local);
        }
    }
}

void Skeleton_RotateTest(nSkeleton* skel, int boneIndex, f32 angle)
{
    if (!skel || boneIndex < 0 || boneIndex >= skel->bone_count)
    {
        return;
    }

    nBone* bone = &skel->bones[boneIndex];

    nMtx rotation;
    nMtx_RotateZ(&rotation, angle);

// bindLocal's 3x3 rotation times the new rotation,
    // keeping the translation column (m[0][3], m[1][3], m[2][3])
    nMtx temp = bone->bindLocal;

    for (int r = 0; r < 3; r++)
    {
        for (int c = 0; c < 3; c++)
        {
            bone->local.m[r][c] =
                temp.m[r][0] * rotation.m[0][c] +
                temp.m[r][1] * rotation.m[1][c] +
                temp.m[r][2] * rotation.m[2][c];
        }
    }

    // the translation (the ankle's position) exactly as before
    bone->local.m[0][3] = temp.m[0][3];
    bone->local.m[1][3] = temp.m[1][3];
    bone->local.m[2][3] = temp.m[2][3];

    bone->local.m[3][0] = 0.0f;
    bone->local.m[3][1] = 0.0f;
    bone->local.m[3][2] = 0.0f;
    bone->local.m[3][3] = 1.0f;
}

void Skeleton_SetupBindPose(nSkeleton* skel)
{
}

void Skeleton_Init(nSkeleton* skel)
{
    if (!skel)
    {
        Debug_Log("returned!!!");
        return;
    }

    for (int i = 0; i < skel->bone_count; i++)
    {
        nBone* bone = &skel->bones[i];
        bone->local = bone->bindLocal;

        if (bone->parent < 0)
        {
            bone->world = bone->local;
        }
        else
        {
            nBone* parent = &skel->bones[bone->parent];
            nMtx_Multiply(&bone->world, &parent->world, &bone->local);
        }

        nMtx_Inverse(&bone->world, &bone->inverseBind);
    }
}

static inline float Lerp(float a, float b, float t)
{
    return a + (b - a) * t;
}

// quaternion blend: lerp + normalize (plenty for games)
static void QuatSlerp(float* qout, const float* q1, const float* q2, float t)
{
    // dot product: the shorter way round
    float dot = q1[0] * q2[0] + q1[1] * q2[1] + q1[2] * q2[2] + q1[3] * q2[3];

    float b[4];
    if (dot < 0.0f)
    {
        b[0] = -q2[0];
        b[1] = -q2[1];
        b[2] = -q2[2];
        b[3] = -q2[3];
        dot = -dot;
    }
    else
    {
        b[0] = q2[0];
        b[1] = q2[1];
        b[2] = q2[2];
        b[3] = q2[3];
    }

    // nearly the same: a plain lerp
    float s0, s1;
    if (dot > 0.9995f)
    {
        s0 = 1.0f - t;
        s1 = t;
    }
    else
    {
        float theta = acosf(dot);
        float sintheta = sinf(theta);
        s0 = sinf((1.0f - t) * theta) / sintheta;
        s1 = sinf(t * theta) / sintheta;
    }

    qout[0] = s0 * q1[0] + s1 * b[0];
    qout[1] = s0 * q1[1] + s1 * b[1];
    qout[2] = s0 * q1[2] + s1 * b[2];
    qout[3] = s0 * q1[3] + s1 * b[3];
}

void Skel_MultiplyBonePos(nSkeleton* skel, f32 scaleFactor)
{
    skel->bones[0].local.m[0][3] *= scaleFactor;
    skel->bones[0].local.m[1][3] *= scaleFactor;
    skel->bones[0].local.m[2][3] *= scaleFactor;
}

void Skel_ScaleBone(nSkeleton* skel, f32 scaleFactor, u16 bone)
{
    for (int r = 0; r < 3; r++)
    {
        skel->bones[bone].local.m[r][0] *= scaleFactor;
        skel->bones[bone].local.m[r][1] *= scaleFactor;
        skel->bones[bone].local.m[r][2] *= scaleFactor;
    }
}

void AnimPlayer_Init(AnimPlayer* this, nSkeleton* skel, AnimClip* clip)
{
    this->blending = false;
    this->skel = skel;
    this->clip = clip;
    this->curFrame = 0.0f;
    this->speed = 1.0f;          // Standard hastighet
    this->mode = ANIM_MODE_LOOP; // Standard loop-modus
    this->finished = false;
}

void AnimPlayer_ChangeAnim(AnimPlayer* this, AnimClip* clip, u8 mode)
{
    this->clip = clip;
    this->curFrame = 0;
    this->mode = mode;
    this->finished = false;
}

static void AnimPlayer_EvaluateBone(
    nBone* bone,
    const AnimClip* clip,
    const AnimTrack* track,
    f32 time,
    BonePose* out)
{
    f32 pos[3], scale[3];
    Anim_Sample(clip, track, time, pos, out->rot, scale);

    // The root has animated position/scale. The rest use the bind pose's
    // position/scale unless ENABLE_POSITION (config.h).
    if (track->bone_index == 0 || ENABLE_POSITION)
    {
        out->pos.x = pos[0];
        out->pos.y = pos[1];
        out->pos.z = pos[2];
        out->scale.x = scale[0];
        out->scale.y = scale[1];
        out->scale.z = scale[2];
    }
    else
    {
        out->pos.x = bone->bindLocal.m[0][3];
        out->pos.y = bone->bindLocal.m[1][3];
        out->pos.z = bone->bindLocal.m[2][3];

        out->scale.x = sqrtf(
            bone->bindLocal.m[0][0] * bone->bindLocal.m[0][0] +
            bone->bindLocal.m[0][1] * bone->bindLocal.m[0][1] +
            bone->bindLocal.m[0][2] * bone->bindLocal.m[0][2]);

        out->scale.y = sqrtf(
            bone->bindLocal.m[1][0] * bone->bindLocal.m[1][0] +
            bone->bindLocal.m[1][1] * bone->bindLocal.m[1][1] +
            bone->bindLocal.m[1][2] * bone->bindLocal.m[1][2]);

        out->scale.z = sqrtf(
            bone->bindLocal.m[2][0] * bone->bindLocal.m[2][0] +
            bone->bindLocal.m[2][1] * bone->bindLocal.m[2][1] +
            bone->bindLocal.m[2][2] * bone->bindLocal.m[2][2]);
    }
}

static AnimTrack* AnimPlayer_FindTrack(
    AnimClip* clip,
    int boneIndex)
{
    for (int i = 0; i < clip->track_count; i++)
    {
        if (clip->tracks[i].bone_index == boneIndex)
        {
            return &clip->tracks[i];
        }
    }
    return NULL;
}

static void AnimPlayer_Blend(
    AnimPlayer* anime,
    int maskRootBone)
{
    if (!anime->prevClip || !anime->clip)
    {
        return;
    }

    nSkeleton* skel = anime->skel;

    for (int i = 0; i < skel->bone_count; i++)
    {
        if (maskRootBone >= 0 && i >= maskRootBone)
        {
            continue;
        }

        nBone* bone = &skel->bones[i];

        AnimTrack* oldTrack =
            AnimPlayer_FindTrack(
                anime->prevClip,
                i);

        AnimTrack* newTrack =
            AnimPlayer_FindTrack(
                anime->clip,
                i);

        if (!oldTrack || !newTrack)
        {
            continue;
        }

        BonePose oldPose;
        BonePose newPose;
        BonePose pose;

        AnimPlayer_EvaluateBone(
            bone,
            anime->prevClip,
            oldTrack,
            anime->prevFrame,
            &oldPose);

        AnimPlayer_EvaluateBone(
            bone,
            anime->clip,
            newTrack,
            anime->curFrame,
            &newPose);

        // Position
        pose.pos.x = Lerp(
            oldPose.pos.x,
            newPose.pos.x,
            anime->blend);

        pose.pos.y = Lerp(
            oldPose.pos.y,
            newPose.pos.y,
            anime->blend);

        pose.pos.z = Lerp(
            oldPose.pos.z,
            newPose.pos.z,
            anime->blend);

        // Scale
        pose.scale.x = Lerp(
            oldPose.scale.x,
            newPose.scale.x,
            anime->blend);

        pose.scale.y = Lerp(
            oldPose.scale.y,
            newPose.scale.y,
            anime->blend);

        pose.scale.z = Lerp(
            oldPose.scale.z,
            newPose.scale.z,
            anime->blend);

        // Rotation
        QuatSlerp(
            pose.rot,
            oldPose.rot,
            newPose.rot,
            anime->blend);

        nMtx_FromTRS(
            &bone->local,
            pose.pos.x,
            pose.pos.y,
            pose.pos.z,
            pose.rot[0],
            pose.rot[1],
            pose.rot[2],
            pose.rot[3],
            pose.scale.x,
            pose.scale.y,
            pose.scale.z);
    }
}

void AnimPlayer_ChangeAnimation(AnimPlayer* anime, AnimClip* clip, f32 blendFrames)
{
    if (!anime || !clip || anime->clip == clip)
    {
        return;
    }

    anime->finished = false;

    anime->prevClip = anime->clip;
    anime->prevFrame = anime->curFrame;

    anime->clip = clip;
    anime->curFrame = 0.0f;

    if (blendFrames <= 0.0001f)
    {
        anime->blend = 1.0f;
        anime->blendSpeed = 0.0f;
        anime->blending = 0;
        anime->prevClip = NULL;
    }
    else
    {
        anime->blend = 0.0f;
        anime->blendSpeed = 1.0f / blendFrames; // endring i blend per frame
        anime->blending = 1;
    }
}

void AnimPlayer_Evaluate(
    nSkeleton* skel,
    AnimClip* clip,
    f32 time,
    int maskRootBone)
{
    for (int t = 0; t < clip->track_count; t++)
    {
        AnimTrack* track = &clip->tracks[t];

        if (maskRootBone >= 0 &&
            track->bone_index >= maskRootBone)
        {
            continue;
        }

        nBone* bone = &skel->bones[track->bone_index];

        BonePose pose;

        AnimPlayer_EvaluateBone(
            bone,
            clip,
            track,
            time,
            &pose);

        if (track->bone_index == 0)
        {
            // Bone 0: Position, rotation and scale
            nMtx_FromTRS(
                &bone->local,
                pose.pos.x,
                pose.pos.y,
                pose.pos.z,
                pose.rot[0],
                pose.rot[1],
                pose.rot[2],
                pose.rot[3],
                pose.scale.x,
                pose.scale.y,
                pose.scale.z);
        }
        else
        {
            // Other bones: Rotation only.
            // Preserve existing position and scale.
            nMtx_FromTRS(
                &bone->local,
                bone->local.m[0][3],
                bone->local.m[1][3],
                bone->local.m[2][3],
                pose.rot[0],
                pose.rot[1],
                pose.rot[2],
                pose.rot[3],
                1.0f,
                1.0f,
                1.0f);
        }
    }
}

void AnimPlayer_Update(AnimPlayer* this, PlayState* play)
{
    if (this->blending != 0)
    {
        AnimPlayer_Blend(this, -1);

        this->blend += this->blendSpeed;

        if (this->blend >= 1.0f)
        {
            this->blend = 1.0f;
            this->blending = 0;
            this->prevClip = NULL;
        }
    }
    else
    {
        AnimPlayer_Evaluate(
            this->skel,
            this->clip,
            this->curFrame,
            -1);
    }

    Skeleton_UpdateWorld(this->skel, 0);

    // Advance animation
    this->curFrame += this->speed * play->deltaTime * SPEED_MULTIPLY;

    if (this->curFrame >= this->clip->frame_duration)
    {
        if (this->mode == ANIM_MODE_LOOP)
        {
            // NOTE WHY?
            // this->curFrame = -this->clip->frame_duration;
            this->curFrame = 0.0f;
        }
        else if (this->mode == ANIM_MODE_PINGPONG)
        {
            this->curFrame = -this->clip->frame_duration;
        }
        else
        {
            this->curFrame = this->clip->frame_duration - 1;
        }

        this->finished = true;
    }
}

/* ---------------------------------------------------------------- sampling */

// Between two frames. Most frames turn a bone less than 20 degrees, and there
// a normalized lerp is as good as slerp for a few multiplies (no sinf/acosf on
// Wii/3DS). A fast move (a spin attack turns up to 160 degrees in one frame)
// gets the real slerp.
#define ANIM_NLERP_MIN_DOT 0.966f // cos(15 deg): turns up to 30 degrees
static void Quat_Nlerp(f32* out, const f32* a, const f32* b, f32 t)
{
    f32 dot = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    f32 sign = dot < 0.0f ? -1.0f : 1.0f; // the short way round
    f32 cosom = dot * sign;
    if (cosom < ANIM_NLERP_MIN_DOT)
    {
        f32 omega = acosf(cosom);
        f32 sinom = sinf(omega);
        f32 s0 = sinf((1.0f - t) * omega) / sinom;
        f32 s1 = sign * sinf(t * omega) / sinom;
        for (int i = 0; i < 4; i++)
        {
            out[i] = s0 * a[i] + s1 * b[i];
        }
        return;
    }
    for (int i = 0; i < 4; i++)
    {
        out[i] = a[i] + (sign * b[i] - a[i]) * t;
    }
    f32 len = sqrtf(out[0] * out[0] + out[1] * out[1] + out[2] * out[2] + out[3] * out[3]);
    if (len > 1e-8f)
    {
        f32 inv = 1.0f / len;
        for (int i = 0; i < 4; i++)
        {
            out[i] *= inv;
        }
    }
}

static void Anim_Lerp3(f32* out, const f32* data, bool animated, int k0, int k1, f32 f)
{
    if (!animated)
    {
        out[0] = data[0];
        out[1] = data[1];
        out[2] = data[2];
        return;
    }
    const f32* a = data + k0 * 3;
    const f32* b = data + k1 * 3;
    out[0] = a[0] + (b[0] - a[0]) * f;
    out[1] = a[1] + (b[1] - a[1]) * f;
    out[2] = a[2] + (b[2] - a[2]) * f;
}

void Anim_Sample(const AnimClip* clip, const AnimTrack* track, f32 frame, f32* pos, f32* rot, f32* scale)
{
    // the two frames around `frame`: found directly (one value per frame)
    int last = (int)clip->frame_count - 1;
    int k0, k1;
    f32 f;
    if (last <= 0 || !(frame > 0.0f))
    {
        k0 = k1 = 0;
        f = 0.0f;
    }
    else if (frame >= (f32)last)
    {
        k0 = k1 = last; // on or after the last frame: hold it
        f = 0.0f;
    }
    else
    {
        k0 = (int)frame;
        k1 = k0 + 1;
        f = frame - (f32)k0;
    }

    if (!(track->animated & ANIM_CH_ROT))
    {
        memcpy(rot, track->rot, 4 * sizeof(f32));
    }
    else if (f <= 0.0f)
    {
        memcpy(rot, track->rot + k0 * 4, 4 * sizeof(f32));
    }
    else
    {
        Quat_Nlerp(rot, track->rot + k0 * 4, track->rot + k1 * 4, f);
    }
    if (pos)
    {
        Anim_Lerp3(pos, track->pos, (track->animated & ANIM_CH_POS) != 0, k0, k1, f);
    }
    if (scale)
    {
        Anim_Lerp3(scale, track->scale, (track->animated & ANIM_CH_SCALE) != 0, k0, k1, f);
    }
}

/* ---------------------------------------------------------------- loading */

/*
 * .nanm: "NANM", u32 version, char name[64], u32 frameCount, u32 boneCount,
 * then per bone: u32 boneIndex, u32 keyCount, keyCount keys of 44 bytes
 * (u32 frame, f32 pos[3], f32 quat[4] x y z w, f32 scale[3]). Little-endian.
 */
#define NANM_HEADER_SIZE (4 + 4 + 64 + 4 + 4)
#define NANM_KEY_SIZE 44

// a channel's place in a key: position, rotation, scale
static const u8 kNanmChOffset[3] = { 4, 16, 32 };
static const u8 kNanmChFloats[3] = { 3, 4, 3 };
static const u8 kNanmChFlag[3] = { ANIM_CH_POS, ANIM_CH_ROT, ANIM_CH_SCALE };

static u32 Nanm_U32(const u8* p)
{
    u32 v;
    memcpy(&v, p, 4);
    if (BYTESWAP)
    {
        v = __builtin_bswap32(v);
    }
    return v;
}

static f32 Nanm_F32(const u8* p)
{
    u32 bits = Nanm_U32(p);
    f32 v;
    memcpy(&v, &bits, 4);
    return v;
}

static void Nanm_KeyChannel(const u8* key, int ch, f32* out)
{
    for (int n = 0; n < kNanmChFloats[ch]; n++)
    {
        out[n] = Nanm_F32(key + kNanmChOffset[ch] + n * 4);
    }
}

typedef struct NanmTrack
{
    u32 bone;
    u32 count;
    const u8* keys;
    bool baked; // a key on every frame, in order: key n is frame n
} NanmTrack;

// channel `ch` on whole frame `frame` (load time only): the key itself when
// baked, else blended from the keys around it
static void Nanm_ChannelAt(const NanmTrack* t, int ch, u32 frame, f32* out)
{
    if (t->baked)
    {
        Nanm_KeyChannel(t->keys + (frame < t->count ? frame : t->count - 1) * NANM_KEY_SIZE, ch, out);
        return;
    }
    u32 i0 = 0;
    for (u32 k = 0; k < t->count; k++)
    {
        if (Nanm_U32(t->keys + k * NANM_KEY_SIZE) <= frame)
            i0 = k;
        else
            break;
    }
    const u8* a = t->keys + i0 * NANM_KEY_SIZE;
    u32 fa = Nanm_U32(a);
    Nanm_KeyChannel(a, ch, out);
    if (i0 + 1 < t->count && fa < frame)
    {
        const u8* b = t->keys + (i0 + 1) * NANM_KEY_SIZE;
        u32 fb = Nanm_U32(b);
        f32 f = fb > fa ? (f32)(frame - fa) / (f32)(fb - fa) : 0.0f;
        f32 vb[4];
        Nanm_KeyChannel(b, ch, vb);
        if (ch == 1)
        {
            f32 va[4] = { out[0], out[1], out[2], out[3] };
            Quat_Nlerp(out, va, vb, f);
        }
        else
        {
            for (int n = 0; n < 3; n++)
                out[n] += (vb[n] - out[n]) * f;
        }
    }
}

// does channel `ch` change over the track's keys?
static bool Nanm_ChannelMoves(const NanmTrack* t, int ch)
{
    f32 v0[4], v[4];
    Nanm_KeyChannel(t->keys, ch, v0);
    for (u32 k = 1; k < t->count; k++)
    {
        Nanm_KeyChannel(t->keys + k * NANM_KEY_SIZE, ch, v);
        for (int n = 0; n < kNanmChFloats[ch]; n++)
        {
            if (fabsf(v[n] - v0[n]) > 1e-5f * (1.0f + fabsf(v0[n])))
                return true;
        }
    }
    return false;
}

// clips loaded so far: a file is loaded once, the same clip is shared
static AnimClip* sLoadedClips = NULL;

static AnimClip* Anim_Parse(const char* path, const u8* data, size_t size)
{
    if (size < NANM_HEADER_SIZE || memcmp(data, "NANM", 4) != 0)
    {
        Debug_Error("animation %s: not an .nanm file", path);
        return NULL;
    }
    u32 frameCount = Nanm_U32(data + 4 + 4 + 64);
    u32 boneCount = Nanm_U32(data + 4 + 4 + 64 + 4);
    if (frameCount == 0)
        frameCount = 1;
    if (frameCount > 0xFFFF || boneCount > 0x7FFF)
    {
        Debug_Error("animation %s: too long or too many bones", path);
        return NULL;
    }

    // 1. where each bone's keys are (checked against the file's end)
    NanmTrack* src = (NanmTrack*)calloc(boneCount ? boneCount : 1, sizeof(NanmTrack));
    if (!src)
        return NULL;
    size_t at = NANM_HEADER_SIZE;
    u32 kept = 0;
    for (u32 i = 0; i < boneCount; i++)
    {
        if (at + 8 > size)
            break;
        NanmTrack* t = &src[kept];
        t->bone = Nanm_U32(data + at);
        t->count = Nanm_U32(data + at + 4);
        at += 8;
        if ((size - at) / NANM_KEY_SIZE < t->count)
        {
            Debug_Error("animation %s: cut short (export it again)", path);
            break;
        }
        t->keys = data + at;
        at += (size_t)t->count * NANM_KEY_SIZE;
        if (t->count == 0 || t->bone > 0xFFFF)
            continue; // nothing to play
        t->baked = t->count == frameCount;
        for (u32 k = 0; k < t->count && t->baked; k++)
            t->baked = Nanm_U32(t->keys + k * NANM_KEY_SIZE) == k;
        kept++;
    }

    // 2. which channels move, and how much room that takes
    u8* moves = (u8*)calloc(kept ? kept : 1, 1);
    size_t floats = 0;
    for (u32 i = 0; i < kept && moves; i++)
    {
        for (int ch = 0; ch < 3; ch++)
        {
            bool m = Nanm_ChannelMoves(&src[i], ch);
            if (m)
                moves[i] |= kNanmChFlag[ch];
            floats += (size_t)kNanmChFloats[ch] * (m ? frameCount : 1);
        }
    }

    // 3. one block: the clip, its tracks, the values, the name
    size_t nameLen = strlen(path);
    size_t bytes = sizeof(AnimClip) + kept * sizeof(AnimTrack) + floats * sizeof(f32) + nameLen + 1;
    u8* block = moves ? (u8*)malloc(bytes) : NULL;
    if (!block)
    {
        free(moves);
        free(src);
        return NULL;
    }
    AnimClip* clip = (AnimClip*)block;
    AnimTrack* tracks = (AnimTrack*)(block + sizeof(AnimClip));
    f32* values = (f32*)(block + sizeof(AnimClip) + kept * sizeof(AnimTrack));
    char* name = (char*)(values + floats);
    memcpy(name, path, nameLen + 1);

    memset(clip, 0, sizeof(*clip));
    clip->name = name;
    clip->frame_count = (u16)frameCount;
    clip->frame_duration = (f32)frameCount;
    clip->track_count = (s16)kept;
    clip->tracks = tracks;

    f32* v = values;
    for (u32 i = 0; i < kept; i++)
    {
        AnimTrack* tr = &tracks[i];
        tr->bone_index = (u16)src[i].bone;
        tr->animated = moves[i];
        tr->pad = 0;
        for (int ch = 0; ch < 3; ch++)
        {
            const f32* start = v;
            u32 n = (moves[i] & kNanmChFlag[ch]) ? frameCount : 1;
            for (u32 fr = 0; fr < n; fr++)
            {
                Nanm_ChannelAt(&src[i], ch, fr, v);
                v += kNanmChFloats[ch];
            }
            if (ch == 0)
                tr->pos = start;
            else if (ch == 1)
                tr->rot = start;
            else
                tr->scale = start;
        }
    }

    free(moves);
    free(src);
    return clip;
}

static AnimClip* Anim_FindLoaded(const char* path)
{
    for (AnimClip* c = sLoadedClips; c != NULL; c = c->next)
    {
        if (strcmp(c->name, path) == 0)
        {
            return c;
        }
    }
    return NULL;
}

/* ---- animation packs (.nanp) ---------------------------------------------
 * `make` packs every folder of .nanm files into one file next to it
 * (anim_pack.py): the .nanm files of objects/x/anim  ->  objects/x/anim.nanp
 * The first clip asked for from such a folder reads the whole pack in one go
 * and keeps every clip in it loaded (the pack holds one reference to each),
 * so the game never opens a file when an animation starts: a character's
 * animations in one archive, in memory.
 *
 *   char magic[4] = "NANP", u32 version = 1, u32 count,
 *   count x { u8 nameLen, char name[nameLen] ("run.nanm"), u32 offset, u32 size },
 *   the .nanm files, as they are.
 *
 * A clip that is not in the pack (newer than the last build) is read from its
 * own file, as before. */
#define ANIM_PACK_MAX 32

static struct
{
    char dir[128]; // "objects/x/anim"
} sPacksTried[ANIM_PACK_MAX];
static int sPacksTriedCount = 0;

static u32 Pack_U32(const u8* p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static void AnimPack_LoadFor(const char* path)
{
    const char* slash = strrchr(path, '/');
    if (slash == NULL || (size_t)(slash - path) >= sizeof(sPacksTried[0].dir))
    {
        return;
    }
    char dir[128];
    memcpy(dir, path, (size_t)(slash - path));
    dir[slash - path] = '\0';

    for (int i = 0; i < sPacksTriedCount; i++)
    {
        if (strcmp(sPacksTried[i].dir, dir) == 0)
        {
            return; // read (or looked for) before
        }
    }
    if (sPacksTriedCount < ANIM_PACK_MAX)
    {
        snprintf(sPacksTried[sPacksTriedCount++].dir, sizeof(sPacksTried[0].dir), "%s", dir);
    }

    char packRel[160];
    snprintf(packRel, sizeof(packRel), "%s.nanp", dir);
    FILE* f = fopen(Engine_GetAssetPath(packRel), "rb");
    if (f == NULL)
    {
        return; // no pack: each clip from its own file
    }

    u8 head[12];
    if (fread(head, 1, 12, f) != 12 || memcmp(head, "NANP", 4) != 0 || Pack_U32(head + 4) != 1)
    {
        Debug_Error("Anim pack %s: not a version 1 .nanp, ignored", packRel);
        fclose(f);
        return;
    }
    u32 count = Pack_U32(head + 8);

    // the index, then each file in order: one pass through the pack
    typedef struct
    {
        char name[96];
        u32 offset, size;
    } Entry;
    Entry* entries = (Entry*)malloc(sizeof(Entry) * (count ? count : 1));
    if (entries == NULL)
    {
        fclose(f);
        return;
    }
    u32 largest = 0;
    u32 n = 0;
    for (; n < count; n++)
    {
        u8 len = 0;
        u8 rest[8];
        if (fread(&len, 1, 1, f) != 1)
            break;
        char name[256];
        if (len > 0 && fread(name, 1, len, f) != len)
            break;
        name[len] = '\0';
        if (fread(rest, 1, 8, f) != 8)
            break;
        snprintf(entries[n].name, sizeof(entries[n].name), "%.*s", (int)sizeof(entries[n].name) - 1, name);
        entries[n].offset = Pack_U32(rest);
        entries[n].size = Pack_U32(rest + 4);
        if (entries[n].size > largest)
            largest = entries[n].size;
    }

    u8* buf = (u8*)malloc(largest ? largest : 1); // one file at a time: no 10 MB block
    int loaded = 0;
    for (u32 i = 0; buf != NULL && i < n; i++)
    {
        char clipPath[256];
        snprintf(clipPath, sizeof(clipPath), "%s/%s", dir, entries[i].name);
        if (Anim_FindLoaded(clipPath) != NULL)
        {
            continue; // loaded from its own file before the pack was seen
        }
        if (fseek(f, (long)entries[i].offset, SEEK_SET) != 0 ||
            fread(buf, 1, entries[i].size, f) != entries[i].size)
        {
            Debug_Error("Anim pack %s: %s could not be read", packRel, entries[i].name);
            break;
        }
        AnimClip* clip = Anim_Parse(clipPath, buf, entries[i].size);
        if (clip)
        {
            clip->refs = 1; // the pack's: it stays loaded
            clip->next = sLoadedClips;
            sLoadedClips = clip;
            loaded++;
        }
    }
    free(buf);
    free(entries);
    fclose(f);
    Debug_Log("Anim pack %s: %d clips", packRel, loaded);
}

static int Anim_CompareName(const void* a, const void* b)
{
    return strcmp((*(AnimClip* const*)a)->name, (*(AnimClip* const*)b)->name);
}

int Anim_ListFolder(const char* dir, AnimClip** out, int max)
{
    char probe[160];
    snprintf(probe, sizeof(probe), "%s/_", dir);
    AnimPack_LoadFor(probe); // the folder's pack, if not read yet

    size_t len = strlen(dir);
    int n = 0;
    for (AnimClip* c = sLoadedClips; c != NULL && n < max; c = c->next)
    {
        if (strncmp(c->name, dir, len) == 0 && c->name[len] == '/' && strchr(c->name + len + 1, '/') == NULL)
        {
            out[n++] = c;
        }
    }
    qsort(out, (size_t)n, sizeof(AnimClip*), Anim_CompareName);
    return n;
}

// the whole file in one fread: thousands of small freads from the SD card
// made animation changes stall on 3DS and Wii
AnimClip* Anim_Load(const char* path)
{
    AnimClip* c = Anim_FindLoaded(path);
    if (c == NULL)
    {
        AnimPack_LoadFor(path); // its folder's pack, if there is one
        c = Anim_FindLoaded(path);
    }
    if (c != NULL)
    {
        c->refs++;
        return c; // loaded before: shared
    }

    const char* full_path = Engine_GetAssetPath(path);
    FILE* f = fopen(full_path, "rb");
    if (!f)
    {
        Debug_Error("animation %s: the file is missing", path);
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long fileSize = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (fileSize <= 0)
    {
        fclose(f);
        return NULL;
    }
    u8* data = (u8*)malloc((size_t)fileSize);
    if (!data)
    {
        fclose(f);
        return NULL;
    }
    size_t got = fread(data, 1, (size_t)fileSize, f);
    fclose(f);

    AnimClip* clip = Anim_Parse(path, data, got);
    free(data);
    if (clip)
    {
        clip->refs = 1;
        clip->next = sLoadedClips;
        sLoadedClips = clip;
    }
    return clip;
}

void Anim_Free(AnimClip* clip)
{
    if (!clip || clip->refs == 0)
    {
        return;
    }
    if (--clip->refs > 0)
    {
        return; // still used
    }
    for (AnimClip** p = &sLoadedClips; *p != NULL; p = &(*p)->next)
    {
        if (*p == clip)
        {
            *p = clip->next;
            break;
        }
    }
    free(clip); // the clip, its tracks and values are one block
}
