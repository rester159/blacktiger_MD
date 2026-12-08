#ifndef FRONTEND_H
#define FRONTEND_H
#include "game.h"
/* One shared set of saved options. credits==0 is free play; buttons is the A/B/C layout (0..5). */
typedef struct {u8 lives,difficulty,buttons,continues,music,sfx,credits,jump_assist;} GameSettings;
#define SETTINGS_SIZE 8
/* players: 1 or 2 in the current game. choosing/pick: the 1P/2P choice beside PLAY. */
typedef struct {u8 players,page,selected,option,credits,choosing,message,revision,pick,level,debug_invincible,debug_lives,debug_time,debug_option,debug_active,debug_framerate,debug_zenny,debug_unlocked,debug_code;u16 idle;} Frontend;
extern Frontend frontend;
extern GameSettings settings;
/* Title menu rows; DEBUG appears once the hidden code is entered. */
enum {MENU_PLAY,MENU_RUSH,MENU_OPTIONS,MENU_DEBUG};
/* Options rows. */
enum {OPT_LIVES,OPT_DIFFICULTY,OPT_CONTINUE,OPT_CREDITS,OPT_JUMP,OPT_BUTTONS,OPT_MUSIC,OPT_SFX,OPT_COMMUNITY,OPT_BACK};
/* Title pages. */
enum {PAGE_TITLE,PAGE_ATTRACT,PAGE_OPTIONS,PAGE_DEBUG=4,PAGE_TABLES,PAGE_INITIALS};
void frontend_init(void);
u8 frontend_step(u16 pressed);
u8 frontend_lives(void);
u8 frontend_continue(void);
u8 frontend_free(void);
void frontend_add_credit(void);
void frontend_credits_reset(void);
u16 frontend_buttons(u16 joy);
char frontend_button_name(u8 action);
void frontend_return(void);
void frontend_spend(void);
void ui_game_init(void);
void ui_hud(void);
void ui_game_over(u8 phase,u8 digit,u8 player,u8 load);
/* Source round-start notice on the fixed text plane: ROUND n, READY PLAYER 1, SAVE n LIFE/LIVES. */
void ui_ready(u8 round,u8 lives);
void ui_hud_invalidate(void);
void ui_title(void);
void ui_shop_cursor_init(void);
void ui_bonus_blank(u8 welcome);
void ui_bonus_ready(void);
void ui_bonus_text(u8 welcome);
void ui_shop_cursor(u16 selection);
#endif
