#ifndef HIGH_SCORE_H
#define HIGH_SCORE_H
#include "game.h"
#define HIGH_SCORE_COUNT 5
typedef struct {u32 score;char initials[3];u8 mode;} HighScoreEntry;
extern u32 high_score;
extern const HighScoreEntry high_score_defaults[HIGH_SCORE_COUNT];
u8 high_score_defaults_intact(void);
const HighScoreEntry *high_score_table(u8 mode);
extern HighScoreEntry high_scores[HIGH_SCORE_COUNT];
extern u8 high_score_pending,high_score_cursor;
extern u8 high_score_mode,high_score_player;
void high_score_init(void);
/* 264 bytes that only table loads and saves use, which never run during a game. */
u8 *high_score_scratch(void);
void high_score_save(void);
void high_score_begin(void);
void high_score_finish(void);
void high_score_letter(u8 up);
void high_score_confirm(void);
void high_score_view(u8 mode);
#endif
