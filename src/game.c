#include "attract.h"
#include "ending.h"
#include "frontend.h"
#include "intro.h"
#include "boss_rush.h"
#include "round_clear.h"
#include "game_over.h"
#include "high_score.h"
#include "actor_dispatch.h"
#include "bonus.h"
#include "music.h"
#include "armor_break.h"
#include "progress.h"
#include "player_motion.h"
#include "player_death.h"
#include "player_dagger.h"
#include "reinforcement.h"
#include "edge_spawn.h"
#include "checkpoint.h"
#include "game.h"
#include "container.h"
#include "shop.h"
#include "status.h"
#include "damage.h"
#include "boss.h"
#include "assets.h"
#include "loot.h"
#include "pots.h"
#include "sentry.h"
#include "hazard.h"
#include "pickup.h"
#include "emerge.h"
#include "wisp.h"
#include "zombie.h"
#include "missile.h"
#include "statue_shell.h"
#include "npc.h"
#include "skeleton.h"
#include "world.h"
Game game;
PlayerMotion player_motion;
PlayerAttack player_attack;
static void motion_reset(void) {
    Player *p=&game.p;
    player_motion=(PlayerMotion){.scroll_x=PX(p->x)-128,.scroll_y=PX(p->y)-144,
        .screen_x=128,.screen_y=144,.selector=p->face?4:0,.previous=p->face?4:0,.ladder=p->climb};
}
static s16 absolute(s16 x) {
    return x < 0 ? -x : x;
}
static s16 bound_axis(s16 x, s16 lo, s16 hi) {
    return x < lo ? lo : x > hi ? hi : x;
}
static void zero(void *p, u16 n) {
    u8 *b = p;
    while (n--)
        *b++ = 0;
}
u8 round_ready,bonus_notice,bonus_notice_welcome;
u8 terrain(s16 x, s16 y) {
    const Round *r = &rounds[game.round];
    if(boss_rush.active)return x<RUSH_X || x>=RUSH_X+RUSH_WIDTH || y<0 || y>=RUSH_FLOOR?3:0;
    if (WORLD_WRAP_Y)y=(u16)y&(r->height-1);
    else if (y < 0)return 3;
    x=(u16)x&(r->width-1);
    if (y >= r->height)
        return 0;
    {
        u16 cell = ((y >> 4) << (r->width == 2048 ? 7 : 6)) + (x >> 4);
        u8 value=bonus_collision(cell,r->collision[cell]);
        return world_opened ? world_collision(cell,value) : value;
    }
}
/* Keep nearby objects in the same continuous lap as the camera. Terrain
   addresses wrap; actors and player motion need no teleport or state reset. */
s16 world_near_x(s16 x) {
    s16 center=(s16)(game.cam_x+128);u16 width=rounds[game.round].width;
    if(boss_rush.active)return x;
    return center+(s16)(((u16)(x-center)+width/2)&(width-1))-width/2;
}
s16 world_near_y(s16 y) {
    s16 center=(s16)(game.cam_y+112);u16 height=rounds[game.round].height;
    if(!WORLD_WRAP_Y)return y;
    return center+(s16)(((u16)(y-center)+height/2)&(height-1))-height/2;
}
static s16 camera_y(s16 y) {
    return WORLD_WRAP_Y?y:bound_axis(y,0,rounds[game.round].height-224);
}
static u8 support(s16 x, s16 y) {
    return terrain(x, y) >= 2;
}
static u8 restart_pending,loaded_round=255;
/* The view is the source scroll camera E032 (player_motion.scroll_y). It holds
   still while the hero jumps (only his screen Y moves) and returns 8 px per
   update after a higher landing. Spawning, despawning and screen-relative
   actor logic share it, as fixed 1B4C does. */
static s16 arcade_camera_y(void) {
    return camera_y((s16)player_motion.scroll_y);
}
static u8 boss_room_locked;
static s16 boss_room_left,boss_room_right;
void game_round(u8 round) {
    round_clear_reset();game_over_reset();
    music_request=0x21+(round&7);
    Player *p = &game.p;
    const Round *r = &rounds[round];
    u8 preserve=restart_pending && loaded_round==round;
    u16 restart_x=r->start_x,restart_y=r->start_y;
    if(preserve)checkpoint_lookup(round,game.cam_x,game.cam_y,&restart_x,&restart_y);
    status_new();shop_poison=0;loaded_round=round;game.round = round;
    boss_room_locked=0;
    if(frontend.debug_active && frontend.debug_zenny)game.coins=65535;
    zero(game.actors, sizeof game.actors);
    zero(game.shots, sizeof game.shots);
    if(preserve){u16 i;for(i=0;i<160;i++)game.spawned[i]&=254;world_restart();}
    else {zero(game.spawned,sizeof game.spawned);world_reset();teleporter_reset();eruption_reset();reinforcement_reset();}
    bonus_reset(preserve);
    npc_reset();
    skeleton_reset();
    emerge_reset();
    zombie_reset();
    missile_reset();statue_shell_reset();waveboss_reset();flailer_reset();reinforcement_shots_reset();edge_shots_reset();dragon_shots_reset();
    loot_reset();
    pots_round(preserve);
    container_round(round);
    if(preserve)container_actor_restart();else container_actor_reset();
    game.mode_timer = 0;
    game.boss_dead = 0;
    game.rescued = 0;
    game.time = 180;
    game.clock = 0;
    game.cam_x = restart_x;
    game.cam_y = restart_y;
    p->x = (restart_x + checkpoint_player_x) * FX;
    /* Arcade checkpoint coordinates wrap through the background address space.
       In Level 2 the boss checkpoint is Y=1008: +144 wraps to 128. */
    p->y = ((restart_y + checkpoint_player_y) & (r->height-1)) * FX;
    if(restart_y + checkpoint_player_y >= r->height)
        game.cam_y = camera_y(PX(p->y)-checkpoint_player_y);
    p->vx = p->vy = 0;
    p->climb = p->grounded = p->attack = 0;
    p->invincible = 120;
    p->face = 0;
    p->hp = progress_max_hp;
    motion_reset();game.player_low=0;player_death_reset();armor_break_reset();
    player_attack=(PlayerAttack){0};player_daggers_reset();
    if(boss_rush.active){boss_rush_prepare();motion_reset();}
    /* Source 22FE runs the notice for every round entry and life; Boss Rush is native-only. */
    round_ready=boss_rush.active?0:ROUND_READY_UPDATES;
    bonus_notice=0;
    game.mode = PLAY;
}
void game_bonus_transition(void) {
 u16 i,x=player_motion.scroll_x,y=player_motion.scroll_y;
 music_request=bonus_entered?0x21+game.round:0x2d;
 bonus_destination(game.round,bonus_entered,&x,&y,&bonus_saved_x,&bonus_saved_y);
 bonus_entered=1;bonus_animation_reset();
 zero(game.actors,sizeof game.actors);zero(game.shots,sizeof game.shots);
 for(i=0;i<160;i++)game.spawned[i]&=254;
 world_restart();npc_reset();skeleton_reset();emerge_reset();zombie_reset();
 missile_reset();statue_shell_reset();waveboss_reset();flailer_reset();
 reinforcement_shots_reset();edge_shots_reset();dragon_shots_reset();loot_reset();container_actor_restart();pots_clear();
 player_attack=(PlayerAttack){0};player_daggers_reset();armor_break_reset();
 shop_poison=0;game.p.attack=0;
 player_motion.scroll_x=x;player_motion.scroll_y=y;
 game.p.x=(s32)(u16)(x+player_motion.screen_x)*FX;
 game.p.y=(s32)(s16)(y+player_motion.screen_y)*FX;
 game.cam_x=(u16)(PX(game.p.x)-112);
 game.cam_y=arcade_camera_y();
}
Players players;
/* The waiting player's state. Work RAM is nearly full (SGDK's startup heap needs what
   is left), so it lives in the score-table scratch buffer, which is idle during a game.
   Only the "gone for good" bit of each spawn row outlives a restart, hence one bit each. */
