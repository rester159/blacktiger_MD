#include <genesis.h>
#include "high_score.h"
#include "frontend.h"
#include "boss_rush.h"
/* Arcade ROM ranking defaults (MAME boot capture): 20000 IMO, 18000 MKP, 16000 M.H,
   14000 Y.K, 12000 Y.F. Scores are stored in the source's tens, so these are 2000..1200. */
#define DEFAULT_HIGH_SCORE 2000UL
/* v1.5-v1.9.7 seeded one Arcade record in display units with blank initials. */
#define OLD_DEFAULT_SCORE 20000UL
const HighScoreEntry high_score_defaults[HIGH_SCORE_COUNT]={{2000,{'I','M','O'},0},{1800,{'M','K','P'},0},{1600,{'M','.','H'},0},{1400,{'Y','.','K'},0},{1200,{'Y','.','F'},0}};
u32 high_score=DEFAULT_HIGH_SCORE;
HighScoreEntry high_scores[HIGH_SCORE_COUNT];
u8 high_score_pending=255,high_score_cursor,high_score_mode,high_score_player;
static HighScoreEntry tables[3][HIGH_SCORE_COUNT];
static u32 saved_score,run_best[2],observed_score,table_generation;
static u8 save_slot,table_slot,table_dirty,run_recorded,settings_slot;
static u16 settings_generation;
static u8 saved_settings[SETTINGS_SIZE];
/* Share two bounded SRAM buffers between load/save paths. Keeping separate
   copies pushed SGDK's startup heap below the space needed for its default font. */
static u8 sram_workspace[2][132] __attribute__((aligned(2)));
u8 *high_score_scratch(void){return sram_workspace[0];}
#define SAVE_MAGIC 0x42545331UL
#define TABLE_MAGIC 0x42544c32UL
#define TABLE3_MAGIC 0x42544c33UL
#define LEGACY_SETTINGS_MAGIC 0x42545343UL
/* BTSE adds the BUTTONS layout; v2.1 BTSD records kept the old coinage in that byte. */
#define SETTINGS_MAGIC 0x42545345UL
#define V21_SETTINGS_MAGIC 0x42545344UL
#define SCORE_LIMIT 99999999UL
#define TABLE3_SIZE 132
static u32 read_slot(u16 offset) {
 u32 magic=SRAM_readLong(offset),score=SRAM_readLong(offset+4),inverse=SRAM_readLong(offset+8);
 return magic==SAVE_MAGIC && score<=SCORE_LIMIT && inverse==~score?score:0;
}
static bool begin_access(void) {
 SYS_disableInts();VDP_waitDMACompletion();return Z80_getAndRequestBus(TRUE);
}
static void end_access(bool taken) {SRAM_disable();if(!taken)Z80_releaseBus();SYS_enableInts();}
static u32 get32(const u8 *p){return ((u32)p[0]<<24)|((u32)p[1]<<16)|((u32)p[2]<<8)|p[3];}
static void put32(u8 *p,u32 value){p[0]=value>>24;p[1]=value>>16;p[2]=value>>8;p[3]=value;}
static u32 checksum(const u8 *p,u16 first,u16 last){u16 i;u32 h=2166136261UL;for(i=first;i<last;i++)h=(h^p[i])*16777619UL;return h;}
static u8 entry_valid(const u8 *p,u32 *previous){u32 score=get32(p);u8 j;if(score>*previous || p[7]>2)return 0;for(j=4;j<7;j++)if(p[j]!='-' && p[j]!='.' && (p[j]<'A'||p[j]>'Z'))return 0;*previous=score;return 1;}
static u8 legacy_table_read(u16 offset,u8 *data){u16 i;u32 previous=SCORE_LIMIT;for(i=0;i<52;i++)data[i]=SRAM_readByte(offset+i);if(get32(data)!=TABLE_MAGIC||get32(data+48)!=checksum(data,4,48))return 0;for(i=0;i<5;i++)if(!entry_valid(data+8+i*8,&previous))return 0;return 1;}
static u8 table3_read(u16 offset,u8 *data){u16 i;u32 previous;
 for(i=0;i<TABLE3_SIZE;i++)data[i]=SRAM_readByte(offset+i);
 if(get32(data)!=TABLE3_MAGIC||get32(data+128)!=checksum(data,4,128))return 0;
 for(i=0;i<3;i++){u8 j;previous=SCORE_LIMIT;for(j=0;j<5;j++)if(!entry_valid(data+8+(i*5+j)*8,&previous))return 0;}
 return 1;
}
static void table_decode(const u8 *data){u8 m,i,j;for(m=0;m<3;m++)for(i=0;i<5;i++){const u8 *p=data+8+(m*5+i)*8;tables[m][i].score=get32(p);for(j=0;j<3;j++)tables[m][i].initials[j]=p[4+j];tables[m][i].mode=m;}}
static void table_encode(u8 *data){u8 m,i,j;put32(data,TABLE3_MAGIC);put32(data+4,table_generation+1);for(m=0;m<3;m++)for(i=0;i<5;i++){u8 *p=data+8+(m*5+i)*8;put32(p,tables[m][i].score);for(j=0;j<3;j++)p[4+j]=tables[m][i].initials[j];p[7]=m;}put32(data+128,checksum(data,4,128));}
void high_score_view(u8 mode){u8 i;high_score_mode=mode%3;for(i=0;i<5;i++)high_scores[i]=tables[high_score_mode][i];}
/* Settings records: magic, generation, payload, checksum, in two alternating slots.
   v2.1 keeps one shared set (SETTINGS_MAGIC); older builds kept Arcade then Home. */
