/* The starter player: a cylinder that walks where the stick points (seen from
 * the camera) and jumps. PC: arrow keys and Space. Wii: stick and A.
 * Change it, or replace it with your own player. */
#include "player.h"

#define FLAGS (ACTOR_FLAG_UPDATE_ALWAYS | ACTOR_FLAG_DRAW_ALWAYS)

#define RADIUS 15.0f
#define HEIGHT 50.0f
#define WALK_SPEED 8.0f // per tick (20 a second)
#define JUMP_SPEED 14.0f

void Player_Init(Actor* actor, PlayState* play);
void Player_Update(Actor* actor, PlayState* play);
void Player_Draw(Actor* actor, PlayState* play);
void Player_Destroy(Actor* actor, PlayState* play);

ActorProfile Player_Profile = {
    .id = ACTOR_PLAYER,
    .type = ACTOR_CATEGORY_PLAYER,
    .flags = FLAGS,
    .objectId = OBJECT_CYLINDER,
    .instanceSize = sizeof(Player),
    .init = Player_Init,
    .update = Player_Update,
    .draw = Player_Draw,
    .destroy = Player_Destroy,
};

void Player_Init(Actor* actor, PlayState* play)
{
    Player* this = (Player*)actor;
    this->actor.gravity = -1.0f;
    this->actor.terminalVelocity = -20.0f;
    play->mainCam.target = &this->actor; // the camera follows the player
}

void Player_Update(Actor* actor, PlayState* play)
{
    Player* this = (Player*)actor;

    // the stick: how far (0..1) and where, turned so that up is away from the camera
    f32 amount = Input_StickMagnitude(play);
    if (amount > 0.0f)
    {
        this->actor.world.rot.y = Input_StickYaw(play) + Camera_GetYaw(play);
        this->actor.shape.rot.y = this->actor.world.rot.y;
        this->actor.speed = WALK_SPEED * amount;
    }
    else
    {
        Actor_Move_StepSpeed(&this->actor, 0.0f, 2.0f); // slow down
    }

    // jump from the ground (for a double jump: also allow it once in the air)
    if (Input_Pressed(play, INPUT_A) && Actor_Collision_IsOnGround(&this->actor))
    {
        Actor_Move_Jump(&this->actor, JUMP_SPEED);
    }

    Actor_Move_WithSpeed(&this->actor);                         // speed along rot.y, gravity, move
    Actor_Collision_Resolve(&this->actor, play, RADIUS, HEIGHT); // walls, ceiling and floor
}

void Player_Draw(Actor* actor, PlayState* play)
{
    Object_Draw(OBJECT_CYLINDER, CYLINDER_Body, 0);
}

void Player_Destroy(Actor* actor, PlayState* play)
{
}
