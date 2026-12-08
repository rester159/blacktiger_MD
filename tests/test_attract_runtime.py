"""Source attract timeline behind the blended title: saved rankings, demonstration, table and clean exits."""
import ctypes as C,gzip,hashlib,json,struct
from test_runtime import ROOT,Runner,state,put
rom=ROOT/'out/release/rom.bin';raw=gzip.decompress((ROOT/'reference/attract_oracle_frames.bin.gz').read_bytes())
checks=[]
def check(name,ok):assert ok,name;checks.append(name)
def memory(r):
 r.lib.retro_get_memory_data.argtypes=[C.c_uint];r.lib.retro_get_memory_data.restype=C.c_void_p
 return (C.c_ubyte*65536).from_address(r.lib.retro_get_memory_data(0))
def tap(r,key):r.run(6,key);r.run(6)
def boot(saved=None):
 r=Runner(rom,skip_boot=False);m=memory(r);m[:]=bytes([255])*65536
 if saved is not None:m[:]=saved
 for _ in range(750):
  r.run(1)
  if r.read('boot_done',1)==b'\1':break
 else:raise AssertionError('Opening did not complete')
 r.run(80);return r
def glyph(r,bank,c):
 at=r.symbols['attract_chars'+str(bank)]+(ord(c)-32)*2
 return int.from_bytes(rom.read_bytes()[at:at+2],'big')
def row(r,y):
 v=(C.c_ubyte*65536).in_dll(r.lib,'vram')
 return [(v[(0xc000+y*128+x*2)^1]<<8)|v[(0xc001+y*128+x*2)^1] for x in range(32)]
def frame(r):return int.from_bytes(r.read('attract_frame'),'big')
def idle(r):
 # The untouched title stands in for the source prompt screen, then the demonstration takes over.
 for _ in range(600):
  r.run(1)
  if r.read('frontend',2)[1]==1:return
 raise AssertionError('Idle title did not reach the source demonstration')
def ranking(r):
 # After the demonstration the recording wraps to its ranking screen.
 idle(r)
 for _ in range(3200):
  r.run(1)
  if frame(r)==100:return
 raise AssertionError('Demonstration did not reach the source ranking')
def text(r,word):
 # Any of the three source text palettes, anywhere in the prompt rows.
 for y in range(12,25):
  line=row(r,y)
  for bank in (0,7,24):
   want=[glyph(r,bank,c) for c in word]
   if any(line[x:x+len(want)]==want for x in range(33-len(want))):return True
 return False
record=bytearray(b'BTL2'+struct.pack('>I',1))
# The attract ranking shows the PLAY table. The Boss Rush table is verified by
# test_high_score_table_runtime.py.
entries=[(90000,b'ACE',0),(80000,b'BOB',0),(70000,b'CAT',0),(60000,b'DAN',0),(50000,b'EVE',0)]
for score,name,mode in entries:record+=struct.pack('>I3sB',score,name,mode)
h=2166136261
for b in record[4:48]:h=((h^b)*16777619)&0xffffffff
record+=struct.pack('>I',h)
saved=bytearray([255])*65536
for i,b in enumerate(record):saved[(32+i)*2+1]=b
r=boot(saved);idle(r)
check('Idle title enters the source demonstration without spending a credit',r.read('attract_running',1)==b'\1' and r.read('frontend',9)[4]==0 and 1338<=frame(r)<1368)
sram=bytes(memory(r));records=r.read('high_scores',40);initial_game_score=state(r).score
seen=set();prompt=set();coin=False;done=False;wrapped=False;last=-1;demo_last=0;samples=0
# Read the actual native replay state out of the shared title-only workspace.
for _ in range(3600):
 r.run(1);at=frame(r)
 if r.read('frontend',2)[1]!=1:done=True;break
 if at<last:
  assert not wrapped,(at,last);wrapped=True;demo_last=last
 last=at
 if wrapped and at==100:
  check('Saved high score appears in arcade header',row(r,1)[12:21]==[glyph(r,7,c) for c in '   900000'])
  for i,(score,name,_) in enumerate(entries):
   y=16+i*2
   # Source ranking layout (MAME boot capture): score with its appended zero ends at column 19,
   # column 20 stays blank and the initials occupy 21-23.
   check('Saved ranking '+str(i+1),row(r,y)[12:20]==[glyph(r,7,c) for c in str(score*10).rjust(8)] and row(r,y)[20]==glyph(r,0,' ') and row(r,y)[21:24]==[glyph(r,0,chr(c)) for c in name])
  r.capture('v15-attract-rankings.png')
 if not wrapped and at>1400 and not at%4:prompt.add(text(r,'PRESS START'));coin|=text(r,'INSERT COIN')
 if at%17 or r.read('attract_decoding',1)!=b'\0':continue
 source=raw[(at+150)*5126:(at+151)*5126]
 display=r.read('sprite_slot_for_key',4096+3334)[4096:]
 sx,sy=struct.unpack('<HH',source[:4])
 assert struct.unpack('>HH',display[:4])==(sx&511,(sy+16)&255),(at,'scroll')
 assert display[2822:]==(source[4614:5126] if not source[5]&4 else bytes(512)),(at,'sprites')
 assert r.read('high_scores',40)==records,(at,'records')
 samples+=1;seen.add(bool(display[5] and at>1367))
 if not wrapped and 1800<=at<1820:r.capture('v15-attract-demo.png')
 if not wrapped and 3600<=at<3620:r.capture('v15-attract-demo-late.png')