typedef struct {
    u32 score;
    u16 coins,cam_x,cam_y;
    u8 round,lives,weapon,max_hp,keys,antidotes,spawned[20],modules[PARK_BYTES];
} Parked;
#define parked (*(Parked*)high_score_scratch())
static void park_swap(void) {
    u8 hp=progress_max_hp;
#define SWAP(live,kept) swap_bytes((u8*)&(live),(u8*)&(kept),sizeof(kept))
    SWAP(game.score,parked.score);SWAP(game.coins,parked.coins);
    SWAP(game.cam_x,parked.cam_x);SWAP(game.cam_y,parked.cam_y);
    SWAP(game.round,parked.round);SWAP(game.p.lives,parked.lives);SWAP(game.p.weapon,parked.weapon);
    SWAP(container_keys,parked.keys);SWAP(shop_antidotes,parked.antidotes);
#undef SWAP
    {
        u8 bits[20];u16 i;
        for(i=0;i<20;i++)bits[i]=0;
        for(i=0;i<160;i++)if(game.spawned[i]&2)bits[i>>3]|=1<<(i&7);
        for(i=0;i<160;i++)game.spawned[i]=(parked.spawned[i>>3]>>(i&7))&1?2:0;
        for(i=0;i<20;i++)parked.spawned[i]=bits[i];
    }
    progress_max_hp=parked.max_hp;parked.max_hp=hp;
    container_actor_swap(container_swap(pots_swap(bonus_swap(world_swap(parked.modules)))));
}
/* The waiting player takes over: a first turn starts Round 1 fresh, a later one
   resumes at that player's checkpoint with their own round state. */
static void switch_player(void) {
    u8 next=players.current^1;
    players.waiting_score=game.score;
    park_swap();
    players.current=next;
    ending_reset();
    game.p.armor=progress_initial_armor;shop_poison=0;status_reverse=0;
    if(!(players.started&(1<<next))) {
        players.started|=1<<next;
        game.score=0;game.coins=progress_initial_coins;
        game.p.lives=frontend_lives();game.p.weapon=1;
        progress_new();container_new();container_keys=0;shop_antidotes=0;
        restart_pending=0;game_round(0);
    } else {
        loaded_round=game.round;restart_pending=1;game_round(game.round);restart_pending=0;
    }
}
/* The active player's game is over for good. The other player, if still in, plays on. */
static void player_finished(void) {
    game_over_reset();
    players.out|=1<<players.current;
    if(players.count==2 && !(players.out&(2>>players.current))){switch_player();return;}
    game.mode=TITLE;frontend_return();
}
void game_new(void) {
    high_score_begin();
    players=(Players){.count=1,.started=1};
    frontend.debug_active=0;
    ending_reset();boss_rush=(BossRush){0};
    restart_pending=0;loaded_round=255;
    zero(&game, sizeof game);
    loot_new();
    container_new();
    container_keys=0;
    shop_new();
    progress_new();
    game.coins=progress_initial_coins;
    game.p.lives = frontend_lives();
    combat_difficulty=settings.difficulty;
    /* Fixed 12E8 derives the shop table index (E022) from the same DIP difficulty bits:
       Easiest=0 .. Normal=4 .. Hardest=7. Home Options use the same scale. */
    shop_difficulty=settings.difficulty;
    game.p.armor = progress_initial_armor;
    game.p.weapon = 1;
    game_round(0);
}
void game_boss_clear(void) {
 round_clear_reset();armor_break_reset();game.p.attack=0;
 player_attack=(PlayerAttack){0};player_daggers_reset();
 zero(game.actors,sizeof game.actors);zero(game.shots,sizeof game.shots);
 missile_reset();statue_shell_reset();waveboss_reset();flailer_reset();reinforcement_shots_reset();edge_shots_reset();dragon_shots_reset();loot_reset();skeleton_reset();container_actor_restart();pots_clear();
 if(boss_rush.active){game.boss_dead=1;boss_rush_win();return;}
 game.boss_dead=1;game.mode=CLEAR;game.mode_timer=0;game.sound=SND_CLEAR;
}
static void shot(s16 x, s16 y, s16 vx, s16 vy, u8 enemy, u8 kind) {
    u16 i;
    for (i = 0; i < MAX_SHOTS; i++)
        if (!game.shots[i].active) {
            Shot *s = &game.shots[i];
            s->active = 1;
            s->x = x * FX;
            s->y = y * FX;
            s->vx = vx;
            s->vy = vy;
            s->enemy = enemy;
            s->kind = kind;
            s->damage = enemy ? 1 : player_attack_damage(game.p.weapon);
            s->life = 80;
            break;
        }
}
static void actor_hit(Actor *a, u8 damage) {
    const ActorDef *d = &actor_defs[a->def];
    if (a->hit || !a->active || d->kind == CHEST || d->kind == CAPTIVE || d->kind == PICKUP || d->kind == HAZARD)
        return;
    /* Constructor families are disjoint. Matching native damage handlers
       consume the hit; no other family's handler needs to be probed. */
    if(actor_damage_routes[a->def]){
        actor_damage_routes[a->def](a-game.actors,damage);return;
    }
    if (d->kind == HIDDEN_WALL && a->state)
        return;
    a->hit = 10;
    if (a->hp > damage) {
        a->hp -= damage;
        game.sound = SND_HIT;
        return;
    }
    if (d->kind == HIDDEN_WALL) {
        hidden_break(a - game.actors);
        return;
    }
    a->active = 0;
    if(!reinforcement_kinds[a->def])game.spawned[a->source] = 2;
    game.kills++;
    progress_score(layered_boss_kinds[a->def] ? layered_boss_score : d->kind == BOSS ? 5000 : 100);
    if (!layered_boss_kinds[a->def])
        loot_spawn(drop_categories[a->def], loot_random >> 8, PX(a->x), PX(a->y));
    game.sound = SND_KILL;
    if (d->kind == BOSS) {
        game_boss_clear();
    }
}
/* Boss state is stable from the input lock through the spawn phase: actor
   updates and weapon hits run afterwards. Share one scan for both decisions. */
