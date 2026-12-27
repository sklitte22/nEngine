# Actors

An actor is anything in a scene that runs code: the player, an enemy, a door,
a coin. Each actor type is a C file in your project's `actors/` folder, with a
line in `tables/actor_table.h`. You place actors in a scene in the editor.

## Making one

**Tools > New Actor...** with the name `Coin` makes:

- `actors/en_coin/en_coin.h`: the actor's struct.
- `actors/en_coin/en_coin.c`: its code.
- the line `DEFINE_ACTOR(EnCoin, ACTOR_COIN, 0, "Coin")` in `tables/actor_table.h`.

It is copied from the engine's `template/actor/en_actor`. If you want your own
starting point, put an `actors/en_actor/en_actor.c` and `.h` in your project:
New Actor uses yours instead.

## What an actor is made of

```c
// en_coin.h
typedef struct EnCoin
{
    Actor actor;                // always first: the engine's part
    EnCoinActionFunc actionFunc; // what it is doing now
    s32 timer;                  // your own fields
} EnCoin;
```

```c
// en_coin.c
ActorProfile EnCoin_Profile = {
    .id = ACTOR_COIN,
    .type = ACTOR_CATEGORY_BG,     // ACTOR_CATEGORY_PLAYER: this is the player (below)
    .flags = 0,
    .objectId = OBJECT_COIN,       // its model (tables/object_table.h), or OBJECT_NONE
    .instanceSize = sizeof(EnCoin),
    .init = EnCoin_Init,           // once, when it appears
    .update = EnCoin_Update,       // every frame
    .draw = EnCoin_Draw,           // every frame, after all updates
    .destroy = EnCoin_Destroy,     // when it goes away
};
```

**The player.** An actor whose profile has `.type = ACTOR_CATEGORY_PLAYER` is
`play->player`, like a "Player" tag in Unity. The engine sets it when the actor
spawns (before its Init) and clears it when the actor goes away, so any actor
can find the player:

```c
Actor* player = play->player; // NULL if the scene has none
if (player && Actor_Transform_DistanceTo(&this->actor, &player->world.pos) < 50.0f) { ... }
```

With several player actors, the first one spawned is `play->player`.

The four functions get `Actor* thisx`. Turn it into your own type first:
`EnCoin* this = (EnCoin*)thisx;`.

**Action functions.** The template keeps "what it is doing now" in
`this->actionFunc`, which `Update` calls each frame. To change behaviour,
point it at another function:

```c
void EnCoin_Idle(EnCoin* this, PlayState* play)
{
    Actor* player = play->player;
    if (player && Actor_Transform_DistanceTo(&this->actor, &player->world.pos) < 50.0f)
        this->actionFunc = EnCoin_Collected;
}
```

## The fields you use most

| Field | What |
|---|---|
| `actor.world.pos` | where it is (x, y, z). Y is up. A door is about 100 units high. |
| `actor.world.rot` | which way it moves. `rot.y` is the facing direction (0x8000 is half a turn). |
| `actor.shape.rot` | which way the model is drawn. |
| `actor.home` | where it was placed in the editor. |
| `actor.scale` | its size (1, 1, 1 is as modelled). |
| `actor.speed` | forward speed, used by `Actor_Move_WithSpeed`. |
| `actor.velocity`, `actor.gravity`, `actor.terminalVelocity` | falling and jumping. |
| `actor.deltaTime` | seconds since the last frame. |

## Moving and turning (actor_tools.h)

```c
Actor_Move_Forward(&this->actor, 100.0f);          // units per second, along its facing
Actor_Move_Towards(&this->actor, &target, 80.0f);  // returns true once there
Actor_Move_WithSpeed(&this->actor);                // a walker: speed along rot.y, gravity, move
Actor_Move_Jump(&this->actor, 14.0f);              // only from the ground

Actor_Rotate_By(&this->actor, 0.0f, 3.0f, 0.0f);   // degrees, this call
Actor_Rotate_LookAtFlat(&this->actor, &target);    // face it (yaw only)
Actor_Rotate_Towards(&this->actor, &target, 180.0f); // turn toward it, degrees per second

Vec3f ahead = Actor_Transform_Forward(&this->actor);  // also Back, Right, Left, Up, Down
f32 d = Actor_Transform_DistanceTo(&this->actor, &target);
```

## Walls and floors

After moving, let the map push the actor back out of walls and onto the floor:

```c
Actor_Move_WithSpeed(&this->actor);
Actor_Collision_Resolve(&this->actor, play, 15.0f, 50.0f); // radius, height
```

There are also `Actor_Collision_RaycastFloor`, `Actor_Collision_CheckCeiling`
and `Actor_Collision_LineOfSight` (actor.h).

## Hitting each other (collider.h)

