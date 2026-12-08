#ifndef GAME_H
#define GAME_H
#ifdef HOST_TEST
#include <stdint.h>
typedef uint8_t u8;
typedef int8_t s8;
typedef uint16_t u16;
typedef int16_t s16;
typedef uint32_t u32;
typedef int32_t s32;
#else
#include <genesis.h>
#endif
#define MAX_ACTORS 24
#define MAX_SHOTS 18
#define IN_LEFT 1
#define IN_RIGHT 2
#define IN_UP 4
#define IN_DOWN 8
#define IN_JUMP 16
#define IN_ATTACK 32
#define IN_START 64
#define IN_COIN 128
#define FX 256
#define PX(v) ((v) / FX)
enum { WALKER, FLYER, TURRET, ROCK, HAZARD, CHEST, CAPTIVE, PICKUP, BOSS, HIDDEN_WALL };
enum { TITLE, PLAY, PAUSED, SHOP, DEAD, CLEAR, ENDING, GAMEOVER, RESCUE, INTRO };
enum {
    SND_NONE,
    SND_ATTACK,
    SND_JUMP,
    SND_HIT,
    SND_KILL,
    SND_COIN,
    SND_RESCUE,
    SND_BUY,
    SND_DIE,
    SND_CLEAR,
    SND_PLAYER_ATTACK
};
typedef struct {
    u16 code[5];
    u8 flip, weapon_flip;
    s8 dx, dy;
} HeroFrame;
typedef struct {
    u16 code;
    u8 kind, palette, hp, pieces, frames, npc_kind;
} ActorDef;
typedef struct {
    u16 x, y, def, persistent;
} Spawn;
typedef struct {
    u16 cell;
    u8 source;
} WorldPatch;
typedef struct {
    const u32 *patterns;
    const u16 *const *map;
    const u16 *palette;
    const u8 *collision;
    const Spawn *spawns;
    u16 pattern_count, spawn_count, width, height, start_x, start_y;
    const WorldPatch *patches;
    const u16 *open_tile;
    u8 patch_count, open_collision;
} Round;
typedef struct {
    s32 x, y;
    s16 vx, vy;
    u16 def, timer, life;
    u8 active, hp, hit, source;
    s8 face;
    u8 state;
} Actor;
typedef struct {
    s32 x, y;
    s16 vx, vy;
    u8 active, enemy, life, damage, kind;
} Shot;
typedef struct {
    s32 x, y;
    s16 vx, vy;
    u16 invincible, attack;
    u8 grounded, climb, face, hp, armor, weapon, lives, exploration; /* Home Level Select: damage immunity and frozen timer. */
} Player;
typedef struct {
    Player p;
    Actor actors[MAX_ACTORS];
    Shot shots[MAX_SHOTS];
    u8 spawned[160];
    u32 score;
    u16 coins, time, clock, frame, cam_x, cam_y, previous_input, mode_timer;
    u8 round, mode, sound, shop_item, rescued, boss_dead;
    u16 kills;
    u8 rescue_actor, rescue_kind, player_low;
    u8 sound_count, sound_commands[16];
} Game;
extern Game game;
/* Two-player games alternate as in the arcade: the turn passes after each lost life and
   every player keeps a separate score, zenny, equipment, round and round state.
   started and out are bit masks by player; the active player's score is game.score. */
typedef struct {u8 count,current,started,out;u32 waiting_score;} Players;
extern Players players;
static inline void swap_bytes(u8 *a,u8 *b,u16 n){while(n--){u8 t=*a;*a++=*b;*b++=t;}}
/* Each exchanges its life-persistent round state with the waiting player's copy. */
u8 *world_swap(u8 *park);
u8 *bonus_swap(u8 *park);
u8 *pots_swap(u8 *park);
u8 *container_swap(u8 *park);
u8 *container_actor_swap(u8 *park);
#define PARK_BYTES (2+1+96+9+16)
/* Ordered commands emitted by native game logic, consumed once per update.
 * Bounded like the source 16-byte mailbox; source asynchronous contention is
 * not reproduced by this per-update buffer. */
static inline void game_sound(u8 command) {
    if(game.sound_count<16)game.sound_commands[game.sound_count++]=command;
}
/* Source 237C..23C5 round-start notice: updates left before play resumes
 * (ROUND n / READY PLAYER 1 / SAVE n LIVES), after every round entry and life. */
#define ROUND_READY_UPDATES 122
extern u8 round_ready;
/* Source 6FD7..710D dungeon IN/EXIT transition, in updates: 60 frozen (0320), 2+60 blank
 * with only the text layer shown (WELCOME TO DUNGEON! on entry), then 60 with READY. */
#define BONUS_NOTICE_UPDATES 182
#define BONUS_NOTICE_BLANK 122
#define BONUS_NOTICE_READY 60
extern u8 bonus_notice,bonus_notice_welcome;
static inline u8 bonus_notice_phase(void){return !bonus_notice?0:bonus_notice>BONUS_NOTICE_BLANK?1:bonus_notice>BONUS_NOTICE_READY?2:3;}
void game_new(void);
void game_round(u8 round);
void game_tick(u16 input);
u8 terrain(s16 x, s16 y);
s16 world_near_x(s16 x);
s16 world_near_y(s16 y);
/* Level 3 is the tall map: its climbing route crosses the vertical seam. */
#define WORLD_WRAP_Y (game.round == 2)
void video_init(void);
void video_round(void);
void video_frame(void);
void audio_tick(void);
void game_boss_clear(void);
#endif
