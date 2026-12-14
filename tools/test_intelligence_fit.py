import os
import hashlib, pathlib, tempfile, unittest, zipfile, json
import numpy as np
import intelligence_fit as f

class FitTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        p=pathlib.Path(os.environ.get('SKELL_FIT_RENDERER', str(pathlib.Path(__file__).with_name('fit_primitives.so'))))
        cls.render=staticmethod(f.renderer(p,hashlib.sha256(p.read_bytes()).hexdigest()))
        cls.rate=16000; t=np.arange(cls.rate*4)/cls.rate
        x=.08*(1+.7*np.sin(2*np.pi*3*t))*(np.sin(2*np.pi*170*t)+.4*np.sin(2*np.pi*2500*t)+.3*np.sin(2*np.pi*800*t));cls.x=np.column_stack([x,x*.92]).astype(np.float32)
        cls.target=cls.render(cls.x,cls.rate,f.norm(2500,-3,1,-24,2),True,True,-3)
    def test_fit_holdout(self):
        q,y=f.optimize(self.x,self.target,self.rate,self.render,confirmed=True)
        self.assertTrue(q['eligible_for_listening']);self.assertLess(q['holdout_nrmse'],.035);self.assertLess(q['training_nrmse'],q['training_baseline_nrmse']);self.assertEqual(y.shape,self.x.shape)
        with tempfile.TemporaryDirectory() as d:
            p=pathlib.Path(d)/'trial.skellpreset';f.export(q,p)
            with zipfile.ZipFile(p) as z:doc=json.loads(z.read('preset.json'))
            self.assertEqual(doc['schemaVersion'],2);self.assertEqual(len(doc['chain']),16);self.assertEqual(doc['globals']['macros'],[.5]*8);self.assertTrue(all(0<=x<=1 for s in doc['chain'] for x in s['params']));self.assertRaises(FileExistsError,f.export,q,p)
    def test_unconfirmed(self):
        with self.assertRaises(ValueError):f.optimize(self.x,self.target,self.rate,self.render)
    def test_misaligned(self):
        with self.assertRaises(ValueError):f.optimize(self.x,np.roll(self.target,43,axis=0),self.rate,self.render,confirmed=True)
    def test_bad_geometry(self):
        with self.assertRaises(ValueError):f.optimize(self.x,self.target[:-1],self.rate,self.render,confirmed=True)
    def test_holdout_not_used_for_selection(self):
        q,_=f.optimize(self.x,self.target,self.rate,self.render,confirmed=True);a=self.target.copy();a[len(a)//2:]*=.9
        r,_=f.optimize(self.x,a,self.rate,self.render,confirmed=True)
        self.assertEqual(q['params'],r['params']);self.assertEqual(q['trimDb'],r['trimDb']);self.assertEqual(q['training_nrmse'],r['training_nrmse']);self.assertNotEqual(q['holdout_nrmse'],r['holdout_nrmse'])
    def test_bad_renderer_hash(self):
        with self.assertRaises(ValueError):f.renderer(pathlib.Path(os.environ.get('SKELL_FIT_RENDERER', str(pathlib.Path(__file__).with_name('fit_primitives.so')))),'0'*64)
    def test_no_export_without_gate(self):
        with tempfile.TemporaryDirectory() as d:
            with self.assertRaises(ValueError):f.export({'eligible_for_listening':False},pathlib.Path(d)/'x.skellpreset')
if __name__=='__main__':unittest.main()
