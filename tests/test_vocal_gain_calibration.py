import sys
from pathlib import Path
import unittest
import numpy as np
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from vocal_gain_calibration import measure, recommend, same_take_diagnostic

class CalibrationTest(unittest.TestCase):
    def test_limits(self):
        self.assertEqual(recommend(-18.,-15.,-1.)['status'],'headroom_limited')
        self.assertAlmostEqual(recommend(-18.,-15.,-1.)['trim_db'],-.2)
        self.assertIsNone(recommend(-10.,-18.,8.,-3.)['trim_db'])
        self.assertEqual(recommend(-30.,-18.,-20.)['trim_db'],6.)
        self.assertEqual(recommend(-20.,-18.,-8.)['trim_db'],2.)
    def test_silence_and_nonfinite(self):
        for x in [np.zeros(48000),np.full(48000,np.nan),np.zeros(10)]:
            with self.assertRaises(ValueError): measure(x,48000)
    def test_gain_and_alignment(self):
        sr=48000;t=np.arange(sr*2)/sr
        x=.1*(.2+.8*np.sin(2*np.pi*1.2*t)**2)*np.sin(2*np.pi*317*t)
        a,b=measure(x,sr),measure(x*2,sr)
        self.assertAlmostEqual(b['lufs']-a['lufs'],20*np.log10(2),places=4)
        self.assertAlmostEqual(b['active_dbfs']-a['active_dbfs'],20*np.log10(2),places=4)
        self.assertTrue(same_take_diagnostic(x,x*2,sr)['plausible'])
        self.assertFalse(same_take_diagnostic(x,np.roll(x,4800),sr)['plausible'])

if __name__=='__main__': unittest.main()