A collider is an upright cylinder on an actor:

- `COLLIDER_SOLID`: pushes and is pushed.
- `COLLIDER_HITBOX`: hits things, such as a sword or a blast.
- `COLLIDER_HURTBOX`: can be hit.

```c
typedef struct EnSlime { Actor actor; ActorCollider body; } EnSlime;

// Init
Actor_Collider_Init(&this->body, &this->actor, 15.0f, 30.0f, COLLIDER_SOLID | COLLIDER_HURTBOX);
this->body.onCollision = EnSlime_OnCollision;

// Update, after moving
Actor_Collider_Update(play, &this->body);

void EnSlime_OnCollision(Actor* thisx, PlayState* play, const CollisionEvent* e)
{
    if (e->kind == COLLISION_HURT && e->phase == COLLISION_ENTER)
        Actor_Kill(thisx);
}
```

## Settings per placed actor (props)

Give each placed actor its own values in the editor's right panel, such as
how high this frog jumps or which colour this key is:

```c
static const ActorProp sProps[] = {
    ACTOR_PROP_FLOAT(PARAM_1, "jumpSpeed", 0, 100, 0.5f, 10), // from, to, step, default
    ACTOR_PROP_INT  (PARAM_1, "maxJumps", 0, 63, 10),         // from, to, default
    ACTOR_PROP_BOOL (PARAM_1, "spin", true),                  // default
    ACTOR_PROP_ENUM (PARAM_2, "color", "Red|Green|Blue", 0),  // choices, default
};
ActorProfile EnFrog_Profile = { ..., ACTOR_PROPS(sProps) };

// Init
this->jumpSpeed = Actor_GetPropFloat(thisx, "jumpSpeed");
s32 color = Actor_GetPropInt(thisx, "color"); // 0, 1 or 2
```

Each actor has two boxes, `PARAM_1` and `PARAM_2`, each holding a few
settings. A small range takes little room, and the editor says in red when a
box is full. Add new settings at the end of a box: moving or removing one
shifts the ones after it in scenes you already saved.

## Buttons (input.h)

Name what the player does, not the button. **Tools > Input** lists the actions
and their button on each platform (`tables/input_table.h`):

```c
if (Input_Pressed(play, INPUT_A)) { ... }  // this frame only
if (Input_Held(play, INPUT_A))    { ... }  // every frame it is down
```

**The stick.** Most actors need only how far it is pushed and where it points:

```c
f32 amount = Input_StickMagnitude(play);       // 0..1, 0 while the stick is at rest
if (amount > 0.0f)
{
    // the stick's angle + the camera's: up on the stick = away from the camera
    this->actor.world.rot.y = Input_StickYaw(play) + Camera_GetYaw(play);
    this->actor.speed = 5.0f * amount;
}
```

`Input_StickYaw` is the stick's own angle (0 = up, `0x4000` = left, `0x8000` =
down). Without `Camera_GetYaw`, up on the stick is always the world's +Z, for
example in a game with a fixed camera. The raw values are
`play->input.cur.stick_x` and `stick_y` (-127 to 127).

## Drawing

The engine has already moved the drawing to the actor's place, turn and size:

```c
void EnCoin_Draw(Actor* thisx, PlayState* play)
{
    Object_DrawObjectFull(OBJECT_COIN);            // the whole model
    // or one part, by the names in assets/objects/coin/coin.h:
    // Object_Draw(OBJECT_COIN, COIN_Body, 0);
}
```

Add `#include "assets/objects/coin/coin.h"` to use the part names.

## Spawning, finding, removing

```c
Vec3f pos = this->actor.world.pos;
Actor* arrow = Actor_Spawn(play, ACTOR_ARROW, &pos, 0, this->actor.world.rot.y, 0, 0, 0);
Actor* player = Actor_Find(play, ACTOR_PLAYER);
Actor_Kill(&this->actor); // removed after this frame
```

## Far away: culling

An actor farther than its `cullDistance` from the camera is neither updated
nor drawn, and one outside the view is not drawn. Flags in the profile change
that:

- `ACTOR_FLAG_UPDATE_ALWAYS`: always updates (the player, a timer).
- `ACTOR_FLAG_DRAW_ALWAYS`: always draws.
- `ACTOR_FLAG_KEEP`: lives on through scene changes.

## Seeing what happens

```c
#include "debug_draw.h" // at the top of the file

DebugDraw_Text(this->actor.world.pos, DD_WHITE, "hp %d", this->hp); // text in the world
DebugDraw_Cylinder(this->actor.world.pos, 15.0f, 50.0f, DD_GREEN);
```

On PC, **F1** opens the debug tools: every actor, its fields and a free camera.
Debug drawing is left out of release builds (`make p RELEASE=1`).
