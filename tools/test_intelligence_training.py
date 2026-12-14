import unittest
import numpy as np
from intelligence_training import fit_training, inspect_holdout

class TrainingTests(unittest.TestCase):
    def setUp(self):
        self.rate=16000
        self.a=np.random.default_rng(4).normal(0,.03,(32000,2))
        self.b=self.a*.5
    def fit(self,b,trim=-12):
        return fit_training(self.a,b,self.rate,trim,confirmed_pair=True)
    def test_gain(self):
        q=self.fit(self.b);self.assertAlmostEqual(q['gain_db'],6.020599913,places=7)
        self.assertLess(q['train']['level_error_db'],1e-7)
        self.assertFalse(q['holdout_inspected'])
    def test_holdout_invariant(self):
        expected=self.fit(self.b)
        for mode in ('silent','shifted','loud','nan'):
            x=self.b.copy();tail=x[16000:]
            if mode=='silent':tail[:]=0
            if mode=='shifted':tail[:]=np.roll(tail,42,axis=0)
            if mode=='loud':tail[:]*=100
            if mode=='nan':tail[:]=np.nan
            self.assertEqual(self.fit(x),expected)
    def test_trim_ceiling(self):
        q=self.fit(self.b,-3);self.assertEqual(q['gain_db'],3)
        self.assertAlmostEqual(q['train']['level_error_db'],3.020599913,places=7)
    def test_training_peak_impossible(self):
        with self.assertRaises(ValueError):self.fit(self.b*1000,-24)
    def test_training_shift(self):
        with self.assertRaises(ValueError):self.fit(np.roll(self.b,42,axis=0))
    def test_holdout_alignment(self):
        x=self.b.copy();x[16000:]=np.roll(x[16000:],42,axis=0)
        self.fit(x)
        with self.assertRaises(ValueError):inspect_holdout(self.a,x,self.rate,confirmed_pair=True)
    def test_holdout_level(self):
        x=self.b.copy();x[16000:]*=.5
        q=inspect_holdout(self.a,x,self.rate,confirmed_pair=True)
        self.assertAlmostEqual(q['metrics']['level_error_db'],12.041199826,places=7)
    def test_confirmation(self):
        with self.assertRaises(ValueError):fit_training(self.a,self.b,self.rate,-3)
        with self.assertRaises(ValueError):inspect_holdout(self.a,self.b,self.rate)
if __name__=='__main__':unittest.main()
