"""Protect the reviewed Preview 34 Hotfix 3 menu layouts.

Update the hash manifest only when a menu change has been reviewed.
"""
from pathlib import Path
import hashlib,json,xml.etree.ElementTree as E
s=Path(__file__).resolve().parents[1]
manifest=json.loads((s/'tests/fixtures/Preview12-protected-menu-hashes.json').read_text())
for f,sha in manifest.items():
 data=(s/f).read_bytes()
 assert hashlib.sha256(data).hexdigest()==sha,f+' changed'
expected=json.loads((s/'tests/fixtures/Preview12-cityhall-pages.json').read_text())
pages=E.parse(s/'data/gui/cityhall.xml').findall('.//SwitchComponent/Panel')
def canonical(p):
 for x in p.iter():
  if x.text is not None: x.text=x.text.strip() or None
  if x.tail is not None: x.tail=x.tail.strip() or None
 return E.tostring(p,encoding='unicode')
assert {p.get('name'):canonical(p) for p in pages if p.get('name') not in ('MayorPage','CouncilPage','WeatherPage')}=={n:canonical(E.fromstring(v)) for n,v in expected.items() if n not in ('MayorPage','CouncilPage','WeatherPage')},'Audited non-Mayor City Hall page changed'
cmake=(s/'data/gui/CMakeLists.txt').read_text()
for p in (s/'data/gui').glob('*.xml'):assert p.name in cmake,p.name+' missing build registration'
for p in (s/'data/gui').rglob('*.xml'):
 for panel in E.parse(p).findall('.//Panel'):
  if not (float(panel.get('width','0'))>0 and float(panel.get('height','0'))>0):assert panel.get('resizable')=='yes',(p,panel.attrib)
print('PASS audited menus, menu images, City Hall pages, GUI build registration and panel sizing')
