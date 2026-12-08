"""The title shows the approved MD under the original wordmark; the idle attract replay stays original."""
import hashlib,json
import numpy as np
from PIL import Image
from test_runtime import ROOT,Runner,state
r=Runner(ROOT/'out/release/rom.bin');r.run(100)
def tap(key):r.run(12,key);r.run(12)
def shot(name):Image.fromarray(r.frame).save(ROOT/'screenshots'/name)
original=r.frame.copy();shot('00_main_title.png')
stamp=original[216:224,0:24].copy();assert np.count_nonzero(stamp)>30,'Version missing on main menu'
# The whole stamp (e.g. v2.0 or v1.9.9) is drawn: its last glyph column is lit, nothing after it.
text='v'+(ROOT/'VERSION').read_text().strip();width=sum(1 if c=='.' else 3 for c in text)+len(text)-1
columns=np.count_nonzero(stamp.any(axis=2),axis=0)
assert columns[width-1]>0 and not columns[width:].any(),('Version stamp width',text,width,list(columns))
assert list(r.read('frontend',3))==[1,0,0]
# The unified title carries the approved MD under the original wordmark.
assert np.count_nonzero(original[104:136,96:160])>500,'MD is blank on the title'
# Logo tiles stay on BG_B while menu navigation updates only BG_A.
tap(32);tap(32);tap(8);assert r.read('frontend',2)==bytes([1,2])
assert np.array_equal(r.frame[216:224,0:24],stamp),'Version missing on Options'
shot('options.png')
tap(1);assert r.read('frontend',3)==bytes([1,0,2])
assert np.array_equal(original[24:136],r.frame[24:136]),'Options return lost the logo'
# Left alone, the title gives way to the original ranking screen without the MD.
r.run(440);assert r.read('frontend',2)==bytes([1,1]) and r.read('attract_running',1)==b'\1','title did not start the original attract replay'
assert np.count_nonzero(r.frame[104:136,96:160])<np.count_nonzero(original[104:136,96:160]),'MD is drawn over the original attract screen'
shot('attract_ranking.png')
r.close()
report=dict(passed=True,rom_sha256=hashlib.sha256((ROOT/'out/release/rom.bin').read_bytes()).hexdigest(),title_md=True,version_on_title_and_options=True,options_return=True,attract_original=True,scope='Actual ROM screenshots through controller-driven title and Options transitions and the idle attract replay. The approved MD alone is reduced to 64x32 using existing title palettes; original wordmark pixels remain unchanged.')
(ROOT/'reports/home-logo-runtime-tests.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report))
