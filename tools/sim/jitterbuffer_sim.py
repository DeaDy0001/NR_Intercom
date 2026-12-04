#!/usr/bin/env python3
# Aufruf: python tools/sim/jitterbuffer_sim.py   (nur Python, keine Pakete noetig)
# Nachbildung des Jitterbuffers im C5 (Zeitschritt 1 ms). Alte Regel gegen neue Regel.
import random, math
R = 48  # Samples pro ms
def run(mode, burst_ms, pkt_ms=10, secs=60, jb_ms=5, seed=1, drift_ppm=0, wifi_ms=3):
    random.seed(seed)
    n = pkt_ms * R
    T = secs * 1000
    # Ankunftszeiten: Sender erzeugt alle pkt_ms ein Paket, schickt aber stossweise alle burst_ms
    arr = []
    k = 0
    while True:
        t_gen = k * pkt_ms * (1 + drift_ppm * 1e-6)
        if t_gen > T: break
        t = math.ceil(t_gen / burst_ms) * burst_ms + random.uniform(0, wifi_ms) if burst_ms else t_gen + random.uniform(0, wifi_ms)
        arr.append((t, k, k * n))
        k += 1
    arr.sort()
    jb = {}
    have_seq = False; next_seq = 0; playing = False
    jitter = 0.0; prev_tr = None
    st = dict(underrun=0, dropped=0, lost=0, gap_ms=0, late=0)
    L = 0; ai = 0
    extra = 0; win_min = 1 << 30; win_t = 0; under_t = -1e9; drop_t = -1e9; excess_t = 0; budget = 0; last_n = n
    lat = []
    for ms in range(T):
        while ai < len(arr) and arr[ai][0] <= ms:
            t, seq, ts = arr[ai]; ai += 1
            tr = t * R - ts
            if prev_tr is not None:
                d = abs(tr - prev_tr)
                if d < 48000: jitter += (d - jitter) / 16
            prev_tr = tr
            if not have_seq: next_seq = seq; have_seq = True
            if seq < next_seq: st['late'] += 1
            elif seq - next_seq < 32: jb[seq] = n
        if L > 0: L -= R
        else:
            if ms > 2000: st['gap_ms'] += 1
        while L <= 480:
            depth = sum(jb.values()); frames = len(jb)
            if mode == 'alt':
                target = jb_ms * R
            else:
                base = jb_ms * R
                t2 = int(jitter * 3) + last_n
                t2 = max(t2, base) + extra
                t2 = min(t2, min(26 * last_n, 160 * R))
                target = t2
                if extra > 0 and ms - under_t > 10000 and ms - win_t >= 1000: extra = max(0, extra - 96)
            if not playing and have_seq and frames > 0 and depth >= target:
                playing = True; win_min = 1 << 30; win_t = ms; budget = 0
            if not playing: break
            if frames == 0:
                playing = False; st['underrun'] += 1
                if mode != 'alt':
                    under_t = ms; extra = min(extra + 10 * R, 80 * R)
                break
            if mode == 'alt':
                while depth > target + 3 * last_n and frames > 1:
                    if next_seq in jb: depth -= jb.pop(next_seq); frames -= 1; st['dropped'] += 1
                    next_seq += 1
            else:
                win_min = min(win_min, depth)
                if ms - win_t >= 1000:
                    ex = win_min - target
                    budget = ex - last_n // 2 if ex > last_n else 0
                    excess_t = (excess_t or ms) if budget else 0
                    win_min = 1 << 30; win_t = ms
                if budget >= last_n and frames > 1 and ms - drop_t >= 100:
                    if ms - excess_t > 2000:          # (Stille-Pakete gibt es in der Nachbildung nicht)
                        if next_seq in jb: budget -= jb.pop(next_seq); depth -= n; frames -= 1; st['dropped'] += 1
                        next_seq += 1; drop_t = ms
                while depth > target + 160 * R and frames > 1:
                    if next_seq in jb: depth -= jb.pop(next_seq); frames -= 1; st['dropped'] += 1
                    next_seq += 1
            if next_seq in jb: jb.pop(next_seq)
            else: st['lost'] += 1
            next_seq += 1
            L += n
            lat.append((depth + L) / R)
        if mode != 'alt': pass
    st['latenz_ms'] = round(sum(lat[-500:]) / max(1, len(lat[-500:])))
    st['jitter_ms'] = round(jitter / R, 1)
    st['ziel_ms'] = round(target / R) if mode != 'alt' else jb_ms
    return st
for burst in (0, 20, 40, 60):
    for mode in ('alt', 'neu'):
        print(f"Stoss {burst:2d} ms  {mode}:", run(mode, burst))
print("Taktdrift +200 ppm, gleichmaessig:", run('neu', 0, drift_ppm=-200))
print("Taktdrift +200 ppm, Stoss 40   :", run('neu', 40, drift_ppm=-200))
print("Paket 20 ms, Stoss 40          :", run('neu', 40, pkt_ms=20))
