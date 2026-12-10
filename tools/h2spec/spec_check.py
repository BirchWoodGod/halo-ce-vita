#!/usr/bin/env python3
"""spec_check.py RUN_DIR [RUN_DIR...] [--json OUT]

Measures a Halo 2 mode run's AI and damage the way the round-1 behaviour specs (docs/spec/h2/) state their rules, from
the run's HALO_STATE_TRACE_ACTORS (actors.csv) and HALO_STATE_TRACE_EVENTS (events.csv), and prints each measure next to
the spec's value. Plain-language provenance only: the spec files' rule IDs and numbers.

Measures (spec rule -> what is counted here):
  R-AS1  ticks at 7 (visible) before 6 (certain), when 7 -> 6         spec: exactly 10
  R-AS2  ticks at 6 before 4                                            spec: ~15-16
  R-AS3  ticks at 9 before 8 (by kind); 9 never reached without a threat  spec: median grunt 42, marine 29, elite 48
  R-AS4  ticks at 8 before 9 (by kind)                                  spec: median grunt 20, marine 16, elite 24
  R-AS5  first detection: 3 -> 8 or 3 -> 4, never 3 -> 6/7
  R-TK1  wave mates told 0-12 ticks after the first sighting
  E-R1   Elite shield at entry to cover                                 spec: 0 (7 of 7)
  G-R2   Grunt: status when hit / ticks from the hit to cover           spec: 9, 3-18 ticks
  M-R1   Marine: cover vs fight ticks with enemies around               spec: 1692 vs 34
  D-1    plasma vs shields x1.5 (points per bolt on shield / on body)   spec: PP 7.35/4.9, PR 10.5/7.0
  D-2    plasma vs vehicles x0.35                                       spec: PP 1.715, PR 2.45
  D-4    spill-over 1:1 (shield taken + body taken = the round)
  E-V2   Elite shield recharge per tick                                 spec: 1/180 (0.00556)
  W-*    AI bursts per weapon: rounds, in-burst interval, pause         (weapons.md table)
  speeds moving speed median / p90 per kind in fight                    spec: grunt 1.0-1.2/1.76-1.88, elite 2.0-2.1/2.53, marine fixed 2.06
"""
import csv, json, statistics, sys, collections

def rows(path):
    with open(path) as f:
        lines = [l for l in f if not l.startswith('#')]
    # (a run still being written: a last row cut short is left out)
    return [r for r in csv.DictReader(lines) if None not in r.values()]

def kind_of(character):
    for k in ('grunt', 'elite', 'marine'):
        if character.startswith(k):
            return k
    return 'other'

def med(xs):
    return statistics.median(xs) if xs else None

def pct(xs, p):
    if not xs:
        return None
    xs = sorted(xs)
    return xs[min(len(xs) - 1, int(p / 100.0 * len(xs)))]

def bursts(ticks):
    """split one weapon's fire ticks into bursts: a burst ends when the gap exceeds max(2 x usual, usual + 3)
    (weapons.md's rule); usual = the most common gap"""
    if len(ticks) < 2:
        return [ticks] if ticks else [], [], []
    gaps = [b - a for a, b in zip(ticks, ticks[1:])]
    small = [g for g in gaps if g <= 15]
    usual = collections.Counter(small).most_common(1)[0][0] if small else min(gaps)
    limit = max(2 * usual, usual + 3)
    out, cur, inb, pauses = [], [ticks[0]], [], []
    for g, t in zip(gaps, ticks[1:]):
        if g > limit:
            out.append(cur); cur = [t]; pauses.append(g)
        else:
            cur.append(t); inb.append(g)
    out.append(cur)
    return out, inb, pauses

