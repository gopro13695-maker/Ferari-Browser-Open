"""Summarize controlled host-side timing. DWM scan-out is a separate gate."""
import csv, json, statistics, math, sys
from pathlib import Path
src=Path(sys.argv[1])
rows=list(csv.DictReader(src.open()))
def stats(values):
    seq=sorted(values)
    return dict(n=len(seq),min=round(seq[0],3),median=round(statistics.median(seq),3),
                p95=round(seq[math.ceil(.95*len(seq))-1],3),max=round(seq[-1],3))

summary={}
for mode,label in enumerate(('Glass','Tint','Opaque')):
    read=[x for x in rows if int(x['mode'])==mode]
    assert len(read)==30*108
    by=lambda key:[float(x[key]) for x in read]
    ms=by('interval_ms')
    skip=sum(max(0,round(v/(1000/60))-1) for v in ms)
    missed=100*skip/(len(ms)+skip)
    at_end=[float(x['private_bytes'])/1048576 for x in read if x['frame']=='107']
    report=dict(interval_ms=stats(ms),host_render_ms=stats(by('render_ms')),fixture_ms=stats(by('driver_ms')),
        missed_slots_percent=round(missed,3),host_private_mib=stats(at_end),
        host_private_change_mib=round(statistics.median(at_end[-5:])-statistics.median(at_end[:5]),2))
    report['segment_host_ms']={s:stats(float(row['render_ms']) for row in read if row['segment']==s)
         for s in ('scroll','address','menu','drag','dismiss')}
    report['within_host_budget']=report['interval_ms']['p95']<=18.5 and missed<=3
    summary[label]=report
    print(label,report['interval_ms'],'missed slots',report['missed_slots_percent'],'host p95',report['host_render_ms']['p95'])
g,o=summary['Glass'],summary['Opaque']
summary['glass_vs_opaque']={'p95_delta_ms':round(g['interval_ms']['p95']-o['interval_ms']['p95'],3),
                           'miss_delta_pp':round(g['missed_slots_percent']-o['missed_slots_percent'],3)}
summary['scan_out']='BLOCKED - offscreen run, no per-window presentation timestamps'
src.with_suffix('.json').write_text(json.dumps(summary,indent=2)+'\n')
