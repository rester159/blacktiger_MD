#include "attract.h"
#include "frontend.h"
#include "credits.h"
#include "boss_rush.h"
#include "boss.h"
#include "actor_dispatch.h"
#include "assets.h"
#include "container.h"
#include "shop.h"
#include "progress.h"
#include "high_score.h"
#include "arena_video.h"
#include "game_over.h"
#include "ending.h"
#include <genesis.h>
#include "ui_data.inc"
static u8 title_ready,title_page=255,title_revision=255,title_message=255;
static u32 title_high_score;
static u16 hud_previous[256];
static u8 hud_invalid=1;
extern volatile u32 pacing_presentations;
u16 debug_fps;
static u32 fps_refresh, fps_presentations;
static u8 hud_fps_visible;
static u16 hud_fps;
static u32 hud_score;
static u16 hud_coins,hud_time;
static u8 hud_boss_present,hud_boss_fill,hud_boss_stage;
static u8 hud_hp,hud_max_hp,hud_weapon,hud_armor,hud_keys,hud_antidotes;
#include "hud_data.inc"
static void draw(const char *s,u16 x,u16 y){VDP_drawTextEx(BG_A,s,TILE_ATTR(PAL3,TRUE,FALSE,FALSE),x,y,DMA_QUEUE);}
#define HOME_CURSOR_TILE (19+TITLE_TILE_COUNT+HOME_MD_TILE_COUNT)
static void cursor(u8 selected,u16 x,u16 y){
 if(selected)VDP_setSpriteFull(0,x*8-2,y*8-4,SPRITE_SIZE(2,2),TILE_ATTR_FULL(PAL3,TRUE,FALSE,FALSE,HOME_CURSOR_TILE),0);
}
static void number(u16 x,u16 y,u32 value,u8 count){char b[9];u8 n=count;b[count]=0;while(n){b[--n]='0'+value%10;value/=10;}draw(b,x,y);}
static void score_number(u16 x,u16 y,u32 value){
 char b[10];u8 n=9;b[9]=0;value=progress_display_score(value);
 do{b[--n]='0'+value%10;value/=10;}while(value && n);
 while(n)b[--n]=' ';
 draw(b,x,y);
}
static void center(u16 y,const char *text){
 u16 n=strlen(text),i,line,left=0,right=0,x,shift,base,words[32];
 u32 edge=0;
 if(!n)return;
 for(line=0;line<8;line++)edge|=title_font[(text[0]-32)*8+line];
 while(left<8 && !(edge&0xf0000000)){left++;edge<<=4;}
 edge=0;
 for(line=0;line<8;line++)edge|=title_font[(text[n-1]-32)*8+line];
 while(right<8 && !(edge&15)){right++;edge>>=4;}
 /* Center the visible glyph bounds, including their unequal side bearings. */
 x=(256-(n*8-left-right))/2-left;shift=x&7;x>>=3;
 if(!shift){draw(text,x,y);return;}
 base=512+y*32;
 u32 *pixels=DMA_allocateAndQueueDma(DMA_VRAM,base*32,(n+1)*16,2);
 if(!pixels)return;
 for(i=0;i<=n;i++){
  words[i]=TILE_ATTR_FULL(PAL3,TRUE,FALSE,FALSE,base+i);
  for(line=0;line<8;line++){
   u32 previous=i?title_font[(text[i-1]-32)*8+line]:0;
   u32 current=i<n?title_font[(text[i]-32)*8+line]:0;
   pixels[i*8+line]=(previous<<(32-shift*4))|(current>>(shift*4));
  }
 }
 VDP_setTileMapDataRow(BG_A,words,y,x,n+1,DMA_QUEUE_COPY);
}