def analyse(run):
    actors = rows(run + '/actors.csv')
    events = rows(run + '/events.csv')
    res = {}
    kind = {}
    for r in actors:
        kind[r['actor']] = kind_of(r['character'])
    # --- status dwell
    last = {}
    dwell = collections.defaultdict(list)
    first = collections.Counter()
    for e in events:
        if e['kind'] != 'status':
            continue
        a, old, new, t = e['id'], int(float(e['a'])), int(float(e['b'])), int(e['tick'])
        k = kind.get(a, kind_of(e['text']))
        if a in last:
            dwell[(old, new, k)].append(t - last[a])
        if old <= 3 and new > 3:
            first[(old, new)] += 1
        last[a] = t
    def d(o, n, k=None):
        xs = []
        for (oo, nn, kk), v in dwell.items():
            if oo == o and nn == n and (k is None or kk == k):
                xs += v
        return xs
    res['R-AS1 7->6 ticks'] = summary(d(7, 6))
    res['R-AS2 6->4 ticks'] = summary(d(6, 4))
    for k in ('grunt', 'elite', 'marine'):
        res['R-AS3 9->8 ticks ' + k] = summary(d(9, 8, k))
        res['R-AS4 8->9 ticks ' + k] = summary(d(8, 9, k))
    res['R-AS5 first detection'] = {'%d->%d' % k: v for k, v in sorted(first.items())}
    tells = [float(e['a']) for e in events if e['kind'] == 'tell']
    res['R-TK1 tell delays'] = summary(tells)
    # R-TK1/R-TK2: per squad and team, each member's first contact (status > 3) after the squad's first
    appear, contact, squad_of = {}, {}, {}
    for r in actors:
        a = r['actor']
        if a not in appear:
            appear[a] = int(r['tick'])
        squad_of[a] = (r['squad'], r['team'])
        if a not in contact and int(r['status']) > 3:
            contact[a] = int(r['tick'])
    firsts = collections.defaultdict(list)
    for a, t in contact.items():
        firsts[squad_of[a]].append(t)
    spread = []
    for k, ts in firsts.items():
        ts.sort()
        spread += [t - ts[0] for t in ts[1:]]
    res['R-TK1 squad mates after the first (ticks)'] = summary(spread)
    res['R-TK2 appear -> first contact (ticks)'] = summary([contact[a] - appear[a] for a in contact if appear[a] > 0])
    # --- behaviour shares (combat ticks: status >= 4)
    share = collections.defaultdict(collections.Counter)
    for r in actors:
        if int(r['status']) >= 4 and float(r['body']) > 0:
            share[kind_of(r['character'])][r['beh']] += 1
    res['behaviour ticks (status>=4)'] = {k: dict(v) for k, v in share.items()}
    # --- cover entries
    hits = collections.defaultdict(list)   # actor -> damage ticks
    unit_of = {}
    for e in events:
        if e['kind'] == 'damage':
            hits[e['id']].append(int(e['tick']))
    cover = collections.defaultdict(list)
    for e in events:
        if e['kind'] == 'beh' and '>cover' in e['text']:
            k = kind_of(e['text'].split(' ', 1)[1] if ' ' in e['text'] else '')
            cover[k].append((int(e['tick']), float(e['c']), float(e['d']), e['text'].split(' ')[0]))
    res['E-R1 elite cover entries (shield at entry)'] = [round(c[1], 3) for c in cover['elite']]
    res['G-R2 grunt cover entries (from)'] = collections.Counter(c[3] for c in cover['grunt'])
    res['M-R1 marine cover entries'] = len(cover['marine'])
    # ai-model.md 3.3 / G-R2: ticks in cover before leaving it, by kind
    since, dwell_cover = {}, collections.defaultdict(list)
    for e in events:
        if e['kind'] != 'beh':
            continue
        k = kind_of(e['text'].split(' ', 1)[1] if ' ' in e['text'] else '')
        if '>cover' in e['text']:
            since[e['id']] = int(e['tick'])
        elif e['text'].startswith('cover>') and e['id'] in since:
            dwell_cover[k].append(int(e['tick']) - since.pop(e['id']))
    for k in ('grunt', 'elite', 'marine'):
        res['3.3 cover dwell ticks ' + k] = summary(dwell_cover[k])
    # M-R1: share of a marine's cover ticks it fires (fire events by actor while its row says cover)
    fired = collections.Counter((e['id'], int(e['tick'])) for e in events if e['kind'] == 'fire')
    cov = [(r['actor'], int(r['tick'])) for r in actors if kind_of(r['character']) == 'marine' and r['beh'] == 'cover']
    res['M-R1 marine cover ticks with a round fired'] = '%d of %d' % (sum(1 for c in cov if fired[c]), len(cov))
    # --- damage per round by effect and victim
    dmg = collections.defaultdict(list)
    for e in events:
        if e['kind'] != 'damage':
            continue
        sb, sa, bb, ba = (float(e[x]) for x in 'abcd')
        eff, victim, ms, mb = e['text'].split('|')
        eff = eff.split('\\')[-1]; victim = victim.split('\\')[-1]
        taken_s, taken_b = sb - sa, bb - ba
        if taken_s > 0 and ba >= bb - 1e-4 and sa > 0:
            dmg[(eff, victim, 'shield')].append(round(taken_s, 3))
        elif sb <= 0 and taken_b > 0 and ba > 0:
            dmg[(eff, victim, 'body')].append(round(taken_b, 3))
        elif taken_s > 0 and taken_b > 0:
            dmg[(eff, victim, 'spill')].append((round(taken_s, 3), round(taken_b, 3)))
    res['D damage per round'] = {'%s -> %s (%s)' % k: (collections.Counter(v).most_common(3), len(v)) for k, v in sorted(dmg.items())}
    # --- elite shield recharge (actors.csv): per-tick increase while rising
    prev = {}
    rech = collections.Counter()
    for r in actors:
        if kind_of(r['character']) != 'elite':
            continue
        a, s = r['actor'], float(r['shield'])
        if a in prev and 0 < s - prev[a] < 0.05 and s < 1.0:
            rech[round(s - prev[a], 5)] += 1
        prev[a] = s
    res['E-V2 elite shield rise per tick'] = rech.most_common(4)
    # --- bursts per weapon
    fire = collections.defaultdict(list)
    for e in events:
        if e['kind'] == 'fire':
            fire[(e['id'], e['text'])].append(int(e['tick']))
    per = collections.defaultdict(lambda: {'rounds': [], 'interval': [], 'pause': [], 'count': 0})
    for (a, w), ts in fire.items():
        bs, inb, pauses = bursts(sorted(ts))
        p = per[w]
        p['rounds'] += [len(b) for b in bs]
        p['interval'] += inb
        p['pause'] += pauses
        p['count'] += len(ts)
    res['W bursts'] = {w: {'rounds/burst': collections.Counter(p['rounds']).most_common(4), 'median rounds': med(p['rounds']),
                           'interval': collections.Counter(p['interval']).most_common(3),
                           'pause median': med(p['pause']), 'pause p10/p90': (pct(p['pause'], 10), pct(p['pause'], 90)),
                           'rounds counted': p['count']} for w, p in per.items()}
    # --- speeds in fight
    sp = collections.defaultdict(list)
    for r in actors:
        if r['beh'] in ('fight', 'search', 'investigate') and float(r['body']) > 0 and float(r['speed']) > 0.3:
            sp[kind_of(r['character'])].append(float(r['speed']))
    res['speeds (moving, fight/search)'] = {k: {'median': round(med(v), 2), 'p90': round(pct(v, 90), 2), 'max': round(max(v), 2), 'n': len(v)}
                                            for k, v in sp.items() if v}
    return res

def summary(xs):
    if not xs:
        return 'none'
    return {'n': len(xs), 'median': med(xs), 'min': min(xs), 'max': max(xs), 'common': collections.Counter(xs).most_common(3)}

if __name__ == '__main__':
    args = sys.argv[1:]
    out = None
    if '--json' in args:
        i = args.index('--json'); out = args[i + 1]; del args[i:i + 2]
    allres = {}
    for run in args:
        r = analyse(run)
        allres[run] = r
        print('==', run)
        for k, v in r.items():
            print('  %-45s %s' % (k, v))
    if out:
        json.dump(allres, open(out, 'w'), indent=1, default=str)
