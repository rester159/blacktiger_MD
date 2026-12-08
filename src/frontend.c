#include "frontend.h"
#include "credits.h"
#include "music.h"
#include "high_score.h"
#include "attract.h"
Frontend frontend;
GameSettings settings;
/* The title follows the source attract loop: the menu stands in for its 422-update
   GAME OVER / INSERT COIN screen, then the source demonstration and ranking replay. */
void frontend_init(void){
 frontend=(Frontend){.players=1,.selected=MENU_PLAY,.debug_invincible=1,.debug_lives=1,.debug_time=1,.debug_framerate=1,.debug_zenny=1};
 settings=(GameSettings){1,4,0,1,1,1,3,0};
}
u8 frontend_lives(void){static const u8 lives[]={2,3,5,7};return lives[settings.lives];}
u8 frontend_free(void){return settings.credits==0;}
u8 frontend_continue(void){return settings.continues && frontend.credits!=0;}
void frontend_spend(void){if(!frontend_free() && frontend.credits)frontend.credits--;}
/* A tap of Start adds a credit at any time, up to the CREDITS option; free play needs none. */
void frontend_add_credit(void){if(!frontend_free() && frontend.credits<settings.credits){frontend.credits++;game.sound=SND_COIN;}}
/* The shared pool starts with three credits (fewer if CREDITS is lower). */
void frontend_credits_reset(void){frontend.credits=frontend_free()?1:settings.credits<3?settings.credits:3;}
/* Six A/B/C layouts: each gives attack and jump one button, the third does nothing.
   Layout 0 is the original A attack, B jump, C none. */
