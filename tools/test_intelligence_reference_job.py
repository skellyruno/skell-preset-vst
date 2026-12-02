import copy
import hashlib
import tempfile
from pathlib import Path
import unittest
from intelligence_reference_job import resolve_job

class TestReferenceJob(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory();self.root=Path(self.tmp.name)
        context={'surface':'studio','id':'session1','revision':4}
        self.h={'schema':'skell.intelligence.assistant.v1','status':'handoff','userApproved':True,'executed':False,'intent':'reference.compare','context':context.copy(),'details':{'mode':'paired','referenceId':'ref1','sourceId':'take1','requiresMeasuredRender':True,'requiresListening':True,'automaticPromotion':False}}
        self.r={'schema':'skell.intelligence.local-reference.v1','context':context.copy(),'referenceId':'ref1','sourceId':'take1','pairConfirmed':True,'files':{}}
        for role,name in [('dry','dry.wav'),('reference','ref.wav'),('preview','plan.json'),('renderer','renderer.exe')]:
            path=self.root/name;path.write_bytes(role.encode());self.r['files'][role]={'file':name,'sha256':hashlib.sha256(role.encode()).hexdigest()}
    def tearDown(self):self.tmp.cleanup()
    def resolve(self):return resolve_job(self.h,self.r,self.root,confirmed=True)
    def test_exact_files(self):self.assertEqual(self.resolve()['paths']['dry'],self.root/'dry.wav')
    def test_explicit_confirmation(self):
        with self.assertRaises(ValueError):resolve_job(self.h,self.r,self.root)
    def test_stale_context(self):
        self.h['context']['revision']=5
        with self.assertRaises(ValueError):self.resolve()
    def test_profile_only(self):
        self.h['details']['mode']='profile'
        with self.assertRaises(ValueError):self.resolve()
    def test_unconfirmed_pair(self):
        self.r['pairConfirmed']=False
        with self.assertRaises(ValueError):self.resolve()
    def test_changed_file(self):
        (self.root/'ref.wav').write_bytes(b'changed')
        with self.assertRaises(ValueError):self.resolve()
    def test_path_escape(self):
        self.r['files']['reference']['file']='../secret.wav'
        with self.assertRaises(ValueError):self.resolve()
    def test_website(self):
        self.h['context']['surface']='website';self.r['context']['surface']='website'
        with self.assertRaises(ValueError):self.resolve()
    def test_promotion(self):
        self.h['details']['automaticPromotion']=True
        with self.assertRaises(ValueError):self.resolve()
    def test_reference_identity(self):
        self.h['details']['referenceId']='different'
        with self.assertRaises(ValueError):self.resolve()
    def test_role_alias(self):
        self.r['files']['reference']=copy.deepcopy(self.r['files']['dry'])
        with self.assertRaises(ValueError):self.resolve()

if __name__=='__main__':unittest.main()