static u8 boss_flags(void) {
    const Actor *a=game.actors,*end=game.actors+MAX_ACTORS;
    u8 flags=0,layered=0;
    for(;a!=end;a++) {
        u8 kind;
        if(!a->active || !(kind=actor_boss_class[a->def]))continue;
        if(kind==2)layered=1;
        else {flags|=1;if(a->state==2)flags|=2;}
    }
    if(layered){if(boss_present())flags|=1;if(boss_locked())flags|=2;}
    return flags;
}
static u16 spawn_lower_bound(const Round *r,u16 x) {
    u16 lo=0,hi=r->spawn_count;
    while(lo<hi){u16 mid=(lo+hi)>>1;if(r->spawns[mid].x<x)lo=mid+1;else hi=mid;}
    return lo;
}
static void spawn_actors(u8 bosses) {
    const Round *r = &rounds[game.round];
    u16 i,j,lo=0,gap=0,resume=0;
    u16 camera=game.cam_x&(r->width-1);
    s16 left=(s16)camera-48,right=(s16)camera+304;
    u8 seam=left<0 || right>=r->width;
    s16 lap=(s16)game.cam_x-(s16)camera;
    if(boss_rush.active || (bosses&1))return;
    /* Source rows are sorted by X. Keep the original four-frame phase and
       source order, but skip rows outside the activation strip altogether. */
    if(!seam)lo=spawn_lower_bound(r,left);
    else {
        /* A wrapped activation strip is two sorted ranges, not the full map.
           Keep original source-row order and the four-tick spawn phase. */
        gap=left<0?right+1:right-r->width+1;
        resume=spawn_lower_bound(r,left<0?r->width+left:left);
        resume+=((game.frame&3)-(resume&3))&3;
    }
    i=lo+(((game.frame&3)-(lo&3))&3);
    for (; i < r->spawn_count; i += 4) {
        const Spawn *s = &r->spawns[i];
        s16 sx=s->x,sy=s->y;
        if(seam && sx>=gap && i<resume){i=resume;if(i>=r->spawn_count)break;s=&r->spawns[i];sx=s->x;sy=s->y;}
        /* Source lists include an out-of-map dormant row. Only valid map
           placements may be projected into the camera's wrapped lap. */
        if(s->x>=r->width || s->y>=r->height)continue;
        if(!seam && (s16)s->x>right)break;
        if (game.spawned[i] && !eruption_kinds[s->def] && !(game.spawned[i]==1 && zombie_kinds[s->def]))
            continue;
        sx=seam?world_near_x(sx):sx+lap;
        sy=world_near_y(sy);
        if (absolute(sx - (s16)game.cam_x - 128) > 176 ||
            absolute(sy - (s16)game.cam_y - 112) > 152)
            continue;
        if (zombie_kinds[s->def] && !zombie_prepare_variant(i,zombie_kinds[s->def]-1,&sx,&sy)) continue;
        if (!emerge_spawn_ready(i))
            continue;
        if (eruption_kinds[s->def] && !eruption_prepare(i,sx,sy))continue;
        if (reinforcement_kinds[s->def] && !reinforcement_prepare(i,sx,sy))continue;
        if (edge_spawn_kinds[s->def] && !edge_spawn_prepare(i,&sx,&sy))continue;
        if (teleporter_kinds[s->def] && !teleporter_prepare(i,&sx,&sy))continue;
        if (pair_kinds[s->def] && !pair_ready(sx,sy))continue;
        if (!npc_spawn_ready(i))
            continue;
        if(layered_boss_kinds[s->def] || hunter_kinds[s->def]==2 || waveboss_kinds[s->def] || dragon_kinds[s->def]) {
            /* Do not seal Round 5's doorway while the hero is still inside
               the four-column wall that the source terrain patch installs. */
            if(game.round==4 && !boss_rush.active && ((u16)PX(game.p.x)&(r->width-1))<1160)continue;
            world_close_boss();
            music_request=music_boss_commands[game.round];
            zero(game.actors,sizeof game.actors);zero(game.shots,sizeof game.shots);
            missile_reset();statue_shell_reset();waveboss_reset();flailer_reset();reinforcement_shots_reset();edge_shots_reset();dragon_shots_reset();loot_reset();skeleton_reset();container_actor_restart();pots_clear();
        }
        for (j = 0; j < MAX_ACTORS; j++)
            if (!game.actors[j].active) {
                Actor *a = &game.actors[j];
                zero(a, sizeof *a);
                a->active = 1;
                a->source = i;
                a->def = s->def;
                a->hp = actor_defs[s->def].hp;
                a->x = sx * FX;
                a->y = sy * FX;
                a->face = PX(game.p.x) < sx ? -1 : 1;
                a->timer = i * 7;
                if(actor_defs[a->def].kind==CHEST)container_spawn(j);
                boss_spawn(j);
                if(flailer_kinds[a->def])flailer_spawn(j);
                if(reinforcement_kinds[a->def])reinforcement_body_spawn(j);
                if(edge_spawn_kinds[a->def])edge_actor_spawn(j);
                if(waveboss_kinds[a->def])waveboss_spawn(j);
                if(dragon_kinds[a->def])dragon_spawn(j,dragon_kinds[a->def]-1);
                if(eruption_kinds[a->def])eruption_spawn(j);
                if(teleporter_kinds[a->def])teleporter_spawn(j);
                if(hunter_kinds[a->def])hunter_spawn(j,hunter_kinds[a->def]-1);
                if(crawler_kinds[a->def])crawler_spawn(j,0);
                if(statue_kinds[a->def])statue_spawn(j);
                if(pair_kinds[a->def])pair_spawn(j);
                if(boulder_kinds[a->def])boulder_spawn(j);
                npc_spawn(j);
                if (zombie_kinds[a->def]) zombie_spawn(j);
                if (wisp_kinds[a->def]) wisp_spawn(j);
                if (emerge_kinds[a->def]) emerge_spawn(j);
                if (sentry_kinds[a->def])
                    sentry_spawn(j);
                if (skeleton_kinds[a->def] != 255)
                    skeleton_spawn(j);
                if (actor_defs[s->def].kind == HIDDEN_WALL)
                    hidden_spawn(j);
                game.spawned[i] = (eruption_kinds[s->def] || reinforcement_kinds[s->def])?game.spawned[i]:pair_kinds[s->def]?2:1;
                if(layered_boss_kinds[s->def] || hunter_kinds[s->def]==2 || waveboss_kinds[s->def] || dragon_kinds[s->def])return;
                break;
            }
    }
}
static void player_step(u16 in, u16 pressed) {
    Player *p = &game.p;
    u8 raw=0;
    status_tick();
    /* A restart/teleport establishes a fresh logical camera origin. */
    if ((s16)(player_motion.scroll_x+player_motion.screen_x)!=PX(p->x) ||
        (s16)(player_motion.scroll_y+player_motion.screen_y)!=PX(p->y)) motion_reset();
    if(in&IN_RIGHT)raw|=1;
    if(in&IN_LEFT)raw|=2;
    if(in&IN_DOWN)raw|=4;
    if(in&IN_UP)raw|=8;
    if(in&IN_JUMP)raw|=32;
    if(in&IN_ATTACK)raw|=16;
    player_motion_frame=game.frame;
    /* Only the rightward takeoff from the first Level 7 step-up ledge.
     * Normalize X so the same physical ledge works across horizontal laps. */
    {
        u16 ledge_x=(u16)PX(p->x)&2047;
        player_motion_jump_assist=settings.jump_assist &&
            game.round==6 && !boss_rush.active && ledge_x>=232 && ledge_x<=272 &&
            PX(p->y)==288 && !player_motion.jumping && !player_motion.falling &&
            !player_motion.ladder && (raw&32) && (raw&3)==(status_reverse?2:1);
    }
    player_control_step(&player_motion,&player_attack,raw,status_reverse,p->weapon-1);
    if(player_attack.active)player_attack.damage=player_attack_damage(p->weapon);
    {u8 i;for(i=0;i<player_motion_sound_count;++i)game_sound(player_motion_sounds[i]);}
    player_motion_sound_count=0;
    p->x=(s32)(s16)(player_motion.scroll_x+player_motion.screen_x)*FX;
    p->y=(s32)(s16)(player_motion.scroll_y+player_motion.screen_y)*FX;
    p->vx=player_motion.vx*FX;p->vy=player_motion.vy*FX+player_motion.fraction;
    p->climb=player_motion.ladder;
    p->grounded=!player_motion.jumping && !player_motion.falling && !p->climb;
    p->face=((player_motion.selector+1)&4)!=0;
    reinforcement_player_low=player_motion.low;
    game.player_low=player_motion.low && !player_motion.jumping;
    if(p->invincible)--p->invincible;
    p->attack=player_attack.active;
    if(boss_rush.active)p->x=bound_axis(PX(p->x),RUSH_X,RUSH_X+RUSH_WIDTH-32)*FX;
    if(player_attack.launch && !shop_poison) {
        player_daggers_launch(PX(p->x),PX(p->y),(player_attack.selector+1)&4,player_motion.low);
        player_attack.launch=0;
    }
    player_daggers_step();
    if (!WORLD_WRAP_Y && PX(p->y) > rounds[game.round].height + 32) {
        if(p->exploration){
            /* Recover from a bottomless fall without consuming a life. */
            restart_pending=1;game_round(game.round);restart_pending=0;return;
        }
        p->invincible = 0;
        p->hp = 1;
        p->armor = 0;
        player_hurt(1);
    }
}
static void screen_attack(void) {
    flailer_weapons_clear_attack();reinforcement_shots_reset();edge_shots_reset();dragon_shots_reset();
    container_traps_screen_attack();
    u16 j;
    for(j=0;j<MAX_MISSILES;j++)missile_hit(j,255);
    for (j = 0; j < MAX_ACTORS; j++) {
        Actor *a = &game.actors[j];
        if (!a->active || !screen_attack_targets[a->def]) continue;
        if (a->state && (edge_spawn_kinds[a->def] || reinforcement_kinds[a->def] || skeleton_kinds[a->def] != 255 || sentry_kinds[a->def] || emerge_kinds[a->def] || wisp_kinds[a->def] || zombie_kinds[a->def] || layered_boss_kinds[a->def] || stone_kinds[a->def] || boulder_kinds[a->def] || pair_kinds[a->def] || statue_kinds[a->def] || crawler_kinds[a->def] || hunter_kinds[a->def] || teleporter_kinds[a->def])) continue;
        a->hit = 0;
        a->hp = 1;
        a->life = 1;
        if(edge_spawn_kinds[a->def])edge_screen_attack(j);
        else if(reinforcement_kinds[a->def])reinforcement_screen_attack(j);
        else if(flailer_kinds[a->def])flailer_screen_attack(j);
        else if(dragon_kinds[a->def])dragon_screen_attack(j);
        else if(waveboss_kinds[a->def])waveboss_screen_attack(j);
        else if(eruption_kinds[a->def]){a->active=0;game.spawned[a->source]^=1;}
        else if(teleporter_kinds[a->def])teleporter_screen_attack(j);
        else if(hunter_kinds[a->def])hunter_screen_attack(j);
        else if(crawler_kinds[a->def])crawler_screen_attack(j);
        else if(statue_kinds[a->def])statue_screen_attack(j);
        else actor_hit(a, 200);
    }
}
__attribute__((noinline)) static void actor_step_fallback(u16 i) {
    Actor *a = &game.actors[i];
    const ActorDef *d = &actor_defs[a->def];
    Player *p = &game.p;
    s16 x, y, dx, dy;
    u8 close;
    if (a->hit)
        --a->hit;
    a->timer++;
    if (layered_boss_kinds[a->def]) {
        boss_step(i);
        if (!a->state && (!boss_vulnerable(i) || (game.frame&1)) && actor_contact(i)) player_hurt_from(boss_contact_damage(i),PX(a->x));
        return;
    }
    if (pair_kinds[a->def]) {
        pair_step(i);
        if(a->active && pair_vulnerable(i) && !(game.frame&1) && actor_contact(i))player_hurt_from(actor_damage[a->def],PX(a->x));
        return;
    }
    if(dragon_kinds[a->def]){dragon_step(i,dragon_projectile_spawn);
        /* The final dragon's 64-pixel body must stay above the palace floor.
           Its source steering uses viewport Y, which follows the player here. */
        if(game.round==7 && !boss_rush.active && a->active && a->state!=2 && a->y>192*FX && terrain(PX(a->x)+64,256)>=2){a->y=192*FX;a->vy=0;}
        if(a->active && dragon_player_contact(i))player_hurt_from(actor_damage[a->def],PX(a->x));return;}
    /* These families integrate source edge checks themselves, including the
       dynamic suppression flag. Do not preempt them with the broad fallback. */
    switch(actor_dispatch[a->def].behavior) {
    case BEHAVIOR_EDGE:case BEHAVIOR_REINFORCEMENT:case BEHAVIOR_FLAILER:
    case BEHAVIOR_TELEPORTER:case BEHAVIOR_HUNTER:case BEHAVIOR_CRAWLER:
    case BEHAVIOR_WISP:break;
    default:
        x=PX(a->x);y=PX(a->y);
        if(!boss_rush.active && skeleton_kinds[a->def]==255 &&
           (absolute(x-(s16)game.cam_x-128)>352 || absolute(y-(s16)game.cam_y-112)>300)) {
            game.spawned[a->source]&=254;a->active=0;return;
        }
    }
    switch(actor_dispatch[a->def].behavior) {
    case BEHAVIOR_EDGE: {
        edge_actor_step(i);
        if(a->active && (game.frame&1) && actor_contact(i) && edge_actor_contact(i))player_hurt_from(2,PX(a->x));
        return;
    }
    case BEHAVIOR_REINFORCEMENT: {
        reinforcement_body_step(i);
        if(a->active && reinforcement_body_contact(i) && (game.frame&1) && actor_contact(i))player_hurt_from(actor_damage[a->def],PX(a->x));
        return;
    }
    case BEHAVIOR_FLAILER: {
        flailer_step(i);
        if(a->active && flailer_vulnerable(i) && (game.frame&1) && actor_contact(i))player_hurt_from(actor_damage[a->def],PX(a->x));
        return;
    }
    case BEHAVIOR_WAVEBOSS: {
        waveboss_step(i);
        if(a->active && waveboss_contact(i) && waveboss_player_contact(i))player_hurt_from(actor_damage[a->def],PX(a->x));
        return;
    }
    case BEHAVIOR_ERUPTION: {
        eruption_step(i);
        if(a->active && eruption_contact(i) && (game.frame&1) && actor_contact(i)){
            if(eruption_kinds[a->def]>=3)status_poison_contact();
            player_hurt_from(actor_damage[a->def],PX(a->x));
        }
        return;
    }
    case BEHAVIOR_TELEPORTER: {
        teleporter_step(i);
        if(a->active && teleporter_contact(i) && (game.frame&1) && actor_contact(i))player_hurt_from(actor_damage[a->def],PX(a->x));
        return;
    }
    case BEHAVIOR_HUNTER: {
        hunter_step(i);
        if(a->active && hunter_contact(i) && (game.frame&1) && actor_contact(i))player_hurt_from(actor_damage[a->def],PX(a->x));
        return;
    }
    case BEHAVIOR_STATUE: {
        statue_step(i);
        if(a->active && statue_contact(i) && (game.frame&1) && actor_contact(i))player_hurt_from(actor_damage[a->def],PX(a->x));
        return;
    }
    case BEHAVIOR_BOULDER: {
        boulder_step(i);
        if (a->active && boulder_damage(i) && (game.frame&1) && actor_contact(i)) player_hurt_from(boulder_damage(i),PX(a->x));
        return;
    }
    case BEHAVIOR_STONE: {
        boss_step(i);
        if (!a->state && (!boss_vulnerable(i) || (game.frame&1)) && actor_contact(i)) player_hurt_from(boss_contact_damage(i),PX(a->x));
        return;
    }
    case BEHAVIOR_EMERGE: {
        if (emerge_step(i)) {
            status_poison_contact();
            player_hurt_from(actor_damage[a->def],PX(a->x));
        }
        return;
    }
    case BEHAVIOR_HAZARD: {
        hazard_step(i);
        return;
    }
    default:break;
    }
    x=PX(a->x);y=PX(a->y);
    if (d->kind == HIDDEN_WALL) {
        if(!a->state)return;
        if (hidden_step(i))
            screen_attack();
        return;
    }
    if (pickup_kinds[a->def]) {
        if (pickup_step(i)) screen_attack();
        return;
    }
    /* These families use pre-movement contact. Earlier native families perform
       their own contact checks after movement and need no duplicate query. */
    x=PX(a->x);y=PX(a->y);
    close=actor_contact(i);
    if (sentry_kinds[a->def]) {
        sentry_step(i);
        if (a->active && !a->state && close) {
            /* Source contact 0x26 poisons before the zero-damage hurt callback. */
            status_poison_contact();
            player_hurt_from(actor_damage[a->def],PX(a->x));
        }
        return;
    }
    if (skeleton_kinds[a->def] != 255) {
        skeleton_step(i);
        if (a->active && !a->state && close)
            player_hurt_from(actor_damage[a->def],PX(a->x));
        return;
    }
    if (d->kind == CAPTIVE) {
        npc_step(i, close);
        return;
    }
    if (d->kind == CHEST) {
        container_step(i,close);return;
    }
    if (d->kind == HAZARD) {
        if (close)
            player_hurt_from(actor_damage[a->def],PX(a->x));
        return;
    }
    dx=PX(p->x)-x;dy=PX(p->y)-y;
    if (d->kind == FLYER) {
        a->vx = dx < 0 ? -256 : 256;
        a->vy = dy < 0 ? -128 : 128;
        a->x += a->vx;
        a->y += a->vy;
    } else if (d->kind == TURRET) {
        if (a->timer % 100 == 0) {
            a->face = dx < 0 ? -1 : 1;
            shot(x + 16, y + 12, a->face * 640, 0, 1, 2);
        }
    } else if (d->kind == ROCK) {
        if (absolute(dx) < 64)
            a->state = 1;
        if (a->state) {
            a->vy += 48;
            a->y += a->vy;
            if (support(x + 8, PX(a->y) + 16)) {
                a->active = 0;
                game.spawned[a->source] = 2;
            }
        }
    } else {
        s16 speed = d->kind == BOSS ? 256 : 128;
        s16 oldfeet = y + 32, newfeet;
        u8 edge;
        if (d->kind == BOSS) {
            a->face = dx < 0 ? -1 : 1;
            if (a->timer % 75 == 0) {
                shot(x + 16, y + 16, a->face * 768, -64, 1, 2);
                shot(x + 16, y + 16, a->face * 640, 128, 1, 2);
            }
            if (a->timer % 120 == 0)
                a->vy = -1024;
        } else if (a->timer % 64 == 0)
            a->face = dx < 0 ? -1 : 1;
        edge = terrain(x + (a->face > 0 ? 28 : 3), y + 20) == 3;
        if (edge || (support(x + 16, y + 33) && !support(x + 16 + a->face * 18, y + 34)))
            a->face = -a->face;
        a->vx = a->face * speed;
        a->x += a->vx;
        a->vy += 48;
        if (a->vy > 1280)
            a->vy = 1280;
        newfeet = PX(a->y + a->vy) + 32;
        if (a->vy >= 0 && ((oldfeet & 15) == 0 || newfeet / 16 != oldfeet / 16) &&
            support(PX(a->x) + 16, newfeet)) {
            a->y = ((newfeet & ~15) - 32) * FX;
            a->vy = 0;
        } else
            a->y += a->vy;
        if (d->kind == WALKER && absolute(dx) < 80 && absolute(dy) < 24 && a->timer % 95 == 0)
            shot(x + 16, y + 16, (dx < 0 ? -1 : 1) * 640, 0, 1, 2);
    }
    if (close)
        player_hurt_from(actor_damage[a->def],PX(a->x));
}
/* Common crowded-scene families avoid the large fallback dispatch prologue.
   Their native motion, contact order, and retirement rules are unchanged. */
