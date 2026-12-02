"""Run bounded experimental native renders, rank training evidence, validate one winner."""
from __future__ import annotations
import argparse
from copy import deepcopy
import hashlib
import json
from pathlib import Path
import re
import subprocess

from intelligence_export import export, validate
from intelligence_measure import read_audio, db, peak
from intelligence_training import fit_training, inspect_holdout, metrics, segment_alignment

CORE_COMMIT = '24c93a408b3b7ff598fdcb2370fae8fef5d8867a'
SOURCE_BLOBS = {
    'Source/PluginProcessor.cpp': '128825d92c0f2ccd9887321aff60dce81a151f86',
    'Source/PluginProcessor.h': 'e732e6a84292f53c7251de4f9241cca516915762',
    'Source/chain/EffectRegistry.h': 'af317e7bf7138630e413468ed08e1c6a4f651304',
    'Source/chain/PresetPackage.cpp': '76bb6690d78bcd91e27ae14441c61ef7cdd9ccc0',
    'Source/chain/PresetPackage.h': '89bf7b0e3df1ab945da5e6f8b868654564faad97',
}


def sha256(path):
    with Path(path).open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def training_score(metrics):
    return (metrics['level_error_db']/6 + metrics['band_mae_db']/6
            + metrics['crest_error_db']/6 + 2*metrics['side_ratio_error'])


def select_training(records):
    eligible = [r for r in records if r.get('training_score') is not None]
    return min(eligible, key=lambda r: (r['training_score'], r['id'])) if eligible else None


def load_candidates(preview):
    if (not isinstance(preview, dict) or preview.get('schema') != 'skell.intelligence.preview'
            or preview.get('version') != 1 or preview.get('coreCommit') != CORE_COMMIT
            or preview.get('sourceBlobs') != SOURCE_BLOBS or preview.get('ready') is not False):
        raise ValueError('Preview does not match audited parameter source')
    seeds = preview.get('parameterCandidates')
    if not isinstance(seeds, list) or not 1 <= len(seeds) <= 24:
        raise ValueError('Invalid seed count')
    seen = set()
    for s in seeds:
        sid = s.get('id') if isinstance(s, dict) else None
        if not isinstance(sid, str) or not re.fullmatch(r'candidate-[1-8]-seed-[1-3]', sid) or sid in seen:
            raise ValueError('Invalid or duplicate candidate identity')
        seen.add(sid)
        validate(s)
    return seeds


def render(executable, preset, dry, target, timeout):
    with target.with_suffix('.log').open('xb') as log:
        subprocess.run([str(executable), '--intelligence-package', str(preset), str(dry), str(target)],
                       stdout=log, stderr=subprocess.STDOUT, timeout=timeout, check=True)
    if not target.is_file():
        raise ValueError('Renderer returned no WAV')
    return read_audio(target)


