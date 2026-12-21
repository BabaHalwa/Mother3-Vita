# SPDX-License-Identifier: GPL-2.0-only
"""Generate runtime identities from reviewed metadata, without opening any ROM."""
import json,re
from pathlib import Path
root=Path(__file__).resolve().parent
rows=json.loads((root/'rom_manifest.json').read_text(encoding='utf-8'))
langs={'en':'en','es':'es','fr':'fr','de':'de','pt-BR':'pt_BR','it':'it','pl':'pl','ru':'ru'}
profiles={'english-v13a':1,'shared-v13a-layout':1,'normal-only-pending':0}
assert len(rows)==16 and len({r['id'] for r in rows})==16
text='// Generated compatibility metadata; no ROM code or assets.\n'
for r in rows:
 assert re.fullmatch('[a-z0-9-]+',r['id']) and re.fullmatch('[0-9a-f]{64}',r['sha256'])
 assert r['size']==33554432 and r['profile'] in profiles
 text+='{"%s",Language::%s,"%s",%s,0x%su,"%s",%uu,%uu},\n'%(r['id'],langs[r['language']],r['translation_version'],'true' if r['audio']=='hq' else 'false',r['crc32'],r['sha256'],r['size'],profiles[r['profile']])
out=root/'rom_variants.inc'
if not out.exists() or out.read_text(encoding='utf-8')!=text:out.write_text(text,encoding='utf-8')
print('Generated 16 exact identities')
