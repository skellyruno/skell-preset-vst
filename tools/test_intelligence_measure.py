import unittest
import numpy as np
from scipy import signal
from intelligence_measure import compare, peak

class MeasurementTests(unittest.TestCase):
    def setUp(self):
        self.rate=16000
        rng=np.random.default_rng(923)
        self.a=rng.normal(0,.03,(32000,2))
        self.b=self.a*.5
    def test_gain(self):
        q=compare(self.a,self.b,self.rate,confirmed_pair=True)
        self.assertAlmostEqual(q['gain_db'],6.0205999133,places=7)
        self.assertLess(q['holdout_after']['level_error_db'],1e-7)
        self.assertTrue(q['peak_gate'])
    def test_provenance(self):
        with self.assertRaises(ValueError):compare(self.a,self.b,self.rate)
    def test_lag(self):
        with self.assertRaises(ValueError):compare(self.a,np.roll(self.b,42,axis=0),self.rate,confirmed_pair=True)
    def test_length(self):
        with self.assertRaises(ValueError):compare(self.a,self.b[:-1],self.rate,confirmed_pair=True)
    def test_silent(self):
        with self.assertRaises(ValueError):compare(self.a,np.zeros_like(self.a),self.rate,confirmed_pair=True)
    def test_peak_boundary(self):
        x=np.random.default_rng(9).normal(0,.04,(140000,2))
        x[65535:65537]=.99
        expected=max(np.max(np.abs(x)),np.max(np.abs(signal.resample_poly(x,4,1,axis=0))))
        self.assertAlmostEqual(peak(x),expected,places=10)
    def test_holdout_not_fit(self):
        x=self.b.copy();x[len(x)//2:]*=.5
        q=compare(self.a,x,self.rate,confirmed_pair=True)
        self.assertAlmostEqual(q['gain_db'],6.0205999133,places=7)
        self.assertAlmostEqual(q['holdout_after']['level_error_db'],6.0205999133,places=7)
if __name__=='__main__':unittest.main()
