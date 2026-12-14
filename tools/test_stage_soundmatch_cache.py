import base64
import copy
import hashlib
import io
import json
from pathlib import Path
import tempfile
import unittest
import zipfile
from stage_soundmatch_cache import stage


def archive(schema='skell.native-vocal-style.v1', effect=59):
    slots=[dict(slotId=i,type=0,enabled=False)for i in range(16)]
    slots[0].update(type=effect,enabled=True,nativeMatchState=json.dumps(dict(schema=schema,recipe={})))
    b=io.BytesIO()
    with zipfile.ZipFile(b,'w')as z:z.writestr('preset.json',json.dumps(dict(schemaVersion=2,chain=slots)))
    return b.getvalue()


def inputs(tmp_path):
    raw=archive();h=hashlib.sha256(raw).hexdigest();(tmp_path/'trial.skellpreset').write_bytes(raw)
    row=dict(id='existing',artistId='artist',artist='Artist',title='Existing',type='main',pair='main',sha256=h,history=[h],payload=base64.b64encode(raw).decode())
    base=dict(schema=1,generation=121,entries=[row])
    manifest=dict(schema='skell.native-cache-preview.v1',base_generation=121,generation=122,entries=[dict(id='new_research',artistId='artist',artist='Artist',title='Research',type='main',pair='main',sha256=h,file='trial.skellpreset',status='research_only')])
    return base,manifest


class CachePreviewTests(unittest.TestCase):
    def test_append(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d);b,m=inputs(p);old=copy.deepcopy(b);out=json.loads(stage(b,m,p))
            self.assertEqual(b,old);self.assertEqual(out['generation'],122);self.assertEqual(out['entries'][0],old['entries'][0]);self.assertEqual(len(out['entries']),2)

    def test_reject(self):
        for failure in ('base','generation','duplicate','approved','checksum','path','schema','effect'):
            with self.subTest(failure=failure), tempfile.TemporaryDirectory() as d:
                p=Path(d);b,m=inputs(p);r=m['entries'][0]
                if failure=='base':m['base_generation']=120
                if failure=='generation':m['generation']=121
                if failure=='duplicate':r['id']='existing'
                if failure=='approved':r['status']='approved'
                if failure=='checksum':r['sha256']='0'*64
                if failure=='path':r['file']='../trial.skellpreset'
                if failure in ('schema','effect'):
                    data=archive(schema='unsupported' if failure=='schema' else 'skell.native-vocal-style.v1',effect=4 if failure=='effect' else 59);(p/'trial.skellpreset').write_bytes(data);r['sha256']=hashlib.sha256(data).hexdigest()
                with self.assertRaises(ValueError):stage(b,m,p)

if __name__=='__main__':unittest.main()