__attribute__((noinline)) static void actor_common_step(u16 i) {
    Actor *a=&game.actors[i];
    u16 behavior=actor_dispatch[a->def].behavior;
    if(a->hit)--a->hit;
    a->timer++;
    if(behavior==BEHAVIOR_WISP) {
        wisp_step(i);
        if(a->active && (game.frame&1) && player_contact(PX(a->x)+8,PX(a->y)+8,12,12))player_hurt_from(actor_damage[a->def],PX(a->x));
    } else if(behavior==BEHAVIOR_CRAWLER) {
        crawler_step(i);
        if(a->active && crawler_contact(i) && !(game.frame&1) && actor_contact(i)) {
            if(crawler_kinds[a->def]!=3 || status_poison_cloud_contact())player_hurt_from(actor_damage[a->def],PX(a->x));
        }
    } else {
        if(!boss_rush.active && skeleton_kinds[a->def]==255 &&
           (absolute(PX(a->x)-(s16)game.cam_x-128)>352 || absolute(PX(a->y)-(s16)game.cam_y-112)>300)) {
            game.spawned[a->source]&=254;a->active=0;return;
        }
        zombie_step(i);
        if((game.frame&1) && zombie_contact_enabled(i) && actor_contact(i))player_hurt_from(actor_damage[a->def],PX(a->x));
    }
}
/* Dispatch before entering the register-heavy native family routines. In
   particular, skeletons must not traverse the generic family's full prologue. */
