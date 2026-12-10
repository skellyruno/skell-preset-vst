import copy
import json
from pathlib import Path
import unittest
from intelligence_optimize import CORE_COMMIT, SOURCE_BLOBS, load_candidates, select_training, training_score

class OptimizeTests(unittest.TestCase):
    def test_training_only(self):
        a={'id':'a','training_score':1.,'diagnostic':{'training_estimated_peak_db':-2.,'holdout_after':{'level_error_db':99}}}
        b={'id':'b','training_score':2.,'diagnostic':{'training_estimated_peak_db':-2.,'holdout_after':{'level_error_db':0}}}
        self.assertEqual(select_training([b,a])['id'],'a')
    def test_all_invalid(self):
        self.assertIsNone(select_training([{'id':'a','training_score':None}]))
    def test_score(self):
        self.assertAlmostEqual(training_score(dict(level_error_db=6,band_mae_db=3,crest_error_db=3,side_ratio_error=.5)),3.)
    def test_preview_and_drift(self):
        seed=json.loads((Path(__file__).parent/'../tests/fixtures/intelligence_seed.json').read_text())
        data=dict(schema='skell.intelligence.preview',version=1,coreCommit=CORE_COMMIT,sourceBlobs=SOURCE_BLOBS.copy(),ready=False,parameterCandidates=[seed])
        self.assertEqual(len(load_candidates(data)),1)
        changed=copy.deepcopy(data);changed['sourceBlobs']['Source/PluginProcessor.cpp']='wrong'
        with self.assertRaises(ValueError):load_candidates(changed)
    def test_duplicate_and_path(self):
        seed=json.loads((Path(__file__).parent/'../tests/fixtures/intelligence_seed.json').read_text())
        data=dict(schema='skell.intelligence.preview',version=1,coreCommit=CORE_COMMIT,sourceBlobs=SOURCE_BLOBS.copy(),ready=False,parameterCandidates=[seed,seed])
        with self.assertRaises(ValueError):load_candidates(data)
        data['parameterCandidates']=[dict(seed,id='../../evil')]
        with self.assertRaises(ValueError):load_candidates(data)
if __name__=='__main__':unittest.main()
