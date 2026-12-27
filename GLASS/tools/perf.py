"""Aggregate independent medians, keeping incompatible or invalid runs visible."""
import argparse, csv, json, statistics, math, re
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument('paths',nargs='+',type=Path)
p.add_argument('--out',type=Path,default=Path('results/perf/summary.json'))
opt=p.parse_args()
def med(values):
    return round(statistics.median(values),3) if values else None
def val(s):
    if s:return float(s.replace(',','.'))
def record(data,field):
    unit=1 if field.endswith('Pct') else 1048576
    a=[val(x[field])/unit for x in data if x.get(field)]
    return med(a)
measures=['ws','privateWS','privateBytes','cpuPct','gpuMaxEnginePct','gpuDedicated','gpuShared']
out={}
for path in opt.paths:
    for source in sorted(path.glob('*-machine.json')):
        meta=json.loads(source.read_text(encoding="utf-8-sig"))
        base=source.stem.removesuffix('-machine')
        group=out[str(path/base)]={'metadata':str(source),'valid':[],'excluded':[],'median':{},'runs':{}}
        version=None
        for js in sorted(path.glob(base+'-*.json')):
            if not re.search(r'-\d+\.json$',js.name):continue
            log=json.loads(js.read_text(encoding='utf-8-sig'))
            problems=log.get('problems',[])
            data=list(csv.DictReader(js.with_suffix('.csv').open(encoding='utf-8-sig')))
            if not log['comparable'] or not data or problems:
                group['excluded'].append((js.name,problems));continue
            config=(log['runtime'],log['dpi'],log['width'],log['height'])
            if version is not None and config!=version:
                group['excluded'].append((js.name,['different machine settings']));continue
            version=config
            group['valid'].append(js.name)
            group['runs'][js.stem]={k:record(data,k) for k in measures}
        group['config']=version
        group['settle_s']=meta['settleSeconds']
        group['observe_s']=meta['sampleSeconds']
        group['full']=len(group['valid'])>=5 and min(group['settle_s'],group['observe_s'])>=60
        for key in measures:
            vals=[r[key] for r in group['runs'].values() if r[key] is not None]
            group['median'][key]=med(vals)
        print(path.name,base,len(group['valid']),'valid',' '.join(str(group['median'][k]) for k in measures))
opt.out.write_text(json.dumps(out,indent=2,ensure_ascii=False)+'\n',encoding='utf-8')