void ui_hud_invalidate(void){hud_invalid=1;}
static void ready_row(u8 index,const u16 *text){
 const u8 *r=ready_rows+index*3;u8 i;
 /* Spaces leave the plane untouched, as on the source text layer under the notice. */
 for(i=0;i<r[2];i++)if(text[i])VDP_setTileMapXY(BG_A,text[i],arena_video_text_x(r[0]+i,r[1]),r[1]);
}
static void ready_digit(u8 index,u8 value){
 const u8 *c=ready_digit_cells+index*2;
 VDP_setTileMapXY(BG_A,ready_digits[value>9?9:value],arena_video_text_x(c[0],c[1]),c[1]);
}
#define BLANK_TILE (READY_BASE+31)
void ui_bonus_blank(u8 welcome){
 static const u16 black[32];
 /* Source 6FE1/0365 turns the scroll and object layers off; only the text layer (HUD and
    the entry message) stays. Black out both background palettes and cover the playfield. */
 VDP_loadTileData(ready_patterns,READY_BASE,READY_TILES,DMA);
 VDP_fillTileData(0x11,BLANK_TILE,1,TRUE);
 PAL_setColors(0,black,32,DMA_QUEUE);
 VDP_fillTileMapRect(BG_A,TILE_ATTR_FULL(PAL2,TRUE,FALSE,FALSE,BLANK_TILE),0,5,64,20);
 if(welcome)ready_row(4,ready_text4);
}
/* Parallax rounds stream backdrop columns into BG_A after the camera jump; keep the text on top. */
void ui_bonus_text(u8 welcome){if(welcome)ready_row(4,ready_text4);else ready_row(5,ready_text5);}
void ui_bonus_ready(void){
 PAL_setColors(0,rounds[game.round].palette,32,DMA_QUEUE);
 VDP_loadTileData(ready_patterns,READY_BASE,READY_TILES,DMA);
 ready_row(5,ready_text5);
}
void ui_ready(u8 round,u8 lives){
 VDP_loadTileData(ready_patterns,READY_BASE,READY_TILES,DMA);
 ready_row(0,ready_text0);ready_row(1,ready_text1);
 /* READY PLAYER n: the last cell of the source row is the player digit. */
 if(players.current)VDP_setTileMapXY(BG_A,ready_digits[2],arena_video_text_x(ready_rows[3]+13,ready_rows[4]),ready_rows[4]);
 ready_row(lives>=2?3:2,lives>=2?ready_text3:ready_text2);
 ready_digit(0,round+1);ready_digit(1,lives);
}
void ui_game_init(void){
 u16 i;title_ready=0;hud_invalid=1;
 fps_refresh=vtimer;fps_presentations=pacing_presentations;debug_fps=0;
 VDP_loadTileData(hud_font,TILE_FONT_INDEX,96,DMA);
 for(i=0;i<ARCADE_HUD_TILES;i++)VDP_loadTileData(arcade_hud_patterns+i*8,arcade_hud_slots[i],1,DMA);
 VDP_setWindowVPos(FALSE,0);
}
static void hud_number(u16 *p,u32 value,u8 count,u8 blue,u8 spaces){
 const u16 *digits=arcade_hud_digits+blue*11;
 while(count){p[--count]=digits[value%10];value/=10;if(spaces && !value){while(count)p[--count]=digits[10];break;}}
}
static void hud_icon(u16 *p,const u16 *icon){p[0]=icon[0];p[1]=icon[1];p[32]=icon[2];p[33]=icon[3];}
/* Fixed arcade 5D6D displays remaining layers, not normalized hit points.
   A hit does not change the row until its source layer-transition callback. */
static u8 boss_health(u8 *remaining) {
 u16 i;*remaining=0;
 if(game.mode!=PLAY && game.mode!=PAUSED && game.mode!=DEAD)return 0;
 for(i=0;i<MAX_ACTORS;i++) {
  Actor *a=&game.actors[i];
  u8 boss;
  if(!a->active)continue;
  if(!(boss=actor_boss_class[a->def]))continue;
  if(boss==2 && !boss_primary(i))continue;
  *remaining=a->life;return 1;
 }
 return 0;
}