__attribute__((noinline)) static void actor_skeleton_step(u16 i) {
    Actor *a=&game.actors[i];u8 close;
    if(a->hit)--a->hit;
    a->timer++;
    close=actor_contact(i);
    skeleton_step(i);
    if(a->active && !a->state && close)player_hurt_from(actor_damage[a->def],PX(a->x));
}
/* Static world objects dominate crowded maps. Keep their small dispatch out
   of the native-enemy fallback, while retaining retirement and contact order. */
__attribute__((noinline)) static void actor_world_step(u16 i) {
    Actor *a=&game.actors[i];
    u8 kind=actor_defs[a->def].kind;
    s16 x=PX(a->x),y=PX(a->y);
    if(a->hit)--a->hit;
    a->timer++;
    if(!boss_rush.active &&
       (absolute(x-(s16)game.cam_x-128)>352 || absolute(y-(s16)game.cam_y-112)>300)) {
        game.spawned[a->source]&=254;a->active=0;return;
    }
    if(kind==HIDDEN_WALL) {
        if(a->state && hidden_step(i))screen_attack();
    } else if(kind==CAPTIVE)npc_step(i,actor_contact(i));
    else container_step(i,actor_contact(i));
}
static void actor_step(u16 i,u16 pressed) {
    static void (*const updates[])(u16)={actor_step_fallback,actor_skeleton_step,actor_common_step,actor_world_step};
    (void)pressed;
    updates[actor_update_class[game.actors[i].def]](i);
}
static void boss_wall_clip(Actor *a,s32 old_x,s32 old_y) {
    u8 is_dragon,is_wave;s16 width,height,x,y;
    if(!a->active || a->state==2)return;
    is_dragon=dragon_kinds[a->def]!=0;is_wave=waveboss_kinds[a->def]!=0;
    if(!is_dragon && !is_wave && !layered_boss_kinds[a->def] && hunter_kinds[a->def]!=2)return;
    width=is_dragon?128:is_wave?64:32;height=is_dragon||is_wave?64:32;
    x=PX(a->x);y=PX(a->y);
    if(x!=PX(old_x) && (terrain(x+8,y+height/2)==3 || terrain(x+width-8,y+height/2)==3))a->x=old_x;
    /* Dragon vertical motion follows the source viewport steering (fixed
       4076-408B), not terrain. Clipping it can stall recovery forever above
       the restored Round 6 closure before its Y>=112 callback is reached. */
    if(is_dragon)return;
    x=PX(a->x);
    if(y>PX(old_y) && terrain(x+width/2,y+height)==3)a->y=old_y;
    else if(y<PX(old_y) && terrain(x+width/2,y+8)==3)a->y=old_y;
}
static u8 weapon_target(u16 j) {
    ActorVulnerable check;
    if(!game.actors[j].active)return 0;
    check=actor_vulnerable[game.actors[j].def];
    return !check || check(j);
}
static u8 weapon_contact(u16 j,s16 x,s16 y,u8 dagger) {
    Actor *a=&game.actors[j];
    if(actor_contact_pool[a->def]!=32 && actor_contact_pool[a->def]!=48 && !(game.frame&1))return 0;
    if(dragon_kinds[a->def])return dragon_weapon_contact(j,x,y,dagger);
    if(waveboss_kinds[a->def])return waveboss_weapon_contact(j,x,y,dagger);
    return (dagger?actor_dagger_contact(j,x,y):actor_chain_contact(j,x,y))?2:0;
}
/* Captured immediately before projectile collisions; hit callbacks only mutate
   their own pools, so an empty family stays empty throughout this pass. */
