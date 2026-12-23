#!/usr/bin/env python3
"""ai_trace_metrics.py ACTORS.csv PLAYER.csv [--from T] [--to T] [--engage T]: AI behaviour numbers from an actors table
(ours: HALO_STATE_TRACE_ACTORS, Xenia: xtrace.py), per side and character:
  reaction  s from the engagement start (--engage, else the player's first shot, else the first enemy shot) to each
            enemy's first round; rounds and rounds/s while engaged; bursts (rounds a gap <= 0.3 s apart): count, mean
            length, mean duration; grenades; nearest approach to the player; deaths; hits on the player (shield/body
            drops) and hits per enemy round; humans: median distance to the player, rounds fired.
Rounds: Xenia's 'fire' column (the weapon's shots counter); ours: drops of 'mag' + rises of 'heat' between rows
(one per row at most for heat: an estimate). One stretch of the game is read: --segment N (an emulator trace's
'# segment=' lines, a revert each) and --run N (this build's: a revert repeats tick numbers; -1 the last)."""
import sys, csv, math, statistics as st
import argparse
ap = argparse.ArgumentParser(); ap.add_argument('actors'); ap.add_argument('player')
ap.add_argument('--from', dest='from_', type=float, default=-1e9); ap.add_argument('--to', type=float, default=1e9); ap.add_argument('--engage', type=float); ap.add_argument('--segment', type=int, default=0); ap.add_argument('--run', type=int, default=0)
o = ap.parse_args(); A, P = o.actors, o.player
opt = {'from': o.from_, 'to': o.to}
if o.engage is not None: opt['engage'] = o.engage


def rows(path, segment=0):
    out = []; seg = 0
    for l in open(path):
        if l.startswith('# segment'): seg += 1; continue
        if l.startswith('#'): continue
        out.append((seg, l))
    hdr = out[0][1].strip().split(',')
    return [dict(zip(hdr, l.strip().split(','))) for s, l in out[1:] if s == segment and not l.startswith('tick') and len(l.strip().split(',')) == len(hdr)]


def ticks_dedupe(R):
    # (ours: a revert repeats tick numbers with no segment line: split where the tick goes back, keep run --run)
    runs = [[]]; last = -1
    for r in R:
        t = int(r['tick'])
        if t < last - 1: runs.append([]); last = -1
        runs[-1].append(r); last = max(last, t)
    return runs[o.run] if -len(runs) <= o.run < len(runs) else []


AR = ticks_dedupe(rows(A, o.segment)); PR = ticks_dedupe(rows(P, o.segment))
lo = opt.get('from', -1e9); hi = opt.get('to', 1e9)
AR = [r for r in AR if lo <= int(r['tick']) <= hi]; PR = [r for r in PR if lo <= int(r['tick']) <= hi]
xenia = 'shots' in PR[0] if PR else False
player = {int(r['tick']): r for r in PR if r.get('player') in ('0',)}
# player shots / hits
pshot = []; hits = []; prev = None; prevmag = None
for t in sorted(player):
    r = player[t]
    if xenia:
        if r.get('shots') and int(r['shots']) > 0: pshot.append(t)
    else:
        m = int(r['mag']) if r.get('mag') not in (None, '', '-1') else None
        if prevmag is not None and m is not None and m < prevmag: pshot.append(t)
        prevmag = m
    b, s = float(r['body'] or 0), float(r['shield'] or 0)
    if prev and (s < prev[1] - 0.004 or (b < prev[0] - 0.004 and s <= 0.001)): hits.append((t, (prev[0] - b) + (prev[1] - s)))
    prev = (b, s)
# per actor rounds
side = lambda r: r['team'] if r['team'] in ('human', 'covenant') else ('human' if r['team'] in ('1', '2') else 'covenant')
act = {}
for r in AR:
    k = r['actor']; a = act.setdefault(k, dict(char=r['char'], side=side(r), shots=[], gren=0, d=[], dead=None, last=None, seen=0))
    t = int(r['tick']); a['seen'] = t
    if xenia:
        n = int(r['fire']) if r['fire'] not in ('', None) else 0
        if 0 < n < 40: a['shots'] += [t] * n
        a['gren'] += int(r['gthrow'] or 0)
    else:
        mag = int(r['mag']) if r['mag'] not in ('', None) else -1; heat = float(r['heat'] or 0)
        if a['last']:
            lm, lh, lg = a['last']
            if 0 <= mag < lm and lm - mag < 10: a['shots'] += [t] * (lm - mag)
            elif heat > lh + 1e-4: a['shots'].append(t)
            if r['gthrow'] not in ('', '0') and lg in ('', '0'): a['gren'] += 1
        a['last'] = (mag, heat, r['gthrow'])
    if r['dead'] == '1' and a['dead'] is None: a['dead'] = t
    pr = player.get(t) or player.get(t - 1) or player.get(t + 1)
    if pr and r['x']:
        a['d'].append(math.dist((float(r['x']), float(r['y']), float(r['z'])), (float(pr['x']), float(pr['y']), float(pr['z']))))
end_tick = max((int(r['tick']) for r in AR), default=0)
engage = opt.get('engage') or (pshot[0] if pshot else min((a['shots'][0] for a in act.values() if a['side'] == 'covenant' and a['shots']), default=None))
print('engagement start tick', engage, '(player first shot)' if pshot and engage == pshot[0] else '')
print('player: rounds %d, hits taken %d (sum of fractions %.2f), first hit %s' % (len(pshot), len(hits), sum(h for _, h in hits), hits[0][0] if hits else None))
erounds = 0
for sd in ('covenant', 'human'):
    print('== %s' % sd)
    for k, a in sorted(act.items(), key=lambda kv: kv[1]['char']):
        if a['side'] != sd: continue
        sh = [t for t in a['shots'] if engage is None or t >= engage]
        bursts = []; cur = []
        for t in sh:
            if cur and t - cur[-1] > 9: bursts.append(cur); cur = []
            cur.append(t)
        if cur: bursts.append(cur)
        span = (sh[-1] - sh[0]) / 30 if len(sh) > 1 else 0
        if sd == 'covenant': erounds += len(sh)
        print('  %-28s rounds %3d  reaction %5s s  bursts %2d mean %4.1f rds %4.2f s  gren %d  dist min %5s med %5s  dead %s' % (
            a['char'][:28], len(sh), '%.1f' % ((sh[0] - engage) / 30) if sh and engage is not None else '-', len(bursts),
            st.mean(len(b) for b in bursts) if bursts else 0, st.mean((b[-1] - b[0]) / 30 for b in bursts) if bursts else 0,
            a['gren'], '%.1f' % min(a['d']) if a['d'] else '-', '%.1f' % st.median(a['d']) if a['d'] else '-', a['dead'] if a['dead'] else ('gone %d' % a['seen'] if a['seen'] < end_tick - 30 else '-')))
print('enemy rounds after engagement %d, player hits %d -> hits/round %.3f' % (erounds, len(hits), len(hits) / erounds if erounds else 0))