void ui_hud(void){
 u16 map[256],i,row;u8 hp=game.p.hp>5?5:game.p.hp,max_hp=progress_max_hp>5?5:progress_max_hp;
 if(max_hp<hp)max_hp=hp;
 u8 boss_fill,boss_stage=boss_rush.active?boss_rush.stage:game.round;
 u8 boss_visible=boss_health(&boss_fill);
 if(boss_stage>7)boss_stage=7;
 if(boss_fill>arcade_boss_counts[boss_stage])boss_fill=arcade_boss_counts[boss_stage];
 u8 fps_visible=frontend.debug_active && frontend.debug_framerate;
 if(fps_visible){
  u32 now=vtimer,elapsed=now-fps_refresh;u16 hz=SYS_isPAL()?50:60;
  if(elapsed>=hz){
   u32 frames=pacing_presentations;
   debug_fps=((frames-fps_presentations)*hz+elapsed/2)/elapsed;
   if(debug_fps>hz)debug_fps=hz;
   fps_refresh=now;fps_presentations=frames;
  }
 }
 if(!hud_invalid && hud_boss_present==boss_visible && hud_boss_fill==boss_fill && hud_boss_stage==boss_stage && hud_fps_visible==fps_visible && (!fps_visible || hud_fps==debug_fps) && hud_score==game.score && hud_coins==game.coins && hud_time==game.time &&
    hud_hp==hp && hud_max_hp==max_hp && hud_weapon==game.p.weapon && hud_armor==game.p.armor &&
    hud_keys==container_keys && hud_antidotes==shop_antidotes)return;
 hud_boss_present=boss_visible;hud_boss_fill=boss_fill;hud_boss_stage=boss_stage;
 hud_fps_visible=fps_visible;hud_fps=debug_fps;
 hud_score=game.score;hud_coins=game.coins;hud_time=game.time;hud_hp=hp;hud_max_hp=max_hp;
 hud_weapon=game.p.weapon;hud_armor=game.p.armor;hud_keys=container_keys;hud_antidotes=shop_antidotes;
 if(game.score>high_score)high_score=game.score;
 memcpy(map,arcade_hud_map,5*64);memcpy(map+160,arcade_hud_map+25*32,3*64);
 hud_number(map+32+11,progress_display_score(high_score),9,1,1);
 if(players.count==2){
  /* 1UP stays on the left and 2UP on the right; the waiting player's score is the stored one.
     A turn change reloads the round, which redraws the whole HUD. */
  map[22]=arcade_hud_digits[2];map[23]=map[2];map[24]=map[3];
  hud_number(map+32,progress_display_score(players.current?players.waiting_score:game.score),9,1,1);
  hud_number(map+32+22,progress_display_score(players.current?game.score:players.waiting_score),9,1,1);
 }else hud_number(map+32,progress_display_score(game.score),9,1,1);
 hud_number(map+3*32+1,game.time/60,1,0,0);hud_number(map+3*32+3,game.time%60,2,0,0);
 for(i=0;i<10;i++)map[3*32+7+i]=0;
 /* Source F3B6 slots stay visible; slots above F40E use the empty 82/83 glyphs in their slot color. */
 for(i=0;i<max_hp;i++){const u16 *v=arcade_hud_vital+(i>1?2:i)*4+(i<hp?0:2);map[3*32+7+i*2]=v[0];map[3*32+8+i*2]=v[1];}
 hud_number(map+4*32+26,game.coins,5,0,0);
 hud_icon(map+160+11,arcade_hud_weapons+(game.p.weapon?game.p.weapon-1:0)*4);
 hud_icon(map+160+15,arcade_hud_armors+(game.p.armor>8?8:game.p.armor)*4);
 hud_number(map+224+7,container_keys,2,0,0);hud_number(map+224+19,shop_antidotes,2,0,0);
 if(boss_visible){
  const u16 *glyphs=arcade_boss_glyphs+arcade_boss_styles[boss_stage]*4;
  /* Original 59BF hides Zenny while the boss row occupies the HUD. */
  for(i=24;i<31;i++)map[3*32+i]=map[4*32+i]=0;
  for(i=0;i<arcade_boss_counts[boss_stage];i++){
   u8 cell=i<boss_fill?0:2;
   map[4*32+7+i*2]=glyphs[cell];map[4*32+8+i*2]=glyphs[cell+1];
  }
 }

 if(fps_visible){
  const char *label="FPS:";
  for(i=0;i<4;i++)map[25+i]=TILE_ATTR_FULL(PAL3,TRUE,FALSE,FALSE,TILE_FONT_INDEX+label[i]-32);
  map[29]=TILE_ATTR_FULL(PAL3,TRUE,FALSE,FALSE,TILE_FONT_INDEX+'0'-32+debug_fps/10);
  map[30]=TILE_ATTR_FULL(PAL3,TRUE,FALSE,FALSE,TILE_FONT_INDEX+'0'-32+debug_fps%10);
 }
 if(game.round==3 && game.mode!=SHOP)for(row=0;row<8;row++)map[row*32+31]=748+row;
 /* Arcade GAME OVER and countdown (fixed 2090): only the 1UP / HIGH SCORE rows stay;
    the countdown adds CREDIT at the bottom right. */
 if(game.mode==GAMEOVER && game_over.phase && !ending.complete)memset(map+2*32,0,6*64);
 if(game.mode==GAMEOVER && game_over.phase==2 && !ending.complete){
  const char *t=frontend_free()?"FREE PLAY":"CREDIT";u8 c=frontend.credits;
  for(i=0;t[i];i++)if(t[i]!=' ')map[7*32+23+i]=TILE_ATTR_FULL(PAL2,TRUE,FALSE,FALSE,1088+t[i]-32);
  if(!frontend_free()){
   if(c>9)map[7*32+30]=TILE_ATTR_FULL(PAL2,TRUE,FALSE,FALSE,1088+'0'-32+c/10);
   map[7*32+31]=TILE_ATTR_FULL(PAL2,TRUE,FALSE,FALSE,1088+'0'-32+c%10);
  }
 }
 for(row=0;row<8;row++)if(hud_invalid || memcmp(map+row*32,hud_previous+row*32,64)){
  memcpy(hud_previous+row*32,map+row*32,64);
  VDP_setTileMapDataRow(BG_A,map+row*32,row<5?row:row+20,0,32,DMA_QUEUE_COPY);
 }
 hud_invalid=0;
}
static void title_load(void){
 SYS_disableInts();VDP_setEnable(FALSE);DMA_flushQueue();
 VDP_setWindowVPos(FALSE,0);
 VDP_clearPlane(BG_A,TRUE);VDP_clearPlane(BG_B,TRUE);
 VDP_setHorizontalScroll(BG_B,0);VDP_setVerticalScroll(BG_B,0);
 VDP_setHorizontalScroll(BG_A,0);VDP_setVerticalScroll(BG_A,0);
 PAL_setColors(0,title_palette,64,CPU);
 VDP_loadTileData(title_tiles,16,TITLE_TILE_COUNT,DMA);
 VDP_loadTileData(home_md_tiles,16+TITLE_TILE_COUNT,HOME_MD_TILE_COUNT,DMA);
 VDP_loadTileData(title_version_tiles,16+TITLE_TILE_COUNT+HOME_MD_TILE_COUNT,3,DMA);
 VDP_loadTileData(home_cursor_tiles,HOME_CURSOR_TILE,4,DMA);
 VDP_loadTileData(title_font,TILE_FONT_INDEX,96,DMA);
 VDP_setSpriteFull(0,0,-32,SPRITE_SIZE(1,1),0,0);VDP_updateSprites(1,DMA);
 VDP_setEnable(TRUE);SYS_enableInts();title_ready=1;title_page=255;
}
void ui_attract_version(void){VDP_loadTileData(title_version_tiles,1277,3,DMA);}
static const char *const option_labels[]={"LIVES","DIFFICULTY","CONTINUE","CREDITS","LV7 JUMP","BUTTONS","MUSIC","SOUND FX","COMMUNITY CREDITS","BACK"};
static const char *const option_help[][2]={
 {"LIVES AT THE START OF A GAME","AND AFTER EACH CONTINUE"},
 {"ENEMY DAMAGE AND SHOP PRICES","THE DEFAULT IS 5 NORMAL"},
 {"YES OFFERS A CONTINUE AT","GAME OVER WHILE CREDITS REMAIN"},
 {"MOST CREDITS START CAN ADD","FREE: NO CREDITS NEEDED"},
 {"ASSIST HELPS THE FIRST LEDGE","JUMP IN LEVEL 7"},
 {"","TAP START CREDIT, HOLD PAUSE"},
 {"BACKGROUND MUSIC",""},
 {"SOUND EFFECTS",""},
 {"PLAYTESTERS AND COMMENTERS",""},
 {"RETURN TO THE TITLE",""}};
