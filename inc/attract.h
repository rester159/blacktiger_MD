#ifndef ATTRACT_H
#define ATTRACT_H
#include "game.h"
extern u16 attract_frame;
extern u8 attract_running;
/* Source attract loop, in updates: ranking 0-420, GAME OVER / INSERT COIN 420-842,
   ranking 842-1262, blank 1263-1367, then the demonstration to the end of the recording.
   The title menu stands in for the prompt screen. Left alone it gives way to the
   demonstration (after a half-second of the source blank), then the recording wraps to
   its ranking screen, then the Boss Rush table follows for one ranking period. */
#define ATTRACT_START 1338
#define ATTRACT_RANKING 420
#define ATTRACT_MENU_UPDATES 422
#define ATTRACT_TABLE_UPDATES 420
u8 attract_active(void);
u8 attract_finished(void);
void attract_step(void);
void attract_reset(void);
u8 *video_attract_workspace(void);
void attract_video(void);
void video_attract_piece(u16 key,u16 slot);
void ui_attract_version(void);
#endif
