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
Round 2 (answers.md, ai-perception.md, round-2 sections):
  R-AS3b ticks from the target's last shot to 8 -> 9 (Covenant), from the last one to 9 -> 8   spec: next tick / ~20
  R-AS6  first status of each actor (by squad)                          spec: the squad's, default 3
  R-AS8  status after an unfound noise (4 -> 2 if it was 1, 4 -> 3 if 3)
  R-AS10 ticks from an unseen (4) target's death to dropping it        spec: exactly 150
  R-TK1b noise: hearers' distance, tell delay                          spec: <= ~22 wu, next tick, status 4
  P-S1   sighting events (distance)                                     spec: at once within ~7 wu in front
  G-F1   flee entries after an Elite's death: same squad / other squads  spec: grunt 8/8, grunt_major 3/6; other squads none
  Q8     cover bout length by kind (p10/median/p90)                     spec: marine 91/165/368, grunt 74/140/295; elite 6-88
  Q2     marine cover: status shares, share of ticks firing             spec: 4 50 %, fire 5.3 %
  J-R1/2 Jackal crouch share, fight distance                           spec: 46-65 %, median 7.0-7.7 wu
  R-AC1  plasma bolts that damaged the player / fired, by kind         spec: Jackal ~55 %, Grunt ~31 %, Elite PR 39-72 % (6-9 wu)
"""
import csv, json, statistics, sys, collections

def rows(path):
    with open(path) as f:
        lines = [l for l in f if not l.startswith('#')]
    # (a run still being written: a last row cut short is left out)
    return [r for r in csv.DictReader(lines) if None not in r.values()]

def kind_of(character):
    for k in ('grunt', 'elite', 'marine', 'jackal'):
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
    res.update(round2(actors, events, kind))
    res.update(round3(actors, events, kind))
    return res

def ab(x):
    """a datum index as the events' ids print it (the absolute index: the low 16 bits)"""
    try:
        return str(int(float(x)) & 0xFFFF) if int(float(x)) != -1 else '-1'
    except ValueError:
        return x