#define SETTINGS_RECORD (10+SETTINGS_SIZE)
static u8 valid_settings(const u8 *d,u8 v21){return d[0]<4&&d[1]<8&&d[2]<(v21?9:6)&&d[3]<2&&d[4]<2&&d[5]<2&&d[6]<100&&d[7]<2;}
/* Pre-v2.1 builds checked Home coinage against 2 and credits against 99, so they discarded
   most of their own saves. Accept every value those builds could write. */
static u8 legacy_settings_valid(const u8 *d){return d[0]<4&&d[1]<8&&d[2]<8&&d[3]<2&&d[4]<2&&d[5]<2&&d[6]<100&&d[7]<4&&d[8]<8&&d[9]<8&&d[10]<2&&d[11]<2&&d[12]<2&&d[13]>0&&d[13]<100;}
static u8 settings_read_as(u16 offset,u8 *payload,u16 *generation,u32 magic){u8 d[SETTINGS_RECORD],i;for(i=0;i<SETTINGS_RECORD;i++)d[i]=SRAM_readByte(offset+i);if(get32(d)!=magic||get32(d+6+SETTINGS_SIZE)!=checksum(d,4,6+SETTINGS_SIZE)||!valid_settings(d+6,magic!=SETTINGS_MAGIC))return 0;*generation=((u16)d[4]<<8)|d[5];memcpy(payload,d+6,SETTINGS_SIZE);return 1;}
static u8 settings_read(u16 offset,u8 *payload,u16 *generation){return settings_read_as(offset,payload,generation,SETTINGS_MAGIC);}
static u8 legacy_settings_read(u16 offset,u8 *payload,u16 *generation){u8 d[24],i;for(i=0;i<24;i++)d[i]=SRAM_readByte(offset+i);if(get32(d)!=LEGACY_SETTINGS_MAGIC||get32(d+20)!=checksum(d,4,20)||!legacy_settings_valid(d+6))return 0;*generation=((u16)d[4]<<8)|d[5];memcpy(payload,d+6,14);return 1;}
static void settings_pack(u8 *d){memcpy(d,&settings,SETTINGS_SIZE);}
static void settings_load(void){
 u8 a[14],b[14],va,vb;u16 ga=0,gb=0;
 va=settings_read(512,a,&ga);vb=settings_read(544,b,&gb);
 if(va||vb){settings_slot=vb&&(!va||(s16)(gb-ga)>0)?1:0;settings_generation=settings_slot?gb:ga;memcpy(&settings,settings_slot?b:a,SETTINGS_SIZE);}
 else if((va=settings_read_as(512,a,&ga,V21_SETTINGS_MAGIC))|(vb=settings_read_as(544,b,&gb,V21_SETTINGS_MAGIC))){
  /* v2.1: same record; the coinage byte becomes the default BUTTONS layout. */
  settings_slot=vb&&(!va||(s16)(gb-ga)>0)?1:0;settings_generation=settings_slot?gb:ga;
  memcpy(&settings,settings_slot?b:a,SETTINGS_SIZE);settings.buttons=0;
  settings_pack(saved_settings);saved_settings[0]^=0xff;return; /* rewrite as BTSE */
 }
 else{
  va=legacy_settings_read(512,a,&ga);vb=legacy_settings_read(544,b,&gb);
  if(va||vb){
   /* Keep the Home values as the shared set. */
   const u8 *old=vb&&(!va||(s16)(gb-ga)>0)?b:a;
   settings_slot=vb&&(!va||(s16)(gb-ga)>0)?1:0;settings_generation=settings_slot?gb:ga;
   settings=(GameSettings){old[7],old[8],0,old[10],old[11],old[12],old[13],0};
   settings_pack(saved_settings);saved_settings[0]^=0xff;return; /* rewrite in the new format */
  }
 }
 settings_pack(saved_settings);
}
static u8 same_entry(const HighScoreEntry *a,const HighScoreEntry *b){return a->score==b->score&&a->initials[0]==b->initials[0]&&a->initials[1]==b->initials[1]&&a->initials[2]==b->initials[2];}
/* Retire the old blank 20000 placeholder, then place the arcade defaults into empty
   Arcade slots only. Saved player records are never evicted, and once the five
   slots are full (as every table written by this version is) nothing is re-added. */
