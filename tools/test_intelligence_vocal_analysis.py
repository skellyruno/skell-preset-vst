import unittest
import numpy as np
from intelligence_vocal_analysis import analyze

class Tests(unittest.TestCase):
    def setUp(self):
        self.r=24000;t=np.arange(2*self.r)/self.r
        self.low=np.column_stack([.1*np.sin(2*np.pi*300*t)]*2)
        self.high=np.column_stack([.1*np.sin(2*np.pi*6500*t)]*2)
    def test_tone(self):
        a=analyze(self.low,self.r)['vocal'];b=analyze(self.high,self.r)['vocal']
        self.assertGreater(a['band_shares'][1],.99);self.assertGreater(b['band_shares'][4],.99)
    def test_stereo(self):
        x=self.low.copy();x[:,1]*=-1
        v=analyze(x,self.r)['vocal'];self.assertAlmostEqual(v['side_energy_fraction'],1);self.assertAlmostEqual(v['mean_stereo_correlation'],-1)
    def test_level(self):
        a=analyze(self.low,self.r);b=analyze(self.low*.5,self.r)
        self.assertAlmostEqual(a['compressor_seed_threshold_db']-b['compressor_seed_threshold_db'],6.0206,places=3)
    def test_overlap(self):
        a=analyze(self.low,self.r,instrumental=self.low,aligned=True);b=analyze(self.low,self.r,instrumental=self.high,aligned=True)
        self.assertEqual(a['highest_overlap_band_hz'],(250,800));self.assertLess(a['delay_wet_seed'],b['delay_wet_seed'])
    def test_confirmation(self):
        with self.assertRaises(ValueError):analyze(self.low,self.r,instrumental=self.low)
    def test_nonfinite(self):
        self.low[0,0]=np.nan
        with self.assertRaises(ValueError):analyze(self.low,self.r)
    def test_silence(self):
        with self.assertRaises(ValueError):analyze(self.low*0,self.r)
    def test_reference(self):
        a=analyze(self.low,self.r,reference=self.high);self.assertGreater(a['reference_band_delta_db'][4],50)
if __name__=='__main__':unittest.main()
