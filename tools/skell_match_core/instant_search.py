"""Offline, evidence-gated native-chain selection. Never called from audio thread."""
from dataclasses import dataclass
import math
from .instant_style import errors, distance, GROUPS, Profile

@dataclass(frozen=True)
class Measurement:
    recording: str
    profile: Profile
    nominal_dbtp: float
    stress_dbtp: float

@dataclass(frozen=True)
class Trial:
    name: str
    measurements: tuple


def required_trim(nominal_dbtp, stress_dbtp, ceiling=-1.2):
    """Propose output trim, not a safety certificate: rerender after applying."""
    if not all(math.isfinite(v) for v in (nominal_dbtp, stress_dbtp, ceiling)) or ceiling > -1:
        raise ValueError('Invalid peak or ceiling')
    return min(0., ceiling-max(nominal_dbtp, stress_dbtp))


def _index(rows):
    result={}
    for row in rows:
        if not row.recording or row.recording in result:
            raise ValueError('Recording IDs must be nonempty and unique')
        if not all(math.isfinite(v) for v in (row.nominal_dbtp,row.stress_dbtp)):
            raise ValueError('Nonfinite peak')
        result[row.recording]=row
    if not result:
        raise ValueError('No measurements')
    return result


def choose(baseline, trials, targets, *, component_tol=.15, level_tol=.25,
           min_gain=.01, level_weight=.12):
    """Select only feasible trials on selection recordings, not holdout data.

    targets maps each recording to an independent reference profile; the same
    reference may be used for different dry takes. Caller provides actual
    full-render true peaks and +6 dB input stress measurements. No safe
    candidate is represented by None, never by silently accepting baseline.
    """
    values=(component_tol,level_tol,min_gain,level_weight)
    if any(not math.isfinite(v) or v<0 for v in values):
        raise ValueError('Invalid tolerances')
    base=_index(baseline.measurements)
    if set(base)!=set(targets):
        raise ValueError('Target/recording coverage mismatch')
    def cost(row,target):
        return distance(row.profile,target)+level_weight*errors(row.profile,target)['rms_dbfs']
    base_cost=sum(cost(v,targets[k]) for k,v in base.items())/len(base)
    receipts=[]; names=set()
    for trial in trials:
        if not trial.name or trial.name in names:
            raise ValueError('Duplicate/empty trial name')
        names.add(trial.name)
        rows=_index(trial.measurements)
        if set(rows)!=set(base):
            raise ValueError('Trial coverage mismatch')
        reasons=[]; scores=[]
        for key, row in rows.items():
            a,b=errors(base[key].profile,targets[key]),errors(row.profile,targets[key])
            scores.append(cost(row,targets[key]))
            if max(row.nominal_dbtp,row.stress_dbtp)>-1.:
                reasons.append((key,'peak'))
            for group in GROUPS:
                if b[group]>a[group]+component_tol:
                    reasons.append((key,group))
            if b['rms_dbfs']>a['rms_dbfs']+level_tol:
                reasons.append((key,'rms_dbfs'))
        score=sum(scores)/len(scores)
        if score>=base_cost-min_gain:
            reasons.append(('mean','objective'))
        receipts.append(dict(name=trial.name,cost=score,eligible=not reasons,reasons=reasons))
    good=[r for r in receipts if r['eligible']]
    return dict(selected=min(good,key=lambda r:(r['cost'],r['name']))['name'] if good else None,
                baseline_cost=base_cost, trials=receipts)