static u8 arcade_defaults(void){
 HighScoreEntry *t=tables[0];u8 i,j,k,changed=0;
 for(i=0;i<5;){
  if(t[i].score==OLD_DEFAULT_SCORE&&t[i].initials[0]=='-'&&t[i].initials[1]=='-'&&t[i].initials[2]=='-'){
   for(k=i;k<4;k++)t[k]=t[k+1];
   t[4]=(HighScoreEntry){0,{'-','-','-'},0};changed=1;
  }else i++;
 }
 for(i=0;i<5;i++){
  const HighScoreEntry *d=&high_score_defaults[i];
  if(t[4].score)break;
  for(j=0;j<5&&!same_entry(&t[j],d);j++);
  if(j<5)continue;
  for(j=0;j<5&&t[j].score>=d->score;j++);
  for(k=4;k>j;k--)t[k]=t[k-1];
  t[j]=*d;changed=1;
 }
 return changed;
}
/* v2.1 has one Play table. Fold a saved Home table into it; the best five records stay. */
static u8 merge_home(void){
 HighScoreEntry *t=tables[0],*h=tables[1];u8 i,j,k,changed=0;
 for(i=0;i<5;i++){
  if(h[i].score){
   for(j=0;j<5&&t[j].score>=h[i].score;j++);
   if(j<5){for(k=4;k>j;k--)t[k]=t[k-1];t[j]=h[i];t[j].mode=0;}
   changed=1;
  }
  h[i]=(HighScoreEntry){0,{'-','-','-'},1};
 }
 return changed;
}
const HighScoreEntry *high_score_table(u8 mode){return tables[mode%3];}
u8 high_score_defaults_intact(void){u8 i;for(i=0;i<5;i++)if(!same_entry(&tables[0][i],&high_score_defaults[i]))return 0;return 1;}
__attribute__((noinline)) void high_score_init(void) {
 bool taken=begin_access();u32 a,b,legacy_best;u8 *old1=sram_workspace[0],*old2=sram_workspace[1],*new1=sram_workspace[0],*new2=sram_workspace[1],va,vb,oa,ob,*selected;u16 i;u32 max;
 SRAM_enableRO();a=read_slot(0);b=read_slot(16);va=table3_read(224,new1);vb=table3_read(368,new2);
 if(va||vb){table_slot=vb&&(!va||(s32)(get32(new2+4)-get32(new1+4))>0)?1:0;selected=table_slot?new2:new1;table_generation=get32(selected+4);table_decode(selected);table_dirty=0;}
 else {
  oa=legacy_table_read(32,old1);ob=legacy_table_read(96,old2);selected=ob&&(!oa||(s32)(get32(old2+4)-get32(old1+4))>0)?old2:old1;
  memset(tables,0,sizeof tables);for(i=0;i<15;i++){tables[i/5][i%5].initials[0]=tables[i/5][i%5].initials[1]=tables[i/5][i%5].initials[2]='-';tables[i/5][i%5].mode=i/5;}
  if(oa||ob){for(i=0;i<5;i++){const u8 *p=selected+8+i*8;u8 m=p[7];HighScoreEntry e;u8 j;e.score=get32(p);e.mode=m;for(j=0;j<3;j++)e.initials[j]=p[4+j];for(j=0;j<5;j++)if(e.score>tables[m][j].score)break;if(j<5){u8 k;for(k=4;k>j;k--)tables[m][k]=tables[m][k-1];tables[m][j]=e;}}}
  table_generation=0;table_slot=1;table_dirty=1;
 }
 legacy_best=a>b?a:b;
 if(legacy_best&&!(va||vb)){u8 j;HighScoreEntry e;e.score=legacy_best;e.initials[0]=e.initials[1]=e.initials[2]='-';e.mode=0;for(j=0;j<5;j++)if(e.score>tables[0][j].score)break;if(j<5){u8 k;for(k=4;k>j;k--)tables[0][k]=tables[0][k-1];tables[0][j]=e;table_dirty=1;}}
 if(arcade_defaults())table_dirty=1;
 if(merge_home())table_dirty=1;
 settings_load();end_access(taken);save_slot=b>a?1:0;saved_score=legacy_best;high_score=saved_score>DEFAULT_HIGH_SCORE?saved_score:DEFAULT_HIGH_SCORE;if(saved_score<DEFAULT_HIGH_SCORE)saved_score=DEFAULT_HIGH_SCORE;
 max=high_score;for(i=0;i<3;i++)if(tables[i][0].score>max)max=tables[i][0].score;high_score=max;
 high_score_mode=0;high_score_view(0);high_score_pending=255;high_score_cursor=0;run_best[0]=run_best[1]=observed_score=0;run_recorded=0;
}
static void table_save(void){u8 *data=sram_workspace[0],*verify=sram_workspace[1];u16 i,offset=table_slot?224:368;table_encode(data);SRAM_writeByte(offset,0);for(i=4;i<TABLE3_SIZE;i++)SRAM_writeByte(offset+i,data[i]);for(i=1;i<4;i++)SRAM_writeByte(offset+i,data[i]);SRAM_writeByte(offset,data[0]);if(table3_read(offset,verify)&&!memcmp(data,verify,TABLE3_SIZE)){table_generation++;table_slot^=1;table_dirty=0;}}
static u8 insert_score(u8 mode,u32 score){u8 i,j;for(i=0;i<5;i++)if(score>tables[mode][i].score)break;if(i==5)return 255;for(j=4;j>i;j--)tables[mode][j]=tables[mode][j-1];tables[mode][i].score=score;tables[mode][i].initials[0]=tables[mode][i].initials[1]=tables[mode][i].initials[2]='A';tables[mode][i].mode=mode;return i;}
void high_score_begin(void){run_best[0]=run_best[1]=observed_score=0;run_recorded=0;high_score_pending=255;}
/* Records each player's best score of the finished game, one initials entry at a time.
   Called again after a confirmed entry to pick up the other player. */