def run(preview, executable, dry, reference, directory, expected_sha, *, confirmed_pair=False, limit=12, timeout=180):
    if not confirmed_pair:
        raise ValueError('Explicit same-take and stage confirmation required')
    if type(limit) is not int or not 1 <= limit <= 24 or not 1 <= timeout <= 600:
        raise ValueError('Invalid render budget')
    seeds = load_candidates(preview)[:limit]
    executable, dry, reference, directory = map(lambda p: Path(p).resolve(), (executable, dry, reference, directory))
    if not re.fullmatch(r'[a-f0-9]{64}', expected_sha) or sha256(executable) != expected_sha:
        raise ValueError('Renderer digest mismatch')
    ref, rate = read_audio(reference)
    source, source_rate = read_audio(dry)
    if source_rate != rate or source.shape != ref.shape:
        raise ValueError('Dry/reference geometry differs')
    del source
    provenance = {'renderer_sha256': expected_sha, 'dry_sha256': sha256(dry),
                  'reference_sha256': sha256(reference), 'rate': rate, 'frames': len(ref)}
    directory.mkdir(parents=True, exist_ok=False)
    records = []
    for seed in seeds:
        sid = seed['id']; preset = directory / (sid+'.skellpreset'); wav = directory / (sid+'.wav')
        record = {'id':sid, 'training_score':None}
        try:
            export(seed,preset)
            candidate, sr = render(executable,preset,dry,wav,timeout)
            if sr != rate: raise ValueError('Render sample rate mismatch')
            result = fit_training(ref,candidate,rate,seed['document']['globals']['outputDb'],confirmed_pair=True)
            # Holdout is not evaluated for any candidate until selection.
            record.update({'training_score':training_score(result['train']), 'diagnostic':result,
                           'wav_sha256':sha256(wav), 'preset_sha256':sha256(preset)})
        except (ValueError, OSError, subprocess.SubprocessError, RuntimeError) as exc:
            record['error'] = str(exc)[:400]
        records.append(record)
    chosen = select_training(records)
    final = None
    if chosen:
        seed = deepcopy(next(s for s in seeds if s['id']==chosen['id']))
        globals_ = seed['document']['globals']
        requested = chosen['diagnostic']['gain_db']
        original = globals_['outputDb']
        globals_['outputDb'] = min(0.,max(-24.,original+requested))
        seed['document']['name'] += ' Calibrated'
        preset = directory/'calibrated-experiment.skellpreset'; wav=directory/'calibrated-experiment.wav'
        try:
            # One winner only; a failed holdout never triggers a second selection.
            raw_path=directory/(chosen['id']+'.wav')
            if sha256(raw_path)!=chosen['wav_sha256']:raise ValueError('Selected render changed')
            raw,raw_rate=read_audio(raw_path)
            if raw_rate!=rate:raise ValueError('Selected render rate mismatch')
            baseline=inspect_holdout(ref,raw,rate,confirmed_pair=True)['metrics']
            del raw
            export(seed,preset)
            audio,sr=render(executable,preset,dry,wav,timeout)
            if sr!=rate:raise ValueError('Calibrated rate mismatch')
            held=inspect_holdout(ref,audio,rate,confirmed_pair=True)
            actual=held['metrics']
            n=len(ref)//2
            segment_alignment(ref[:n],audio[:n],rate)
            training_actual=metrics(ref[:n],audio[:n],rate)
            raw_peak=db(peak(audio))
            # This is a gain-only adjustment; reject measured regressions and unsafe raw peaks.
            final={'candidate':chosen['id'],'requested_trim_db':requested,
                   'applied_trim_db':globals_['outputDb']-original,'actual_holdout':actual,
                   'previous_holdout':baseline,'raw_estimated_peak_db':raw_peak,'actual_training':training_actual,'holdout_alignment':held['alignment'],
                   'eligible_for_listening':raw_peak<=-1 and training_score(training_actual)<=chosen['training_score']+.02 and actual['level_error_db']<=baseline['level_error_db']+.02
                   and actual['band_mae_db']<=baseline['band_mae_db']+.1
                   and actual['crest_error_db']<=baseline['crest_error_db']+.1
                   and actual['side_ratio_error']<=baseline['side_ratio_error']+.005,
                   'wav_sha256':sha256(wav),'preset_sha256':sha256(preset)}
        except (ValueError, OSError, subprocess.SubprocessError, RuntimeError) as exc:
            final={'candidate':chosen['id'],'eligible_for_listening':False,'error':str(exc)[:400]}
    report={'schema':'skell.intelligence.optimization.v1','provenance':provenance,'records':records,
            'selected_by_training':chosen['id'] if chosen else None,'calibrated':final,'holdout_policy':'single-selected-winner-no-fallback',
            'approval':'experimental-only','production_modified':False,'requires_listening':True}
    with (directory/'report.json').open('x',encoding='utf-8') as f:
        json.dump(report,f,indent=2,allow_nan=False)
    return report


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('preview','renderer','dry','reference','directory'):p.add_argument(key,type=Path)
    p.add_argument('--renderer-sha256',required=True);p.add_argument('--confirmed-pair',action='store_true')
    p.add_argument('--limit',type=int,default=12);p.add_argument('--timeout',type=int,default=180)
    a=p.parse_args()
    if a.preview.stat().st_size>1_000_000:p.error('Preview exceeds size budget')
    report=run(json.loads(a.preview.read_text(encoding='utf-8')),a.renderer,a.dry,a.reference,a.directory,
               a.renderer_sha256,confirmed_pair=a.confirmed_pair,limit=a.limit,timeout=a.timeout)
    print(json.dumps({'selected':report['selected_by_training'],'calibrated':report['calibrated']},indent=2,allow_nan=False))

if __name__=='__main__':main()