def round2(actors, events, kind):
    res = {}
    shots = collections.defaultdict(list)    # unit -> shot ticks
    for e in events:
        if e['kind'] == 'shot':
            shots[ab(e['id'])].append(int(e['tick']))
    def last_shot(unit, t):
        xs = [s for s in shots.get(unit, []) if s < t]
        return max(xs) if xs else None
    up, down = collections.defaultdict(list), collections.defaultdict(list)
    target = {}
    for e in events:
        if e['kind'] != 'status':
            continue
        a, old, new, t = e['id'], int(float(e['a'])), int(float(e['b'])), int(e['tick'])
        k = kind.get(a, kind_of(e['text']))
        if old == 8 and new == 9:
            s = last_shot(ab(e['other']), t)
            up[k].append(t - s if s is not None else -1)
        if old == 9 and new == 8:
            s = last_shot(ab(e['other']), t)
            down[k].append(t - s if s is not None else -1)
    for k in sorted(set(up) | set(down)):
        res['R-AS3b 8->9 ticks after target shot ' + k] = summary(up[k])
        res['R-AS3b 9->8 ticks after target shot ' + k] = summary(down[k])
    first = {}
    for r in actors:
        key = (r['actor'], r.get('unit'))
        if key not in first:
            first[key] = (r['squad'], r['status'])
    res['R-AS6 first status by squad'] = dict(collections.Counter('%s:%s' % v for v in first.values()))
    # deaths (actors.csv: first row with body <= 0, else the last row seen if it stops before the end; damage events for any object)
    deaths = collections.defaultdict(list)   # unit (absolute index: reused) -> death ticks
    for e in events:
        if e['kind'] == 'damage' and float(e['d']) <= 0 and float(e['c']) > 0:
            deaths[ab(e['id'])].append(int(e['tick']))
    unit_of, squad_of, char_of, dead_actor = {}, {}, {}, {}
    last_row = {}
    for r in actors:
        a = r['actor']
        unit_of[a] = ab(r['unit']) if r.get('unit') else None; squad_of[a] = r['squad']; char_of[a] = r['character']
        if float(r['body']) <= 0 and a not in dead_actor:
            dead_actor[a] = int(r['tick'])
        last_row[a] = int(r['tick'])
    end = max(last_row.values()) if last_row else 0
    for a, t in last_row.items():
        if a not in dead_actor and t < end - 2:
            dead_actor[a] = t + 1
    for a, t in dead_actor.items():
        if unit_of.get(a) and not any(abs(x - t) < 3 for x in deaths[unit_of[a]]):
            deaths[unit_of[a]].append(t)
    def died_before(u, t):
        xs = [x for x in deaths.get(u, []) if x <= t]
        return max(xs) if xs else None
    # R-AS8 / R-AS10
    last_target, at4 = {}, {}
    drop, after_noise = [], collections.Counter()
    for e in events:
        if e['kind'] != 'status':
            continue
        a, old, new, t = e['id'], int(float(e['a'])), int(float(e['b'])), int(e['tick'])
        if e['other'] not in ('-1', ''):
            last_target[a] = ab(e['other'])
        if old == 4 and new <= 3:
            d = died_before(last_target.get(a), t)
            if d is not None:
                drop.append(t - d)
            else:
                after_noise['4->%d' % new] += 1
    res['R-AS10 unseen dead target dropped after (ticks)'] = summary(drop)
    res['R-AS8 4 -> base, target alive'] = dict(after_noise)
    hear = [(float(e['b'])) for e in events if e['kind'] == 'hear']
    res['R-TK1b hear distances'] = summary([round(x, 1) for x in hear])
    res['R-TK1b tell delays'] = summary([float(e['a']) for e in events if e['kind'] == 'tell'])
    res['P-S1 sight-at-once distances'] = summary([round(float(e['a']), 2) for e in events if e['kind'] == 'sight'])
    # G-F1 flee after an Elite's death
    flee_at = collections.defaultdict(list)
    for e in events:
        if e['kind'] == 'beh' and '>flee' in e['text']:
            flee_at[e['id']].append(int(e['tick']))
    same, other = collections.Counter(), collections.Counter()
    # (actor slots are reused: an Elite's slot can later hold a Grunt, so who stood where is read from the rows of the
    # tick before the death, not from the last character seen in the slot)
    rows_by_tick = collections.defaultdict(dict)
    for r in actors:
        rows_by_tick[int(r['tick'])][r['actor']] = r
    # (deaths per slot life: a row at body <= 0, or the slot's rows stopping - a gap of more than 2 ticks or the end)
    slot_deaths = []
    seen_last, dead_now = {}, set()
    for tk in sorted(rows_by_tick):
        for a, r in rows_by_tick[tk].items():
            if a in seen_last and tk - seen_last[a] > 2 and a not in dead_now:
                slot_deaths.append((a, seen_last[a] + 1))
            if a in seen_last and tk - seen_last[a] > 2:
                dead_now.discard(a)
            if float(r['body']) <= 0 and a not in dead_now:
                slot_deaths.append((a, tk)); dead_now.add(a)
            seen_last[a] = tk
    for a, tk in seen_last.items():
        if tk < end - 2 and a not in dead_now:
            slot_deaths.append((a, tk + 1))
    for a, t in sorted(set(slot_deaths), key=lambda x: x[1]):
        before = rows_by_tick.get(t - 1, {})
        if a not in before or not before[a]['character'].startswith('elite'):
            continue
        for b, rb in before.items():
            if b == a or not rb['character'].startswith('grunt') or float(rb['body']) <= 0:
                continue
            c = rb['character'].split(' ')[0]
            fled = any(t <= f <= t + 10 for f in flee_at.get(b, []))
            (same if rb['squad'] == before[a]['squad'] else other)['%s %s' % (c, 'fled' if fled else 'stayed')] += 1
    res['G-F1 grunts after an Elite death, same squad'] = dict(same)
    res['G-F1 grunts after an Elite death, other squads'] = dict(other)
    res['G-F flee ticks by kind'] = dict(collections.Counter(kind_of(r['character']) for r in actors if r['beh'] == 'flee' and float(r['body']) > 0))
    # Q8 cover bouts
    since, bouts = {}, collections.defaultdict(list)
    for e in events:
        if e['kind'] != 'beh':
            continue
        k = kind.get(e['id'], kind_of(e['text'].split(' ', 1)[1] if ' ' in e['text'] else ''))
        if '>cover' in e['text']:
            since[e['id']] = int(e['tick'])
        elif e['text'].startswith('cover>') and e['id'] in since:
            bouts[k].append(int(e['tick']) - since.pop(e['id']))
    for k, v in bouts.items():
        res['Q8 cover bouts ' + k] = {'n': len(v), 'p10': pct(v, 10), 'median': med(v), 'p90': pct(v, 90), 'min': min(v), 'max': max(v)}
    # Q2 marines in cover
    fired = collections.Counter((e['id'], int(e['tick'])) for e in events if e['kind'] == 'fire')
    st, n, f = collections.Counter(), 0, 0
    for r in actors:
        if kind_of(r['character']) == 'marine' and r['beh'] == 'cover':
            n += 1; st[r['status']] += 1; f += 1 if fired[(r['actor'], int(r['tick']))] else 0
    if n:
        res['Q2 marine cover: status shares'] = {s: round(100.0 * c / n, 1) for s, c in sorted(st.items())}
        res['Q2 marine cover: ticks firing'] = '%d of %d (%.1f %%)' % (f, n, 100.0 * f / n)
    # Jackals
    jr = [r for r in actors if kind_of(r['character']) == 'jackal' and float(r['body']) > 0]
    if jr:
        res['J-R1 jackal crouch share'] = '%.1f %% of %d' % (100.0 * sum(1 for r in jr if r.get('crouch') == '1') / len(jr), len(jr))
        res['J-R2 jackal fight distance'] = summary([round(float(r['distance']), 1) for r in jr if r['beh'] == 'fight' and float(r['distance']) > 0])
    # accuracy against the player: rounds fired at him / rounds that damaged him, by kind and weapon
    player_units = set()
    for e in events:
        if e['kind'] == 'damage' and ('masterchief' in e['text'].split('|')[1] or 'spartan' in e['text'].split('|')[1]):
            player_units.add(ab(e['id']))
    kind_by_unit = {unit_of[a]: kind.get(a) for a in unit_of}
    tgt = {}
    for r in actors:
        tgt[(r['actor'], int(r['tick']))] = (ab(r['target']), float(r['distance']))
    shotsk, hitsk, dist = collections.Counter(), collections.Counter(), collections.defaultdict(list)
    for e in events:
        if e['kind'] == 'fire' and e['text'].startswith('plasma'):
            t, d = tgt.get((e['id'], int(e['tick'])), (None, -1))
            if t in player_units:
                k = (kind.get(e['id']), e['text'])
                shotsk[k] += 1; dist[k].append(d)
        if e['kind'] == 'damage' and ab(e['id']) in player_units and kind_by_unit.get(ab(e['other'])):
            eff = e['text'].split('|')[0]
            if 'plasma' in eff:
                hitsk[kind_by_unit[ab(e['other'])]] += 1
    acc = {}
    for (k, w), c in shotsk.items():
        acc['%s %s' % (k, w)] = 'fired %d at %.1f wu median' % (c, med(dist[(k, w)]))
    for k, c in hitsk.items():
        tot = sum(v for (kk, w), v in shotsk.items() if kk == k)
        acc['%s hits' % k] = '%d of %d (%.0f %%)' % (c, tot, 100.0 * c / tot if tot else 0)
    res['R-AC1 accuracy vs player'] = acc
    return res