void high_score_finish(void){
 u8 mode=boss_rush.active||boss_rush.complete?2:0,p;
 if(game.score>run_best[players.current])run_best[players.current]=game.score;
 high_score_pending=255;
 for(p=0;p<players.count;p++){
  u32 score=run_best[p];
  if(run_recorded&(1<<p))continue;
  run_recorded|=1<<p;
  if(frontend.debug_active||!score||score>SCORE_LIMIT)continue;
  high_score_pending=insert_score(mode,score);
  if(high_score_pending==255)continue;
  high_score_player=p;high_score_view(mode);high_score_cursor=0;table_dirty=1;return;
 }
}
void high_score_letter(u8 up){if(high_score_pending<5&&high_score_cursor<3){char *c=&high_scores[high_score_pending].initials[high_score_cursor];*c=up?(*c=='Z'?'A':*c+1):(*c=='A'?'Z':*c-1);tables[high_score_mode][high_score_pending]=high_scores[high_score_pending];}}
void high_score_confirm(void){high_score_pending=255;high_score_cursor=0;table_dirty=1;}
static u8 settings_dirty(void){u8 current[SETTINGS_SIZE];settings_pack(current);return memcmp(saved_settings,current,SETTINGS_SIZE)!=0;}
static void settings_save(void){u8 d[SETTINGS_RECORD],payload[SETTINGS_SIZE],verify[SETTINGS_SIZE],i;u16 offset=settings_slot?512:544,gen=settings_generation+1,check;settings_pack(payload);put32(d,SETTINGS_MAGIC);d[4]=gen>>8;d[5]=gen;memcpy(d+6,payload,SETTINGS_SIZE);put32(d+6+SETTINGS_SIZE,checksum(d,4,6+SETTINGS_SIZE));SRAM_writeByte(offset,0);for(i=4;i<SETTINGS_RECORD;i++)SRAM_writeByte(offset+i,d[i]);for(i=1;i<4;i++)SRAM_writeByte(offset+i,d[i]);SRAM_writeByte(offset,d[0]);if(settings_read(offset,verify,&check)&&check==gen&&!memcmp(payload,verify,SETTINGS_SIZE)){memcpy(saved_settings,payload,SETTINGS_SIZE);settings_generation=gen;settings_slot^=1;}}
void high_score_save(void){bool taken;u16 offset;u32 score;u8 save_settings=settings_dirty();if(game.score!=observed_score){observed_score=game.score;if(observed_score>high_score)high_score=observed_score;if(game.mode!=TITLE&&!frontend.debug_active&&observed_score>run_best[players.current])run_best[players.current]=observed_score;}score=high_score;if(!table_dirty&&(score<=saved_score||score>SCORE_LIMIT)&&!save_settings)return;taken=begin_access();SRAM_enable();if(score>saved_score&&score>DEFAULT_HIGH_SCORE&&score<=SCORE_LIMIT){offset=(save_slot^1)*16;SRAM_writeByte(offset,0);SRAM_writeLong(offset+4,score);SRAM_writeLong(offset+8,~score);SRAM_writeByte(offset+1,0x54);SRAM_writeByte(offset+2,0x53);SRAM_writeByte(offset+3,0x31);SRAM_writeByte(offset,0x42);if(read_slot(offset)==score){saved_score=score;save_slot^=1;}}/* A two-player game keeps the waiting player in the table scratch buffer. */
 if(table_dirty&&!(players.count==2&&game.mode!=TITLE))table_save();if(save_settings)settings_save();end_access(taken);}
