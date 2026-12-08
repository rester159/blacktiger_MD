"""Blended title: PLAY with player choice, credits and free play, arcade-timed attract and tables, original intro."""
import json,hashlib
from test_runtime import ROOT,Runner,state,put
START,A,B,UP,DOWN,LEFT,RIGHT=8,2,1,16,32,64,128
checks=[]
def check(name,condition):assert condition,name;checks.append(name)
def tap(r,key):r.run(8,key);r.run(8)
def front(r):return list(r.read('frontend',9))
def boot():r=Runner(ROOT/'out/release/rom.bin');r.run(100);return r
def exhaust(r):
 s=state(r);s.mode=4;s.mode_timer=0;s.p.lives=1;s.previous_input=0;put(r,s)
 r.write('player_death',0,bytes(len(r.read('player_death',12))))
 r.run(160)
r=boot();check('PLAY is selected on the title by default with three credits',front(r)[1:6]==[0,0,0,3,0])
tap(r,256);tap(r,4);check('C and Mode do nothing on the title',state(r).mode==0 and front(r)[4]==3 and front(r)[5]==0)
tap(r,A);check('A on PLAY opens the player choice without starting',state(r).mode==0 and front(r)[5]==1 and front(r)[8]==0)
tap(r,UP);check('Up closes the choice and stays on PLAY',front(r)[5]==0 and front(r)[2]==0)
tap(r,START);check('Start adds no credit past the CREDITS limit and starts nothing',state(r).mode==0 and front(r)[4]==3 and front(r)[5]==0)
tap(r,A);tap(r,A)
check('A twice begins a one-player game and spends one of three credits',state(r).mode==9 and front(r)[0]==1 and front(r)[4]==2 and r.read('players',2)==b'\1\0')
r.run(70);r.capture('play-intro.png');r.run(900)
check('the original intro reaches level one',state(r).mode==1 and state(r).round==0 and front(r)[4]==2 and not state(r).p.exploration)
check('Play does not activate Debug',r.read('frontend',15)[14]==0)
r.run(20);r.run(34,START);r.run(4);check('Holding Start pauses',state(r).mode==2)
r.run(4,START);r.run(4);check('Start resumes',state(r).mode==1)
c=front(r)[4];r.run(4,START);r.run(4);check('a tap of Start adds a credit without pausing',front(r)[4]==c+1 and state(r).mode==1)
for remaining in (2,1,0):
 exhaust(r);check('continue offered with credits '+str(remaining),state(r).mode==7)
 # Hold A through the offer: the game-over handler consumes it once.
 r.run(300,2);r.run(8);check('continue consumes exactly one credit '+str(remaining),state(r).mode==1 and front(r)[4]==remaining)
exhaust(r);r.run(300,START);check('with no credit the countdown still runs',state(r).mode==7 and r.read('game_over',3)[2]==2)
r.run(30,A);r.run(4);check('A does nothing without a credit',state(r).mode==7 and front(r)[4]==0)
r.run(4,START);r.run(4);check('a tap of Start adds a credit during the countdown',state(r).mode==7 and front(r)[4]==1)
r.capture('v22-continue-credit.png')
r.run(6,A);r.run(8);check('then A continues and spends it',state(r).mode==1 and front(r)[4]==0)
exhaust(r);r.run(1400);check('a three-credit run ends on the title with PLAY selected',state(r).mode==0 and front(r)[1:3]==[0,0] and front(r)[4]==0)
r.close()
r=boot()
for key,selected in ((DOWN,1),(DOWN,2),(DOWN,0),(UP,2),(UP,1),(UP,0),(DOWN,1),(DOWN,2)):
 tap(r,key);check('title vertical navigation '+str(len(checks)),front(r)[2]==selected)
tap(r,A);check('Options opens from the title',front(r)[1]==2)
for _ in range(3):tap(r,DOWN)
tap(r,RIGHT);check('the credit limit is adjustable',r.read('settings',8)[6]==4)
tap(r,B);check('B returns to the title on OPTIONS',front(r)[1:3]==[0,2])
tap(r,UP);tap(r,UP);check('raising the limit keeps the three credits',front(r)[4]==3)
tap(r,START);check('Start on the title adds a credit up to the new limit',front(r)[4]==4 and state(r).mode==0)
tap(r,START);check('and no further',front(r)[4]==4)
tap(r,A);tap(r,A)
r.skip_intro()
check('a new game spends one credit from the pool',state(r).mode==1 and front(r)[4]==3)
r.close()
# Free play: CREDITS below 1 becomes FREE.
r=boot();tap(r,DOWN);tap(r,DOWN);tap(r,A)
for _ in range(3):tap(r,DOWN)
for _ in range(3):tap(r,LEFT)
check('credits reach FREE PLAY',r.read('settings',8)[6]==0)
r.capture('v21-options-free-play.png')
tap(r,B);tap(r,UP);tap(r,UP);tap(r,A);tap(r,A);r.skip_intro()
exhaust(r);r.run(300,A);r.run(8)
check('FREE continues without spending',state(r).mode==1 and front(r)[4]==1)
r.close()
# Boss Rush starts straight from the title as a one-player game.
r=boot();tap(r,DOWN);tap(r,A);r.run(20)
check('A on BOSS RUSH begins it directly',state(r).mode==1 and r.read('boss_rush',1)==b'\1' and r.read('players',1)==b'\1')
r.close()
# Left alone, the title follows the source attract loop: its 422-update prompt screen,
# then the demonstration, the PLAY ranking and the Boss Rush table.
def replay(r):return int.from_bytes(r.read('attract_frame'),'big')
r=boot();tap(r,LEFT);r.run(380);check('the title holds for the source prompt period',front(r)[1]==0)
r.run(60);check('the idle title gives way to the source demonstration',front(r)[1]==1 and r.read('attract_running',1)==b'\1' and 1338<=replay(r)<1400)
r.run(200);r.capture('v21-idle-demo.png')
tap(r,RIGHT);check('any button returns to the title',front(r)[1:3]==[0,0] and state(r).mode==0)
r.run(440);check('the attract starts over after the same wait',front(r)[1]==1)
wrapped=False;last=0
for _ in range(3400):
 r.run(1);at=replay(r)
 if front(r)[1]!=1:break
 if at<last:wrapped=True
 if wrapped and at==200:r.capture('v21-idle-ranking.png')
 last=at
check('the PLAY ranking follows the demonstration for one ranking period',wrapped and 415<=last<=420)
check('the Boss Rush table follows the PLAY ranking',front(r)[1]==5 and r.read('high_score_mode',1)==b'\2')
r.run(60);r.capture('v21-idle-boss-rush-table.png')
r.run(330);check('the table stays for one ranking period',front(r)[1]==5)
r.run(60);check('then the title returns',front(r)[1]==0)
r.close()
report=dict(passed=True,checks=checks,rom_sha256=hashlib.sha256((ROOT/'out/release/rom.bin').read_bytes()).hexdigest(),scope='Real controller input through the blended title, player choice, Options, credits, free play, pause, continue, Boss Rush start, the unskipped intro and the idle attract sequence; Debug level selection and two-player turns have separate checks.')
(ROOT/'reports/frontend-runtime-tests.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report))