static const char *option_value(u8 i,char *b){
 static const char *const difficulty[]={"1 EASIEST","2","3","4","5 NORMAL","6","7","8 HARDEST"};
 switch(i){
  case OPT_LIVES:b[0]='0'+frontend_lives();b[1]=0;return b;
  case OPT_DIFFICULTY:return difficulty[settings.difficulty];
  case OPT_CONTINUE:return settings.continues?"YES":"NO";
  case OPT_CREDITS:if(!settings.credits)return "FREE";b[0]=settings.credits>9?'0'+settings.credits/10:' ';b[1]='0'+settings.credits%10;b[2]=0;return b[0]==' '?b+1:b;
  case OPT_JUMP:return settings.jump_assist?"ASSIST":"NORMAL";
  case OPT_BUTTONS:{static const char *const type[]={"TYPE 1","TYPE 2","TYPE 3","TYPE 4","TYPE 5","TYPE 6"};return type[settings.buttons<6?settings.buttons:0];}
  case OPT_MUSIC:return settings.music?"ON":"OFF";
  case OPT_SFX:return settings.sfx?"ON":"OFF";
 }
 return "";
}
/* Bottom row: version stamp at the left, the credit counter at the right. */
static void title_footer(u8 credit_counter){
 VDP_clearTextArea(3,27,29,1);
 VDP_setTileMapDataRectEx(BG_A,title_version_map,0,0,27,3,1,3,CPU);
 if(!credit_counter)return;
 if(frontend_free())draw("FREE PLAY",23,27);
 else{u8 credit=frontend.credits;draw("CREDIT",23,27);number(credit>9?30:31,27,credit,credit>9?2:1);}
}
void ui_title(void){
 if(attract_active()){title_ready=0;attract_video();return;}
 u8 page=frontend.page,message=frontend.message!=0,page_changed;
 if(!title_ready)title_load();
 if(title_page==page && title_revision==frontend.revision && title_message==message && title_high_score==high_score)return;
 page_changed=title_page!=page;
 if(page_changed){
  DMA_flushQueue();SYS_disableInts();VDP_setEnable(FALSE);
  VDP_clearPlane(BG_A,TRUE);VDP_clearPlane(BG_B,TRUE);
  if(page==0){
   VDP_setTileMapDataRectEx(BG_B,title_map,0,0,0,32,28,32,CPU);
   VDP_setTileMapDataRectEx(BG_B,home_md_map,0,12,13,8,4,8,CPU);
  }
 }
 VDP_setSpriteFull(0,0,-32,SPRITE_SIZE(1,1),0,0);
 title_page=page;title_revision=frontend.revision;title_message=message;
 title_high_score=high_score;
 VDP_setTextPlane(BG_A);VDP_setTextPalette(PAL3);VDP_setTextPriority(TRUE);
 if(page==CREDITS_PAGE){
  u8 i,first=frontend.option*CREDITS_PER_PAGE;
  VDP_clearTextArea(0,0,32,28);
  center(2,"THANK YOU");center(4,"PLAYTESTING AND COMMENTS");
  for(i=0;i<CREDITS_PER_PAGE && first+i<community_credit_count;i++)center(7+i*2,community_credits[first+i]);
  draw("PAGE",12,23);number(17,23,frontend.option+1,1);draw("/",18,23);number(19,23,community_credit_pages,1);
  center(25,"LEFT / RIGHT PAGE");center(27,"A / B / START BACK");
 }else if(page==PAGE_TABLES || page==PAGE_INITIALS){
  u8 i;VDP_clearTextArea(0,0,32,28);
  center(3,page==PAGE_INITIALS?"ENTER INITIALS":"HIGH SCORES");
  if(page==PAGE_INITIALS && frontend.players==2)center(5,high_score_player?"PLAYER 2":"PLAYER 1");
  if(page==PAGE_TABLES)center(5,high_score_mode==2?"BOSS RUSH":"PLAY");
  draw("RANK NAME    SCORE   MODE",2,7);
  for(i=0;i<HIGH_SCORE_COUNT;i++){
   const HighScoreEntry *entry=&high_scores[i];u8 y=9+i*3;char name[4];
   name[0]=entry->initials[0];name[1]=entry->initials[1];name[2]=entry->initials[2];name[3]=0;
   number(3,y,i+1,1);draw(name,7,y);
   if(entry->score){score_number(11,y,entry->score);draw(entry->mode==2?"RUSH":"PLAY",23,y);}
   else{draw("        -",11,y);draw("----",23,y);}
   draw("   ",7,y+1);
   if(page==PAGE_INITIALS && high_score_pending==i)draw("-",7+high_score_cursor,y+1);
  }
  if(page==PAGE_INITIALS){center(23,"UP / DOWN LETTER");center(25,"A NEXT / CONFIRM");center(27,"B PREVIOUS LETTER");}
  else center(26,"PRESS ANY BUTTON");
 }else if(page==PAGE_OPTIONS){
  u8 i;char b[4];
  /* Clear the whole page only when it opens; a cursor or value change
     rewrites the value column and help lines in place, without a blank frame. */
  if(page_changed){VDP_clearTextArea(0,0,32,28);center(2,"OPTIONS");}
  else VDP_clearTextArea(0,24,32,2);
  for(i=0;i<=OPT_BACK;i++){
   u8 y=4+i*2;const char *value=option_value(i,b);
   cursor(i==frontend.option,1,y);
   if(page_changed)draw(option_labels[i],3,y);
   else VDP_clearTextArea(21,y,11,1);
   if(*value)draw(value,31-strlen(value),y);
  }
  if(frontend.option==OPT_BUTTONS){
   /* "A ATTACK  B JUMP  C NONE" for the current layout. */
   char h[25];static const char text[]="? ATTACK  ? JUMP  ? NONE";u8 k;
   for(k=0;k<sizeof(text);k++)h[k]=text[k];
   h[0]=frontend_button_name(0);h[10]=frontend_button_name(1);h[18]=frontend_button_name(2);
   center(24,h);
  }else center(24,option_help[frontend.option][0]);
  if(*option_help[frontend.option][1])center(25,option_help[frontend.option][1]);
  title_footer(0);
 }else if(page==PAGE_DEBUG){
  u8 i;static const char *const labels[]={"INVINCIBILITY","INFINITE LIVES","INFINITE TIME","FRAMERATE"};
  center(2,"DEBUG");
  for(i=0;i<4;i++){
   u8 x=i<2?2:18,y=5+(i&1)*4;
   u8 value=i==0?frontend.debug_invincible:i==1?frontend.debug_lives:i==2?frontend.debug_time:frontend.debug_framerate;
   cursor(i==frontend.debug_option,x-2,y);draw(labels[i],x,y);
   draw(value?"ON ":"OFF",x,y+1);
  }
  center(12,"START LEVEL");
  for(i=0;i<8;i++){
   u8 x=i<4?2:18,y=14+(i&3)*2;
   cursor(i+4==frontend.debug_option,x-2,y);draw("LEVEL",x,y);number(x+6,y,i+1,1);
  }
  cursor(frontend.debug_option==12,1,23);draw("INFINITE ZENNY",3,23);draw(frontend.debug_zenny?"YES":"NO ",18,23);
  center(25,"A / START SELECT");center(27,"B BACK");
 }else{
  static const char *const labels[]={"PLAY","BOSS RUSH","OPTIONS","DEBUG"};
  /* The list sits midway between the logo (ends at line 135) and the copyright row. */
  u8 i,count=frontend.debug_unlocked?4:3,top=count==4?18:19;
  VDP_clearTextArea(0,17,32,10);
  for(i=0;i<count;i++){
   u8 y=top+i*2,x=(32-strlen(labels[i]))/2;
   center(y,labels[i]);
   if(i==MENU_PLAY && frontend.choosing){
    /* PLAY opens the player count beside it; the cursor moves to the chosen one. */
    draw("1P",21,y);draw("2P",26,y);
    cursor(i==frontend.selected,frontend.pick?24:19,y);
   }else cursor(i==frontend.selected,x-3,y);
  }
  score_number(13,1,high_score);
  center(26,"(C)CAPCOM 1987  RESTER159 2026");
  title_footer(1);
 }
 VDP_updateSprites(1,DMA_QUEUE);
 if(page_changed){DMA_flushQueue();VDP_setEnable(TRUE);SYS_enableInts();}
}