check('Source demonstration plays to the end of the recording',done and demo_last>=4000 and samples>150 and seen=={False,True})
check('Recording wraps to the source ranking for one ranking period',wrapped and 415<=last<=420)
check('Demonstration prompt flashes PRESS START and never asks for a coin',prompt=={False,True} and not coin)
check('Attract clock does not discard source ticks',int.from_bytes(r.read('pacing_discarded_ticks',4),'big')==0)
check('Demo never changes records, score, credits or SRAM',bytes(memory(r))==sram and state(r).score==initial_game_score and r.read('frontend',9)[4]==0)
check('Boss Rush table follows the PLAY ranking',r.read('frontend',2)[1]==5 and r.read('high_score_mode',1)==b'\2')
r.run(300);check('Table holds for one source ranking period',r.read('frontend',2)[1]==5)
r.run(130);check('Table returns to the title with PLAY selected',r.read('frontend',3)[1:3]==b'\0\0' and state(r).mode==0)
idle(r);check('Loop repeats from the title',r.read('attract_running',1)==b'\1' and 1338<=frame(r)<1368)
# Interrupt during gameplay rather than only at the start of the replay.
r.run(1700);r.run(24,8)
check('Start leaves the demonstration for the title without starting',r.read('frontend',3)[1:3]==b'\0\0' and state(r).mode==0 and r.read('frontend',9)[4]==0 and r.read('frontend',9)[5]==0)
r.capture('v21-attract-interrupted.png');r.run(100,8)
check('Held Start does not repeat',state(r).mode==0 and r.read('frontend',9)[5]==0)
r.run(8);tap(r,8);tap(r,8)
check('Start twice spends one credit and starts original introduction',state(r).mode==9 and r.read('frontend',9)[4]==2 and r.read('attract_running',1)==b'\0')
r.skip_intro();r.run(20)
check('Gameplay renderer restored after replay workspace reuse',state(r).mode==1 and int.from_bytes(r.read('video_cache_faults'),'big')==0)
# A real completed run records initials, then shows its table.
def finish(r,score):
 game=state(r);game.score=score;game.mode=2;put(r,game);r.run(10)
 game=state(r);game.mode=7;game.previous_input=0;put(r,game)
 r.write('game_over',0,struct.pack('>HBB',1,2,0));r.run(20)
finish(r,95000)
check('Qualifying run opens initials entry',r.read('frontend',2)[1]==6)
for _ in range(3):tap(r,2)
r.run(20)
check('Confirmed initials show the PLAY table',r.read('frontend',2)[1]==5 and r.read('high_score_mode',1)==b'\0' and r.read('high_scores',8)==struct.pack('>I3sB',95000,b'AAA',0))
new_save=bytes(memory(r));r.close();r=boot(new_save);ranking(r)
check('New initials persist after restart',row(r,16)[21:24]==[glyph(r,0,c) for c in 'AAA'] and int.from_bytes(r.read('high_score',4),'big')==95000)
r.close();r=boot(sram);ranking(r)
check('Power cycle preserves scores in attract rankings',r.read('high_scores',40)==records and row(r,16)[21:24]==[glyph(r,0,c) for c in 'ACE'])
tap(r,1);check('B exits attract to the title with PLAY selected',r.read('frontend',3)[1:3]==b'\0\0' and state(r).mode==0)
tap(r,8);tap(r,8);r.skip_intro();r.run(20)
check('Play starts cleanly after leaving attract',state(r).mode==1 and int.from_bytes(r.read('video_cache_faults'),'big')==0)
r.close()
# v1.9.7 report: a fresh table showed 200000 and lost every other default after one entry.
r=boot();ranking(r)
check('Fresh ranking keeps the arcade 20000 default',int.from_bytes(r.read('high_score',4),'big')==2000 and row(r,1)[12:21]==[glyph(r,7,c) for c in '    20000'])
defaults=[(2000,b'IMO'),(1800,b'MKP'),(1600,b'M.H'),(1400,b'Y.K'),(1200,b'Y.F')]
check('Fresh ranking holds all five arcade defaults',r.read('high_scores',40)==b''.join(struct.pack('>I3sB',s,n,0) for s,n in defaults))
tap(r,1);tap(r,8);tap(r,8);r.skip_intro();r.run(20)
finish(r,1700)
check('Mid-table score opens initials entry',r.read('frontend',2)[1]==6)
for _ in range(3):tap(r,2)
r.run(20)
check('Table after initials keeps the remaining defaults',r.read('high_scores',40)==b''.join(struct.pack('>I3sB',s,n,0) for s,n in [(2000,b'IMO'),(1800,b'MKP'),(1700,b'AAA'),(1600,b'M.H'),(1400,b'Y.K')]))
r.capture('v198-attract-defaults-after-entry.png')
tap(r,1);ranking(r)
expected=[(2000,'IMO'),(1800,'MKP'),(1700,'AAA'),(1600,'M.H'),(1400,'Y.K')]
check('Ranking after initials keeps the remaining defaults',all(row(r,16+i*2)[12:20]==[glyph(r,7,c) for c in str(s*10).rjust(8)] and row(r,16+i*2)[21:24]==[glyph(r,0,c) for c in n] for i,(s,n) in enumerate(expected)))
r.capture('v21-attract-ranking-after-entry.png');r.close()
report=dict(passed=True,checks=checks,source_frame_samples=samples,rom_sha256=hashlib.sha256(rom.read_bytes()).hexdigest(),scope=__doc__+' RGB333/palette and sprite-limit adaptation; original observed demo replay, not a second gameplay engine.')
(ROOT/'reports/attract-runtime-tests.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report))