static u8 weapon_pools(void) {
    /* Conservative flags include allocations later than the pool update.
       Blasts/non-hittable dragon shots may cause a harmless extra scan. */
    return (dragon_shots_occupied?1:0) | (edge_shots_occupied?2:0) |
           (flailer_weapons_occupied?4:0) | (shell_pools_occupied[1]?8:0) |
           (shell_pools_occupied[0]?16:0) | (missiles_occupied?32:0);
}

static u8 weapon_projectile(s16 x,s16 y,u8 damage,u8 dagger,u8 pools) {
    return ((pools&1) && dragon_shot_hit(x,y,damage,dagger)) || ((pools&2) && edge_shot_hit(x,y,damage,dagger)) ||
        ((pools&4) && flailer_weapon_hit(x,y,dagger)) || ((pools&8) && hunter_shell_hit_at(x,y,dagger)) ||
        ((pools&16) && statue_shell_hit_at(x,y,dagger)) || ((pools&32) && missile_hit_at(x,y,damage,dagger));
}
static void player_weapons_contact(void) {
    u16 i,j,k,dagger_count=0;u8 dagger_slots[PLAYER_DAGGERS];
    s16 chain_x[7],player_x;u8 chain_left;
    u8 damage=player_attack.damage,pools;
    s16 y=PX(game.p.y)+(player_motion.jumping || player_motion.ladder || !(player_motion.selector&3)?6:14);
    if(player_attack.hit)return;
    for(i=0;i<PLAYER_DAGGERS;i++)if(player_daggers[i].active==1)dagger_slots[dagger_count++]=i;
    if(!player_attack.count && !dagger_count)return;
    /* Chain geometry is shared by every target and the later pot/projectile
       passes. Resolve each link once instead of rebuilding it per actor. */
    if(player_attack.count){
        player_x=PX(game.p.x);chain_left=((player_attack.selector+1)&4)!=0;
        for(i=0;i<player_attack.count;i++)chain_x[i]=player_x+(chain_left?-16-16*i:32+16*i);
    }
    /* Each source actor checks every extended link, then the nine daggers. */
    for(j=0;j<MAX_ACTORS;j++) {
        Actor *a=&game.actors[j];
        u8 chain_hit=0,pool,fast,offset=0;
        s16 ax=0,ay=0;u16 width=0,height=0;
        if(!a->active || !actor_weapon_enabled[a->def])continue;
        pool=actor_contact_pool[a->def];
        fast=(pool==32 || pool==48) && !dragon_kinds[a->def] && !waveboss_kinds[a->def];
        /* The native small/medium loaders share one actor rectangle. Decode it
           once for all links/daggers, retaining source byte-coordinate wrapping
           and alternating dagger parity. Boss-specific weak points stay native. */
        if(fast) {
            /* Without extended links, the other dagger parity cannot hit this
               family. Skip its geometry and vulnerability dispatch entirely. */
            if(!player_attack.count && (game.frame&1)!=(pool==48))continue;
            ax=PX(a->x)-game.cam_x;ay=PX(a->y)-game.cam_y;
            if((u16)ax>=256 || (pool==48 && (u16)ay>=256))continue;
            offset=pool==48?8:0;ax=(u8)ax;ay=(u8)ay;
            width=actor_contact_half_width[a->def];height=actor_contact_half_height[a->def];
        }
        if(!weapon_target(j))continue;
        for(i=0;i<player_attack.count;i++) {
            s16 x=chain_x[i];u8 contact;
            if(fast) {
                s16 dx=(u8)(x-game.cam_x-offset)-ax,dy=(u8)(y-game.cam_y-offset)-ay;
                contact=((u16)(dx+width+8)<=2*(width+8) && (u16)(dy+height+4)<=2*(height+4))?2:0;
            } else contact=weapon_contact(j,x,y,0);
            if(contact) {
                if(contact==2)actor_hit(&game.actors[j],damage);
                player_attack_hit(&player_attack);chain_hit=1;break;
            }
        }
        if(!fast || (game.frame&1)==(pool==48))for(k=0;k<dagger_count;k++) {
            PlayerDagger *p=&player_daggers[i=dagger_slots[k]];u8 contact;
            if(p->active!=1)continue;
            if(fast) {
                s16 sx=p->x-game.cam_x,dx,dy;
                if((u16)sx>=256)continue;
                dx=(u8)(sx-offset)-ax;dy=(u8)(p->y-game.cam_y-offset)-ay;
                contact=((u16)(dx+width+dagger_width)<=2*(width+dagger_width) && (u16)(dy+height+dagger_height)<=2*(height+dagger_height))?2:0;
            } else contact=weapon_contact(j,p->x,p->y,1);
            if(contact) {
                if(contact==2)actor_hit(&game.actors[j],damage>1?damage>>1:1);
                player_dagger_hit(i,contact==1 || actor_dagger_effect[game.actors[j].def]);
            }
        }
        if(chain_hit)return;
    }
    if(player_attack.count || !(game.frame&1)){
        pots_prepare_weapons();
        for(i=0;i<player_attack.count;i++){
            s16 x=chain_x[i];
            if(pots_weapon(x,y,0)){player_attack_hit(&player_attack);return;}
        }
        for(i=0;i<PLAYER_DAGGERS;i++)if(player_daggers[i].active==1 && pots_weapon(player_daggers[i].x,player_daggers[i].y,1))player_dagger_hit(i,0);
    }
    pools=weapon_pools();
    if(!pools)return;
    for(i=0;i<player_attack.count;i++) {
        s16 x=chain_x[i];
        if(weapon_projectile(x,y,damage,0,pools)){player_attack_hit(&player_attack);return;}
    }
    for(i=0;i<PLAYER_DAGGERS;i++) {
        PlayerDagger *p=&player_daggers[i];
        if(p->active==1 && weapon_projectile(p->x,p->y,damage,1,pools))player_dagger_hit(i,0);
    }
}
static void shots_step(void) {
    u16 i, j, wall_count = 65535;
    u8 wall_slots[MAX_ACTORS];
    for (i = 0; i < MAX_SHOTS; i++) {
        Shot *s = &game.shots[i];
        s16 x, y;
        if (!s->active)
            continue;
        s->x += s->vx;
        s->y += s->vy;
        x = PX(s->x);
        y = PX(s->y);
        if (!s->enemy) {
            u16 k;
            if (wall_count == 65535) {
                wall_count = 0;
                for (j = 0; j < MAX_ACTORS; j++) {
                    Actor *a = &game.actors[j];
                    if (a->active && actor_defs[a->def].kind == HIDDEN_WALL && !a->state)
                        wall_slots[wall_count++] = j;
                }
            }
            for (k = 0; k < wall_count; k++) {
                Actor *a = &game.actors[wall_slots[k]];
                if (!a->state && absolute(x - PX(a->x) - 8) < 12 &&
                    absolute(y - PX(a->y) - 8) < 20) {
                    actor_hit(a, s->damage);
                    s->active = 0;
                    break;
                }
            }
            if (!s->active)
                continue;
        }
        if (!--s->life || absolute(x - (s16)game.cam_x - 128) > 176 ||
            absolute(y - (s16)game.cam_y - 112) > 152 || terrain(x, y) == 3) {
            s->active = 0;
            continue;
        }
        if (s->enemy) {
            if (absolute(x - PX(game.p.x) - 16) < 12 && absolute(y - PX(game.p.y) - 16) < 14) {
                player_hurt_from(s->damage,x);
                s->active = 0;
            }
        } else if(dragon_shot_hit(x,y,s->damage,s->kind) || edge_shot_hit(x,y,s->damage,s->kind) || flailer_weapon_hit(x,y,s->kind) || hunter_shell_hit_at(x,y,s->kind) || statue_shell_hit_at(x,y,s->kind) || missile_hit_at(x,y,s->damage,s->kind))s->active=0;
        else
            for (j = 0; j < MAX_ACTORS; j++) {
                Actor *a = &game.actors[j];
                if(a->active && dragon_kinds[a->def]){
                    u8 contact=dragon_weapon_contact(j,x,y,s->kind==1);
                    if(contact){if(contact==2)actor_hit(a,s->kind==1?(s->damage>1?s->damage>>1:1):s->damage);s->active=0;break;}
                    continue;
                }
                if(a->active && waveboss_kinds[a->def]){
                    u8 contact=waveboss_weapon_contact(j,x,y,s->kind==1);
                    if(contact){if(contact==2)actor_hit(a,s->kind==1?(s->damage>1?s->damage>>1:1):s->damage);s->active=0;break;}
                    continue;
                }
                if (a->active && (s->kind==1?actor_dagger_contact(j,x,y):
                    (absolute(x - PX(a->x) - 16) < 20 && absolute(y - PX(a->y) - 16) < 20))) {
                    u8 k = actor_defs[a->def].kind;
                    if (k == CHEST || k == CAPTIVE || k == PICKUP || k == HAZARD || k == HIDDEN_WALL)
                        continue;
                    if (waveboss_kinds[a->def] && !waveboss_vulnerable(j))continue;
                    if (flailer_kinds[a->def] && !flailer_vulnerable(j))continue;
                    if (reinforcement_kinds[a->def] && !reinforcement_body_vulnerable(j))continue;
                    if (edge_spawn_kinds[a->def] && !edge_actor_vulnerable(j))continue;
                    if (eruption_kinds[a->def])continue;
                    if (teleporter_kinds[a->def] && !teleporter_vulnerable(j))continue;
                    if (hunter_kinds[a->def] && !hunter_vulnerable(j))continue;
                    if (crawler_kinds[a->def] && !crawler_vulnerable(j))continue;
                    if (statue_kinds[a->def] && !statue_vulnerable(j))continue;
                    if (pair_kinds[a->def] && !pair_vulnerable(j))continue;
                    if ((layered_boss_kinds[a->def] || stone_kinds[a->def]) && !boss_vulnerable(j)) continue;
                    if (zombie_kinds[a->def] && !zombie_vulnerable(j)) continue;
                    if (emerge_kinds[a->def] && !emerge_vulnerable(j))
                        continue;
                    actor_hit(a, s->kind==1?(s->damage>1?s->damage>>1:1):s->damage);
                    s->active = 0;
                    break;
                }
            }
    }
}
/* Start during a game: a tap adds a credit, a hold of START_HOLD_PAUSE updates
   pauses, and any Start press resumes. start_used blocks the credit once a press
   has paused or resumed, and covers a Start still held from the title. */