static const u8 layout_attack[6]={0,1,0,2,1,2},layout_jump[6]={1,0,2,0,2,1};
static const u16 pad_button[3]={BUTTON_A,BUTTON_B,BUTTON_C};
u16 frontend_buttons(u16 joy){
 u8 t=settings.buttons<6?settings.buttons:0;u16 in=0;
 if(joy&pad_button[layout_attack[t]])in|=IN_ATTACK;
 if(joy&pad_button[layout_jump[t]])in|=IN_JUMP;
 return in;
}
/* action 0 attack, 1 jump, 2 the unused button. */
char frontend_button_name(u8 action){
 u8 t=settings.buttons<6?settings.buttons:0,a=layout_attack[t],j=layout_jump[t];
 return 'A'+(action==0?a:action==1?j:3-a-j);
}
/* A game spends one credit from the shared pool, for one or two players; Debug is free. */
static u8 begin(u8 kind,u8 count){
 if(kind!=3 && !frontend_free() && !frontend.credits)return 0;
 frontend.players=count;frontend.choosing=0;
 if(kind!=3)frontend_spend();return kind;
}
static void title_page(u8 selected){frontend.page=PAGE_TITLE;frontend.selected=selected;frontend.idle=0;frontend.choosing=0;}
static void show_tables(u8 mode){frontend.page=PAGE_TABLES;frontend.idle=0;high_score_view(mode);}
void frontend_return(void){
 high_score_finish();frontend.message=0;frontend.revision++;frontend.idle=0;
 if(high_score_pending<5)frontend.page=PAGE_INITIALS;
 else title_page(frontend.selected);
}
static u8 cycle(u8 value,u8 count,u8 down){return down?(value?value-1:count-1):(value+1==count?0:value+1);}
/* Credits run 1..99 then FREE PLAY (stored as 0). */
static u8 next_credits(u8 v,u8 down){return down?(v==1?0:v==0?99:v-1):(v==99?0:v==0?1:v+1);}
static u8 idle_step(void){
 if(frontend.page==PAGE_TITLE && ++frontend.idle>=ATTRACT_MENU_UPDATES){frontend.page=PAGE_ATTRACT;frontend.choosing=0;return 1;}
 /* The replay ends on the PLAY ranking; the Boss Rush table follows for one ranking period. */
 if(frontend.page==PAGE_ATTRACT && attract_finished()){show_tables(2);return 1;}
 if(frontend.page==PAGE_TABLES && ++frontend.idle>=ATTRACT_TABLE_UPDATES){title_page(frontend.selected);return 1;}
 return 0;
}
u8 frontend_step(u16 pressed){
 u8 count=frontend.debug_unlocked?4:3;
 if(!pressed){if(idle_step())frontend.revision++;return 0;}
 frontend.idle=0;frontend.revision++;
 /* Start only adds a credit; A confirms and B goes back. Start still leaves the
    rankings and the demonstration like any button. */
 if(pressed&IN_START){
  frontend_add_credit();pressed&=~IN_START;
  if(frontend.page==PAGE_TABLES || frontend.page==PAGE_ATTRACT){title_page(frontend.selected);return 0;}
  if(!pressed)return 0;
 }
 if(frontend.page==PAGE_TITLE && !frontend.debug_unlocked && !frontend.choosing){
  static const u16 code[]={IN_UP,IN_UP,IN_DOWN,IN_DOWN,IN_LEFT,IN_RIGHT,IN_LEFT,IN_RIGHT};
  if(pressed==code[frontend.debug_code])frontend.debug_code++;
  else frontend.debug_code=pressed==IN_UP?(frontend.debug_code==2?2:1):0;
  if(frontend.debug_code==8){
   frontend.debug_unlocked=1;frontend.debug_code=0;frontend.selected=MENU_DEBUG;
   game.sound=SND_COIN;return 0;
  }
 }else frontend.debug_code=0;
 if(frontend.page==CREDITS_PAGE){
  if(pressed&(IN_JUMP|IN_ATTACK)){frontend.page=PAGE_OPTIONS;frontend.option=OPT_COMMUNITY;return 0;}
  if(pressed&(IN_LEFT|IN_UP))frontend.option=cycle(frontend.option,community_credit_pages,1);
  if(pressed&(IN_RIGHT|IN_DOWN))frontend.option=cycle(frontend.option,community_credit_pages,0);
  return 0;
 }
 if(frontend.page==PAGE_INITIALS){
  if(pressed&IN_UP)high_score_letter(1);
  if(pressed&IN_DOWN)high_score_letter(0);
  if((pressed&IN_JUMP) && high_score_cursor)high_score_cursor--;
  if(pressed&(IN_ATTACK)){
   if(++high_score_cursor==3){
    /* A two-player game may leave the other player's score to enter. */
    high_score_confirm();high_score_finish();
    if(high_score_pending>=5)show_tables(high_score_mode);
   }
  }
  return 0;
 }
 if(frontend.page==PAGE_TABLES || frontend.page==PAGE_ATTRACT){title_page(frontend.selected);return 0;}
 if(frontend.page==PAGE_TITLE){
  if(frontend.choosing){
   /* PLAY shows 1P and 2P beside it: Left/Right choose, A begins, B backs out. */
   if(pressed&(IN_ATTACK))return begin(1,frontend.pick+1);
   if(pressed&(IN_LEFT|IN_RIGHT))frontend.pick^=1;
   else frontend.choosing=0;
   return 0;
  }
  if(pressed&IN_UP)frontend.selected=cycle(frontend.selected,count,1);
  if(pressed&IN_DOWN)frontend.selected=cycle(frontend.selected,count,0);
  if(!(pressed&(IN_ATTACK)))return 0;
  switch(frontend.selected){
   case MENU_PLAY:frontend.choosing=1;frontend.pick=0;return 0;
   case MENU_OPTIONS:frontend.page=PAGE_OPTIONS;frontend.option=0;return 0;
   case MENU_DEBUG:frontend.page=PAGE_DEBUG;frontend.debug_option=0;return 0;
  }
  return begin(2,1);
 }
 if(frontend.page==4){
  if(pressed&IN_JUMP){title_page(MENU_DEBUG);return 0;}
  /* Six rows in each column: two switches followed by four levels. */
  static const u8 items[12]={0,1,4,5,6,7,2,3,8,9,10,11};
  u8 slot=0;
  if(frontend.debug_option==12){
   if(pressed&IN_UP)frontend.debug_option=7;
   if(pressed&IN_DOWN)frontend.debug_option=0;
   if(pressed&IN_LEFT)frontend.debug_option=7;
   if(pressed&IN_RIGHT)frontend.debug_option=11;
   if(pressed&(IN_ATTACK))frontend.debug_zenny^=1;
   return 0;
  }
  while(items[slot]!=frontend.debug_option)slot++;
  if(((pressed&IN_DOWN) && slot%6==5) || ((pressed&IN_UP) && slot%6==0)){
   frontend.debug_option=12;return 0;
  }
  if(pressed&IN_UP)slot=slot/6*6+(slot%6+5)%6;
  if(pressed&IN_DOWN)slot=slot/6*6+(slot%6+1)%6;
  if(pressed&(IN_LEFT|IN_RIGHT))slot=slot<6?slot+6:slot-6;
  frontend.debug_option=items[slot];
  if(pressed&(IN_ATTACK)){
   switch(frontend.debug_option){
    case 0:frontend.debug_invincible^=1;break;
    case 1:frontend.debug_lives^=1;break;
    case 2:frontend.debug_time^=1;break;
    case 3:frontend.debug_framerate^=1;break;
    default:frontend.level=frontend.debug_option-4;
     return begin(3,1);
   }
  }
  return 0;
 }
 /* Options. */
 if(pressed&IN_UP)frontend.option=cycle(frontend.option,OPT_BACK+1,1);
 if(pressed&IN_DOWN)frontend.option=cycle(frontend.option,OPT_BACK+1,0);
 if((pressed&IN_JUMP) || (frontend.option==OPT_BACK && (pressed&(IN_ATTACK)))){title_page(MENU_OPTIONS);return 0;}
 if(frontend.option==OPT_COMMUNITY){
  if(pressed&(IN_ATTACK)){frontend.page=CREDITS_PAGE;frontend.option=0;}
  return 0;
 }
 if(pressed&(IN_LEFT|IN_RIGHT|IN_ATTACK)){
  u8 down=(pressed&IN_LEFT)!=0;
  switch(frontend.option){
   case OPT_LIVES:settings.lives=cycle(settings.lives,4,down);break;
   case OPT_DIFFICULTY:settings.difficulty=cycle(settings.difficulty,8,down);break;
   case OPT_CONTINUE:settings.continues^=1;break;
   case OPT_CREDITS:{u8 was_free=frontend_free();settings.credits=next_credits(settings.credits,down);
    if(frontend_free())frontend.credits=1;
    else if(was_free)frontend_credits_reset();
    else if(frontend.credits>settings.credits)frontend.credits=settings.credits;}break;
   case OPT_JUMP:settings.jump_assist^=1;break;
   case OPT_BUTTONS:settings.buttons=cycle(settings.buttons<6?settings.buttons:0,6,down);break;
   case OPT_MUSIC:settings.music^=1;break;
   case OPT_SFX:settings.sfx^=1;break;
  }
 }
 return 0;
}
