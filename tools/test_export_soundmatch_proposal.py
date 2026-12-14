import io
import json
import zipfile
import pytest
from export_soundmatch_proposal import package
from skell_match_core.chain_diagnosis import editable_proposal


def fixture():
    p=editable_proposal({'send_high_hz':5000},seed='test',reference_sha256='a'*64,engine_sha256='b'*64)
    r={k:p[k] for k in ('recipe_sha256','engine_sha256','reference_sha256')}
    r.update(scope='full_nominal_plus6',selection_qualified=True,recordings=[dict(recording=str(i),source_sha256=str(i)*64,input_gain_db=2.,nominal_dbtp=-3.,stress_dbtp=-1.2,stress_input_db=6) for i in (1,2,3)])
    return p,r


def test_package():
    p,r=fixture();data=package(p,r,title='Research',input_gain_db=2.)
    assert data==package(p,r,title='Research',input_gain_db=2.)
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        assert z.namelist()==['preset.json'];assert z.testzip() is None;d=json.loads(z.read('preset.json'))
    assert d['schemaVersion']==2 and d['globals']['inputDb']==2.
    assert d['chain'][0]['type']==59 and d['chain'][0]['enabled']
    assert not any(s['enabled'] for s in d['chain'][1:])
    assert json.loads(d['chain'][0]['nativeMatchState'])['recipe']['send_high_hz']==5000


def test_reject_unsafe():
    p,r=fixture();r['recordings'][0]['stress_dbtp']=0.
    with pytest.raises(ValueError):package(p,r,title='Research',input_gain_db=2.)


def test_title():
    p,r=fixture()
    with pytest.raises(ValueError):package(p,r,title='',input_gain_db=2.)
