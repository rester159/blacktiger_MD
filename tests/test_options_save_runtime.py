"""Options persist in SRAM across power cycles; v2.1 and older records migrate; BUTTONS remaps play."""
import ctypes as C,hashlib,json,struct
from test_runtime import ROOT,Runner,state
rom=ROOT/'out/release/rom.bin';checks=[]
def check(name,ok):assert ok,name;checks.append(name)
def memory(r):
 r.lib.retro_get_memory_data.argtypes=[C.c_uint];r.lib.retro_get_memory_data.restype=C.c_void_p
 return (C.c_ubyte*65536).from_address(r.lib.retro_get_memory_data(0))
def boot(saved=None):
 r=Runner(rom,skip_boot=False);m=memory(r);m[:]=bytes([255])*65536
 if saved is not None:m[:]=saved
 for _ in range(750):
  r.run(1)
  if r.read('boot_done',1)==b'\1':break
 else:raise AssertionError('Boot did not finish')
 r.run(80);return r
def tap(r,key):r.run(8,key);r.run(8)
def settings(r):return list(r.read('settings',8))
DEFAULTS=[1,4,0,1,1,1,3,0]
r=boot();check('fresh cartridge uses defaults',settings(r)==DEFAULTS)
# Change one row of every kind through the real Options screen.
tap(r,32);tap(r,32);tap(r,2)
tap(r,128)                       # LIVES 3 -> 5
tap(r,32);tap(r,64)              # DIFFICULTY 5 -> 4
tap(r,32);tap(r,2)               # CONTINUE YES -> NO
tap(r,32);tap(r,64);tap(r,64);tap(r,64) # CREDITS 3 -> FREE
tap(r,32);tap(r,2)               # LV7 JUMP -> ASSIST
tap(r,32);tap(r,2)               # BUTTONS TYPE 1 -> TYPE 2 (A jump, B attack)
tap(r,32);tap(r,2)               # MUSIC -> OFF
expected=[2,3,1,0,0,1,0,1]
check('Options edits reach the settings',settings(r)==expected)
r.capture('v21-options-edited.png')
tap(r,1);r.run(30);saved=bytes(memory(r));r.close()
r=boot(saved);check('every option survives a power cycle',settings(r)==expected)
# TYPE 2 in play: A jumps and B attacks; the menus keep A confirm.
r.start_game();r.run(60);s=state(r);y=s.p.y
r.run(5,1<<1);s=state(r);check('TYPE 2: A jumps',s.p.vy<0 and s.p.y<y)
r.run(90);r.run(3,1<<0);check('TYPE 2: B attacks',any(r.read('player_daggers',18*9)[i*18+14] for i in range(9)));r.close()
# A v2.0.1 save kept Arcade (bytes 0-6) then Home (7-13). The Home values become the settings;
# the old Arcade coinage stays in the reserved byte, unused.
payload=bytes([0,7,6,1,1,1,9, 3,2,2,0,1,0,42])
record=bytearray(b'BTSC'+struct.pack('>H',5)+payload)
h=2166136261
for b in record[4:20]:h=((h^b)*16777619)&0xffffffff
record+=struct.pack('>I',h)
legacy=bytearray([255])*65536
for i,b in enumerate(record):legacy[(512+i)*2+1]=b
r=boot(legacy);migrated=[3,2,0,0,1,0,42,0]
check('v2.0.1 Home settings migrate',settings(r)==migrated)
r.run(30);again=bytes(memory(r));r.close()
r=boot(again);check('migrated settings are rewritten in the new format',settings(r)==migrated and bytes(again[(544+i)*2+1] for i in range(4))==b'BTSE');r.close()
# A v2.1 BTSD record kept the old coinage where BUTTONS now lives; it becomes TYPE 1.
def fnv(b):
 h=2166136261
 for x in b:h=((h^x)*16777619)&0xffffffff
 return h
v21=bytearray(b'BTSD'+struct.pack('>H',9)+bytes([2,6,7,1,0,1,12,1]))
v21+=struct.pack('>I',fnv(v21[4:14]))
image=bytearray([255])*65536
for i,b in enumerate(v21):image[(512+i)*2+1]=b
r=boot(image);check('v2.1 settings migrate with the default BUTTONS layout',settings(r)==[2,6,0,1,0,1,12,1])
r.run(30);again=bytes(memory(r));r.close()
r=boot(again);check('v2.1 settings are rewritten as BTSE',settings(r)==[2,6,0,1,0,1,12,1] and bytes(again[(544+i)*2+1] for i in range(4))==b'BTSE');r.close()
report=dict(passed=True,checks=checks,rom_sha256=hashlib.sha256(rom.read_bytes()).hexdigest(),scope=__doc__+' Controller-driven Options edits; SRAM captured and restored through the libretro core.')
(ROOT/'reports/options-save-runtime-tests.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report))
