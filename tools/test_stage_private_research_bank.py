import base64,copy,hashlib,json
import pytest
from native_package_io import encode,decode
from stage_private_research_bank import stage


def fixture(tmp_path):
    slots=[dict(slotId=i,type=0,enabled=False) for i in range(16)];slots[0].update(type=4,enabled=True);slots[1].update(type=59,enabled=True,nativeMatchState='{}')
    raw=encode(dict(schemaVersion=2,chain=slots));h=hashlib.sha256(raw).hexdigest();(tmp_path/'trial.skellpreset').write_bytes(raw)
    row=dict(id='existing',artistId='artist',artist='Artist',title='Existing',type='main',pair='main',sha256=h)
    base=dict(schema=1,generation=121,entries=[dict(row,history=[h],payload=base64.b64encode(raw).decode())])
    m=dict(schema='skell.private-research-overlay.v1',base_generation=121,generation=122,entries=[dict(row,id='new_research',file='trial.skellpreset',status='research_only',production_approved=False)])
    return base,m,raw


def test_append_exact_bytes(tmp_path):
    b,m,raw=fixture(tmp_path);old=copy.deepcopy(b);r=json.loads(stage(b,m,tmp_path,decode));assert b==old and r['entries'][0]==old['entries'][0];assert base64.b64decode(r['entries'][1]['payload'])==raw


@pytest.mark.parametrize('failure',['id','approval','hash','path','generation','empty'])
def test_reject(tmp_path,failure):
    b,m,_=fixture(tmp_path);r=m['entries'][0]
    if failure=='id':r['id']='existing'
    if failure=='approval':r['production_approved']=True
    if failure=='hash':r['sha256']='0'*64
    if failure=='path':r['file']='../trial.skellpreset'
    if failure=='generation':m['generation']=121
    if failure=='empty':m['entries']=[]
    with pytest.raises(ValueError):stage(b,m,tmp_path,decode)