/* Arcade GAME OVER / CONTINUE screen (fixed 2090). Letters keep palette 0 (white with
   red), the countdown numeral is a 2x2 block of palette 18 (B888), and the playfield is
   black during the countdown. Play sprites are hidden, so the glyphs borrow the sprite
   cache and PAL2; the round reloads both before play resumes. */
#define OVER_BASE 1088
static void over_text(u16 x,u16 y,const char *s){
 for(;*s;s++,x++)if(*s!=' ')VDP_setTileMapXY(BG_A,TILE_ATTR_FULL(PAL2,TRUE,FALSE,FALSE,OVER_BASE+*s-32),arena_video_text_x(x,y),y);
}
void ui_game_over(u8 phase,u8 digit,u8 player,u8 load){
 static const u16 colors[16]={0,0xc60,0x800,0x00c,0,0,0,0,0,0,0,0,0,0,0xea0,0xccc};
 static const u16 black[32];
 if(load){
  VDP_loadTileData(title_font,OVER_BASE,96,DMA_QUEUE);
  VDP_loadTileData(continue_digits,OVER_BASE+96,40,DMA_QUEUE);
  PAL_setColors(32,colors,16,DMA_QUEUE);
 }
 if(player)over_text(12,4,player==2?"PLAYER 2":"PLAYER 1");
 if(phase==1){over_text(12,16,"GAME OVER");return;}
 if(phase!=2)return;
 PAL_setColors(0,black,32,DMA_QUEUE);
 over_text(8,7,"C O N T I N U E");
 {u16 base=OVER_BASE+96+(digit>9?9:digit)*4,x=14,y=13;
  VDP_setTileMapXY(BG_A,TILE_ATTR_FULL(PAL2,TRUE,FALSE,FALSE,base),arena_video_text_x(x,y),y);
  VDP_setTileMapXY(BG_A,TILE_ATTR_FULL(PAL2,TRUE,FALSE,FALSE,base+1),arena_video_text_x(x+1,y),y);
  VDP_setTileMapXY(BG_A,TILE_ATTR_FULL(PAL2,TRUE,FALSE,FALSE,base+2),arena_video_text_x(x,y+1),y+1);
  VDP_setTileMapXY(BG_A,TILE_ATTR_FULL(PAL2,TRUE,FALSE,FALSE,base+3),arena_video_text_x(x+1,y+1),y+1);}
}
