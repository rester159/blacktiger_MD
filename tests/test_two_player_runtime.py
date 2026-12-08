"""v2.1: PLAY with 1P/2P choice and arcade-style alternating two-player turns."""
import hashlib,json,struct
from test_runtime import ROOT,Runner,state,put,check_video_cache
START,A,B,UP,DOWN,LEFT,RIGHT=8,2,1,16,32,64,128
rom=ROOT/'out/release/rom.bin';checks=[]
def check(name,ok):
 assert ok,name
 checks.append(name)
r=Runner(rom);r.run(100)
def tap(key):r.run(6,key);r.run(6)
def front():return list(r.read('frontend',9))
def players():
 d=r.read('players',8);return dict(count=d[0],current=d[1],started=d[2],out=d[3],waiting=int.from_bytes(d[4:8],'big'))
def die():
 """End the current life through the real death branch (timer expiry path)."""
 s=state(r);s.mode=4;s.mode_timer=1;put(r,s);r.write('player_death',0,bytes(9))
 for _ in range(60):
  r.run(1)
  if state(r).mode!=4:break
 else:raise AssertionError('death did not finish')
 r.run(2)
def play():
 """Skip the round-start notice so the injected state is in active play."""
 r.run(6);r.write('round_ready',0,b'\0');r.run(6)
check('title opens on PLAY',front()[1:3]==[0,0])
tap(START);check('Start on PLAY shows the 1P/2P choice with 1P picked',front()[5]==1 and front()[8]==0 and state(r).mode==0)
r.capture('v21-title-players.png')
tap(RIGHT);check('Right picks 2P',front()[8]==1)
tap(LEFT);check('Left picks 1P',front()[8]==0)
tap(B);check('B closes the choice',front()[5]==0 and state(r).mode==0)
tap(START);tap(RIGHT);tap(A)
check('A starts a two-player game',state(r).mode==9 and front()[0]==2 and players()['count']==2 and players()['current']==0)
r.skip_intro();r.run(10)
s=state(r);check('player 1 starts Round 1 with the option lives',s.mode==1 and s.round==0 and s.p.lives==3)
r.capture('v21-2p-ready-player1.png');play()
x0=state(r).p.x;r.run(20,0,RIGHT);check('pad 2 does not move player 1',state(r).p.x==x0)
r.run(20,RIGHT);check('pad 1 moves player 1',state(r).p.x>x0)
# Give player 1 a distinct state, then lose a life.
# Player 1 is in Round 2 when the life is lost; player 2 has not played yet.
s=state(r);s.round=1;s.score=5000;s.coins=777;s.p.weapon=3;s.spawned[5]=2;s.spawned[6]=1;put(r,s)
r.write('container_keys',0,b'\2');r.write('shop_antidotes',0,b'\1');r.write('progress_max_hp',0,b'\4')
die()
s=state(r);p=players()
check('losing a life passes the turn to player 2',p['current']==1 and p['started']==3 and p['waiting']==5000)
check('player 2 starts a fresh Round 1',s.mode==1 and s.round==0 and s.score==0 and s.coins==200 and s.p.lives==3 and s.p.weapon==1 and s.spawned[5]==0
 and r.read('container_keys',1)==b'\0' and r.read('shop_antidotes',1)==b'\0' and r.read('progress_max_hp',1)[0]<4)
r.run(40);r.capture('v21-2p-ready-player2.png');play()
check_video_cache(r,state(r));checks.append('player 2 sees Round 1 scenery')
x0=state(r).p.x;r.run(20,RIGHT);check('pad 1 does not move player 2',state(r).p.x==x0)
r.run(20,0,RIGHT);check('pad 2 moves player 2',state(r).p.x>x0)
s=state(r);s.score=90;s.spawned[9]=2;put(r,s);r.run(4);r.capture('v21-2p-hud.png')
die()
s=state(r);p=players()
check('player 2 losing a life returns the turn to player 1',p['current']==0 and p['waiting']==90)
check('player 1 resumes with their own score, zenny, weapon, items and round state',s.mode==1 and s.round==1 and s.score==5000 and s.coins==777 and s.p.weapon==3 and s.p.lives==2
 and s.spawned[5]==2 and s.spawned[6]==0 and s.spawned[9]==0 and r.read('container_keys',1)==b'\2' and r.read('shop_antidotes',1)==b'\1' and r.read('progress_max_hp',1)==b'\4')
play();check_video_cache(r,state(r));checks.append('player 1 sees Round 2 scenery again')
die()
s=state(r);check('player 2 resumes with their own state',players()['current']==1 and s.round==0 and s.score==90 and s.p.lives==2 and s.spawned[9]==2 and s.spawned[5]==0)
# Player 2 down to the last life: no turn change on game over until the continue offer ends.
play();s=state(r);s.p.lives=1;put(r,s);die()
s=state(r);check('last life lost shows GAME OVER for that player',s.mode==7 and players()['current']==1)
r.run(30);r.capture('v21-2p-game-over.png')
credits=front()[4]
for _ in range(1300):
 r.run(1)
 if state(r).mode!=7:break
s=state(r);p=players()
check('an unused continue hands the game to player 1',s.mode==1 and p['current']==0 and p['out']==2 and s.score==5000 and s.p.lives==1 and front()[4]==credits)
# Player 1 alone now: a lost life restarts the same player.
play();s=state(r);s.p.lives=2;put(r,s);die()
check('the remaining player keeps playing alone',players()['current']==0 and state(r).mode==1 and state(r).p.lives==1)
play();die();check('last player out reaches GAME OVER',state(r).mode==7)
r.run(440);check('the continue offer is up',r.read('game_over',3)[2]==2);r.run(6,START);r.run(6)
s=state(r);check('Start continues the same player and spends a credit',s.mode==1 and players()['current']==0 and front()[4]==credits-1 and s.p.lives==3 and s.score==0)
play();s=state(r);s.p.lives=1;put(r,s);die()
for _ in range(1300):
 r.run(1)
 if state(r).mode==0:break
check('both players out returns to the title flow',state(r).mode==0)
check('player 1 best score opens initials entry',front()[1]==6 and r.read('high_score_player',1)==b'\0')
r.run(30);r.capture('v21-2p-initials.png')
for _ in range(3):tap(A)
check('player 2 does not qualify, so the table follows',front()[1]==5)
table=r.read('high_scores',40);check('player 1 record leads the Play table',struct.unpack('>I',table[:4])[0]==5000 and r.read('high_score_mode',1)==b'\0')
r.close()
report=dict(passed=True,checks=checks,rom_sha256=hashlib.sha256(rom.read_bytes()).hexdigest(),scope=__doc__+' Turn changes use the real death branch with injected lives and state; menu and play input come from controller 1 and controller 2.')
(ROOT/'reports/two-player-runtime-tests.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report))