def round3(actors, events, kind):
    """round-3 measures (work/spec/h2 round 3): R-AS3b's own statistic with the angle, R-AS3c spell lengths, G-F2 flee
    spells counted as unbroken ticks, D-19 shield delay and refill per Elite rank, E-R10 cover bouts, G-F2 grenades"""
    import math
    res = {}
    row = {}
    for r in actors:
        row[(r['actor'], int(r['tick']))] = r
    # R-AS3b: every target shot (shot events) x every Covenant actor at 8 with that unit as its target on the shot's tick
    by_bin = collections.defaultdict(lambda: [0, 0])
    per_kind = collections.defaultdict(lambda: [0, 0])
    actors_at = collections.defaultdict(list)
    for r in actors:
        if r['status'] == '8' and float(r['body']) > 0 and kind_of(r['character']) != 'marine':
            actors_at[int(r['tick'])].append(r)
    for e in events:
        if e['kind'] != 'shot' or '|' not in e['text']:
            continue
        t = int(e['tick']); u = ab(e['id'])
        o = (float(e['b']), float(e['c']), float(e['d']))
        f = [float(x) for x in e['text'].split('|')[1].replace(';', ',').split(',')]
        fl = math.sqrt(sum(x * x for x in f)) or 1.0
        for r in actors_at.get(t, []):
            if ab(r['target']) != u:
                continue
            v = (float(r['x']) - o[0], float(r['y']) - o[1], float(r['z']) + 0.35 - o[2])
            vl = math.sqrt(sum(x * x for x in v)) or 1.0
            ang = math.degrees(math.acos(max(-1.0, min(1.0, sum(a * b for a, b in zip(v, f)) / (vl * fl)))))
            # (spec 6.1: "at 9 within 2 ticks")
            ok = 1 if any(row.get((r['actor'], t + d)) is not None and row[(r['actor'], t + d)]['status'] == '9' for d in (1, 2)) else 0
            b = '00-40' if ang <= 40 else '40-58' if ang <= 58 else '58-60' if ang <= 60 else '60-75' if ang <= 75 else '75+'
            by_bin[b][0] += ok; by_bin[b][1] += 1
            if ang <= 60:
                k = kind_of(r['character']); per_kind[k][0] += ok; per_kind[k][1] += 1
    res['R-AS3b shot at t -> 9 by t+2, by angle (spec 0-57.7: 55/56 + 236/241, >=59.8: 0/34)'] = {k: '%d/%d' % tuple(v) for k, v in sorted(by_bin.items())}
    res['R-AS3b within 60 deg, by kind'] = {k: '%d/%d' % tuple(v) for k, v in sorted(per_kind.items())}
    # allies (marines): any enemy shot within 22 wu at t -> 9 by t+2 (spec: 64 of 75 within 0-2 ticks)
    allies = [0, 0]
    marine_at8 = collections.defaultdict(list)
    for r in actors:
        if r['status'] == '8' and float(r['body']) > 0 and kind_of(r['character']) == 'marine':
            marine_at8[int(r['tick'])].append(r)
    seen = set()
    for e in events:
        if e['kind'] != 'shot' or e['text'].startswith('marine') or e['text'].startswith('player'):
            continue
        t = int(e['tick']); o = (float(e['b']), float(e['c']), float(e['d']))
        for r in marine_at8.get(t, []):
            if (r['actor'], t) in seen:
                continue
            if sum((float(r[a]) - b) ** 2 for a, b in zip(('x', 'y', 'z'), o)) > 22.0 ** 2:
                continue
            seen.add((r['actor'], t))
            allies[1] += 1
            allies[0] += 1 if any(row.get((r['actor'], t + d)) is not None and row[(r['actor'], t + d)]['status'] == '9' for d in (1, 2)) else 0
    res['R-AS3b allies: enemy shot within 22 wu -> 9 by t+2 (spec 64/75)'] = '%d/%d' % tuple(allies)
    # R-AS3c spells
    start, spells = {}, collections.defaultdict(list)
    for e in events:
        if e['kind'] != 'status':
            continue
        a, old, new, t = e['id'], int(float(e['a'])), int(float(e['b'])), int(e['tick'])
        if new == 9:
            start[a] = t
        elif old == 9 and a in start:
            spells[(kind.get(a, kind_of(e['text'])), new)].append(t - start.pop(a))
    for (k, new), v in sorted(spells.items()):
        res['R-AS3c 9 spells %s ending 9->%d (spec 29)' % (k, new)] = {'n': len(v), 'exactly 29': sum(1 for x in v if x == 29), 'median': med(v), 'min': min(v), 'max': max(v)}
    # G-F2: flee spells as unbroken ticks (actors.csv rows), and flee -> other -> flee gaps of <= 10 ticks
    runs_, gaps = collections.defaultdict(list), []
    cur = {}
    lastflee = {}
    for r in actors:
        if kind_of(r['character']) != 'grunt':
            continue
        a, t = r['actor'], int(r['tick'])
        if r['beh'] == 'flee' and float(r['body']) > 0:
            if a in cur and cur[a][1] == t - 1:
                cur[a][1] = t
            else:
                if a in cur:
                    runs_[a].append(cur[a][1] - cur[a][0] + 1)
                if a in lastflee and 1 < t - lastflee[a] <= 11:
                    gaps.append(t - lastflee[a] - 1)
                cur[a] = [t, t]
            lastflee[a] = t
    for a, c in cur.items():
        runs_[a].append(c[1] - c[0] + 1)
    allruns = sorted(x for v in runs_.values() for x in v)
    res['G-F2 grunt flee spells, unbroken ticks (spec leader 184-596, peer 207/326)'] = allruns
    res['G-F2 flee -> other -> flee gaps <= 10 ticks (spec none)'] = gaps
    res['G-F2 grenade events'] = sum(1 for e in events if e['kind'] == 'grenade')
    # D-19 shield: per Elite/Jackal: ticks from its last damage to the first rise, and the rise per tick
    dmgt = collections.defaultdict(list)
    for e in events:
        if e['kind'] == 'damage':
            dmgt[ab(e['id'])].append(int(e['tick']))
    prev = {}
    delays, rises = collections.defaultdict(list), collections.defaultdict(collections.Counter)
    for r in actors:
        ch = r['character'].split(' ')[0]
        if not (ch.startswith('elite') or ch.startswith('jackal')) or float(r['body']) <= 0:
            continue
        a, t, s = r['actor'], int(r['tick']), float(r['shield'])
        u = ab(r['unit']) if r.get('unit') else None
        if a in prev:
            pt, ps = prev[a]
            if pt == t - 1 and s > ps + 1e-6 and ps < 1.0:
                rises[ch][round(s - ps, 5)] += 1
                last = max([x for x in dmgt.get(u, []) if x < t] or [None]) if dmgt.get(u) else None
                if last is not None and (a, 'rise', last) not in prev:
                    delays[ch].append(t - last)
                    prev[(a, 'rise', last)] = True
        prev[a] = (t, s)
    res['D-19 first shield rise after the last damage (ticks; spec elite 451, elite_major 301, ultra 151, jackal 361)'] = {k: summary(v) for k, v in delays.items()}
    res['D-19 shield rise per tick (spec elite 1/180=0.00556, major 1/120=0.00833, ultra/jackal 1/60)'] = {k: v.most_common(2) for k, v in rises.items()}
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
