/* The starter player: a cylinder that walks where the stick points (seen from
 * the camera) and jumps. PC: arrow keys and Space. Wii: stick and A.
 * Change it, or replace it with your own player. */
#include "player.h"

#define FLAGS (ACTOR_FLAG_UPDATE_ALWAYS | ACTOR_FLAG_DRAW_ALWAYS)

#define RADIUS 15.0f
#define HEIGHT 50.0f
#define WALK_SPEED 8.0f // per tick (20 a second)
#define JUMP_SPEED 14.0f

void Player_Init(Actor* thisx, PlayState* play);
void Player_Update(Actor* thisx, PlayState* play);
void Player_Draw(Actor* thisx, PlayState* play);
void Player_Destroy(Actor* thisx, PlayState* play);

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

void Player_Init(Actor* thisx, PlayState* play)
{
    Player* this = (Player*)thisx;
    this->actor.gravity = -1.0f;
    this->actor.terminalVelocity = -20.0f;
    play->mainCam.target = &this->actor; // the camera follows the player
}

void Player_Update(Actor* thisx, PlayState* play)
{
    Player* this = (Player*)thisx;
    Input* input = &play->input;

    // the stick, turned so that up is away from the camera
    f32 x = input->cur.stick_x;
    f32 y = input->cur.stick_y;
    f32 amount = sqrtf(x * x + y * y) / 127.0f;
    if (amount > 1.0f)
        amount = 1.0f;
    if (amount > 0.1f)
    {
        this->actor.world.rot.y = Camera_GetInputDirYaw(&play->mainCam) + Math_Atan2S_XY(-x, y);
        this->actor.shape.rot.y = this->actor.world.rot.y;
        this->actor.speed = WALK_SPEED * amount;
    }
    else
    {
        Actor_Move_StepSpeed(&this->actor, 0.0f, 2.0f); // slow down
    }

    if (Input_Pressed(play, INPUT_A))
        Actor_Move_Jump(&this->actor, JUMP_SPEED);

    Actor_Move_WithSpeed(&this->actor);                         // speed along rot.y, gravity, move
    Actor_Collision_Resolve(&this->actor, play, RADIUS, HEIGHT); // walls, ceiling and floor
}

void Player_Draw(Actor* thisx, PlayState* play)
{
    Object_Draw(OBJECT_CYLINDER, CYLINDER_Body, 0);
}

void Player_Destroy(Actor* thisx, PlayState* play)
{
}