#define START_HOLD_PAUSE 30
static u8 start_hold,start_used=1;
static void game_tick_step(u16 input) {
    /* Debug protection follows the session, independently of mutable player
       state. Ordinary Play and Boss Rush clear the debug session at startup. */
    if(frontend.debug_active){game.p.exploration=frontend.debug_invincible;if(frontend.debug_zenny)game.coins=65535;}
    u16 pressed = input & ~game.previous_input, released = game.previous_input & ~input;
    Player *p = &game.p;
    game.previous_input = input;
    game.sound = 0;
    game.frame++;
    loot_random_tick();
    if (game.mode == TITLE) {
        u8 start=frontend_step(pressed);
        attract_step();
        if(start){
            attract_reset();game_new();game.previous_input=input;
            if(start==1)players.count=frontend.players;
            if(start==2){boss_rush.active=1;progress_max_hp=4;game_round(7);game.previous_input=input;}else if(start==3){frontend.debug_active=1;game.p.exploration=frontend.debug_invincible;game_round(frontend.level);game.previous_input=input;}else intro_start();
        }
        return;
    }
    if(game.mode==INTRO){if(intro_step(pressed)){game.frame=0;game_round(0);game.previous_input=input;}return;}
    if(pressed&IN_START){start_hold=0;start_used=0;}
    if(input&IN_START){if(start_hold<255)start_hold++;}
    else if(released&IN_START){
        if(!start_used && start_hold<START_HOLD_PAUSE)frontend_add_credit();
        start_used=1;
    }
    if (game.mode == PAUSED) {
        if (pressed & IN_START){start_used=1;game.mode = PLAY;}
        return;
    }
    pressed&=~IN_START;
    if(game.mode!=ENDING && game.mode!=GAMEOVER)bonus_tick();
    if (game.mode == RESCUE) {
        npc_rescue_tick();
        return;
    }
    if (game.mode == SHOP) {
        shop_move(pressed);
        if (pressed & IN_ATTACK) {
            u8 item=shop_grid[game.shop_item];
            if(item==11)game.mode=PLAY;
            else {u8 status=shop_poison || status_reverse;
                if(shop_buy(item) && item==10 && status)player_attack.launch=0;}
        }
        if (pressed & (IN_START | IN_JUMP))game.mode = PLAY;
        if(game.mode==PLAY){boss_rush_shop_exit();game.previous_input=input;}
        return;
    }
    if (game.mode == PLAY || game.mode == DEAD)armor_break_step();
    if (game.mode == DEAD) {
        if(player_death.active) {
            player_attack=(PlayerAttack){0};
            player_daggers_step();
            if(!player_death_step()){if(game.mode_timer)--game.mode_timer;return;}
            game.mode_timer=0;
        }
        if (game.mode_timer)
            --game.mode_timer;
        else {
            p->armor=progress_initial_armor;shop_poison=0;status_reverse=0;
            if(p->lives && !(frontend.debug_active && frontend.debug_lives))p->lives--;
            if(p->lives && players.count==2 && !(players.out&(2>>players.current)))switch_player();
            else if(p->lives) {restart_pending=1;game_round(game.round);restart_pending=0;}
            else {game.mode=GAMEOVER;game_over_start();}
        }
        return;
    }
    if (game.mode == CLEAR) {
        if(!round_clear.active) {
            if(player_motion.jumping || player_motion.falling || player_motion.ladder) {
                player_step(player_motion.ladder?IN_DOWN:0,0);
                /* Keep the current horizontal lap while descending to victory.
                   Absolute map bounds jump the camera after a wrapped approach. */
                game.cam_x=boss_rush.active?bound_axis(PX(p->x)-112,RUSH_X,RUSH_X+RUSH_WIDTH-256):boss_room_locked?bound_axis(PX(p->x)-112,boss_room_left,boss_room_right-256):(u16)(PX(p->x)-112);
                game.cam_y=arcade_camera_y();
                return;
            }
            round_clear_start();
        }
        if(round_clear_step()) {
            if(game.round<7)game_round(game.round+1);
            else {game.mode=ENDING;ending_start();ending_step();}
        }
        return;
    }
    if (game.mode == GAMEOVER) {
        u8 action;
        if(!game_over.phase)game_over_start();
        if(game_over.phase==1 && game_over.remaining==1 &&
           (ending.complete || !settings.continues)) {
            player_finished();return;
        }
        /* The countdown runs with no credit left: a tap of Start adds one, then A continues. */
        action=game_over_step(frontend_continue()?input:0);
        if(action==1) {
            frontend_spend();game.score=0;p->lives=frontend_lives();
            restart_pending=1;game_round(game.round);restart_pending=0;
            game.previous_input=input;
        } else if(action==2) {
            player_finished();
        }
        return;
    }
    if (game.mode == ENDING) {
        if(!ending.active)ending_start();
        if(ending_step()){game.p.lives=0;game.mode=GAMEOVER;game_over_start();}
        return;
    }
    /* The source starts the round clock (task 2B20) and play only after the notice. */
    if(round_ready){--round_ready;return;}
    /* Play stays stopped through the whole dungeon transition; the move happens as the screen blanks. */
    if(bonus_notice){if(--bonus_notice==BONUS_NOTICE_BLANK)game_bonus_transition();return;}
    /* Only the update the hold reaches its length: a Start held through a
       notice or a continue does not pause later. */
    if (start_hold==START_HOLD_PAUSE && !start_used) {
        start_used=1;game.mode = PAUSED;
        return;
    }
    world_tick();
    u8 bosses=boss_flags();
    /* These arenas are wider than one viewport. Bound the room, not the
       camera position on the frame that happened to activate its boss. */
    boss_room_locked=!boss_rush.active && (game.round==2 || game.round==4) && (bosses&1);
    if(boss_room_locked) {
        /* Project the room into the player's current horizontal map lap,
           just like spawned actors. Absolute source coordinates would move
           a wrapped arrival a whole map-width away from its boss. */
        boss_room_left=world_near_x(game.round==2?576:1152);
        boss_room_right=boss_room_left+384;
    }
    /* A defeated boss does not freeze the hero. Source 5A38 only disables
       contact (boss_dead); MAME shows Round 1 walking and jumping through the
       whole death animation until the round-clear callback 5A4F. */
    player_step(input, pressed);
    if (game.mode != PLAY)
        return;
    if(boss_room_locked) {
        s16 left=boss_room_left+8,right=boss_room_right-32;
        if(p->x<(s32)left*FX){p->x=(s32)left*FX;if(p->vx<0)p->vx=0;}
        if(p->x>(s32)right*FX){p->x=(s32)right*FX;if(p->vx>0)p->vx=0;}
        /* Clipping is a horizontal correction, not a teleport. Keep the
           controller origin aligned so the next tick retains jump/gravity
           and button history instead of launching another jump. */
        player_motion.scroll_x=PX(p->x)-player_motion.screen_x;
    }
    pots_tick(bosses);
    if(loot_active_end)loot_tick();
    {
    u8 moving_missiles=(missiles_occupied?missile_tick():0);
    u8 shells=(shell_pools_occupied[0]?statue_shell_tick():0);shells|=(shell_pools_occupied[1]?hunter_shell_tick():0);
    if(shells){u16 i;for(i=0;i<MAX_STATUE_SHELLS;i++) {
        if(hunter_shells[i].active && !game.p.invincible && hunter_shell_player_contact(i,0))hunter_shell_contact(i);
        if(hunter_blasts[i].active && hunter_shell_player_contact(i,1))player_hurt_from(1,hunter_blasts[i].x);
        if(statue_shells[i].active && !game.p.invincible && statue_shell_player_contact(i,0))statue_shell_contact(i);
        if(statue_blasts[i].active && statue_shell_player_contact(i,1))player_hurt_from(1,statue_blasts[i].x);
    }}
    {
    u8 traps=(container_traps_occupied?container_traps_tick():0),seeds=(waveboss_seeds_occupied?waveboss_seeds_tick():0);
    u8 flailers=(flailer_weapons_occupied?flailer_weapons_tick():0),reinforcements=(reinforcement_shots_occupied?reinforcement_shots_step():0);
    u8 edges=(edge_shots_occupied?edge_shots_step():0),dragons=(dragon_shots_occupied?dragon_shots_step():0);
    /* Seeds and dragon shots can create container waves after the trap update.
       Keep the later contact scan in those cases, including new entries. */
    traps|=seeds|dragons;
    if(dragons){u16 i;for(i=0;i<24;i++)if(dragon_shots[i].active && dragon_shot_contact(i))player_hurt_from(1,dragon_shots[i].x);}
    if(edges){u16 i;for(i=0;i<24;i++){u8 damage;if(!edge_shots[i].active)continue;damage=edge_shot_contact(i);if(damage)player_hurt_from(damage,edge_shots[i].x);}}
    if(reinforcements){u16 i;for(i=0;i<24;i++)if(reinforcement_shots[i].active && reinforcement_shot_contact(i))player_hurt_from(1,reinforcement_shots[i].x);}
    if(flailers){u16 i;for(i=0;i<flailers;i++){u8 contact;if(!flailer_weapons[i].active)continue;contact=flailer_weapon_contact(i);if(contact==1)player_hurt_from(1,flailer_weapons[i].x);else if(contact==2 && status_poison_cloud_contact())player_hurt_from(2,flailer_weapons[i].x);}}
    if(traps){u16 i;for(i=0;i<container_traps_occupied;i++){u8 contact;if(!container_traps[i].active)continue;contact=container_trap_contact(i);if(contact==1)player_hurt_from(1,container_traps[i].x);else if(contact==2 && !game.p.invincible)status_reverse_contact();}}
    }
    if(moving_missiles){
        u16 i;for(i=0;i<moving_missiles;i++) {
            Missile *m=&missiles[i];
            if(m->active && missile_player_contact(i))player_hurt_from(m->damage,m->x);
        }
    }
    }
    {
        u16 i;u32 active=(skeleton_weapons_occupied?skeleton_weapons_tick():0);
        for (i=0;active;i++,active>>=1)if(active&1) {
            u8 damage = skeleton_weapon_contact(i);
            if (damage) {s16 wx,wy;skeleton_weapon_frame(i,&wx,&wy);player_hurt_from(damage,wx);}
        }
    }
    if (game.mode != PLAY)
        return;
    if(!boss_rush.active && bonus_contact()){bonus_notice=BONUS_NOTICE_UPDATES;bonus_notice_welcome=!bonus_entered;return;}
    spawn_actors(bosses);
    {
        u16 i;
        for (i = 0; i < MAX_ACTORS; i++) {
            if (game.actors[i].active){
                if(boss_rush.active){
                    s32 previous_x=game.actors[i].x;
                    actor_step(i,pressed);boss_rush_actor_bounds(&game.actors[i],previous_x);
                }else if(bosses){
                    s32 previous_x=game.actors[i].x,previous_y=game.actors[i].y;
                    actor_step(i,pressed);
                    boss_wall_clip(&game.actors[i],previous_x,previous_y);
                }else actor_step(i,pressed);
                if (game.mode != PLAY)
                    return;
            }
        }
    }
    player_weapons_contact();
    shots_step();
    if (!(frontend.debug_active && frontend.debug_time) && ++game.clock == 60) {
        game.clock = 0;
        if (game.time)
            game.time--;
        else if(!p->exploration) {
            p->hp = 1;
            armor_break_start();p->invincible = 0;
            player_hurt(1);
        }
    }
    game.cam_x = boss_rush.active?bound_axis(PX(p->x)-112,RUSH_X,RUSH_X+RUSH_WIDTH-256):boss_room_locked?bound_axis(PX(p->x)-112,boss_room_left,boss_room_right-256):(u16)(PX(p->x)-112);
    game.cam_y = boss_rush.active?RUSH_Y:arcade_camera_y();
}

void game_tick(u16 input){
 game_tick_step(input);
 /* Rewards and purchases cannot wrap or deplete the Debug balance. */
 if(frontend.debug_active && frontend.debug_zenny)game.coins=65535;
}
