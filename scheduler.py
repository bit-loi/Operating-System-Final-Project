import argparse, sys, time

EPS, MAX_ROUNDS, FPS = 1e-6, 5000, 20
LIVE = sys.stdout.isatty()
rnd = lambda x: round(x, 6)
fmt = lambda x: f"{x:.2f}".rstrip("0").rstrip(".")
COL = ["36", "35", "32", "33", "34", "31"]
def col(pid, text):
    return f"\033[{COL[(int(pid[1:]) - 1) % 6]}m{text}\033[0m" if LIVE else text

# ---------------------------------------------------------------- input
def parse_list(s, label):
    s = s.strip()
    if s in ("", "-"): return []
    try: v = [float(x) for x in s.replace(" ", "").split(",")]
    except ValueError: sys.exit(f"Error: {label} harus berupa angka.")
    if any(x <= 0 for x in v): sys.exit(f"Error: {label} harus lebih dari 0.")
    return v

def parse_proc(spec, i):
    pid = f"P{i + 1}"
    body = spec.split("=", 1)[1] if "=" in spec else spec
    cpu_s, _, io_s = body.partition("/")
    cpu, io = parse_list(cpu_s, f"{pid} CPU burst"), parse_list(io_s, f"{pid} I/O burst")
    if not cpu: sys.exit(f"Error: {pid} butuh minimal satu CPU burst.")
    if len(io) != len(cpu) - 1:
        sys.exit(f"Error: {pid} punya {len(cpu)} CPU burst, jadi I/O burst harus {len(cpu) - 1} (ditemukan {len(io)}).")
    return pid, cpu, io

# ---------------------------------------------------------------- engine
class Sim:
    def __init__(s, name, procs, dynamic, quantum, utils, speed):
        s.name, s.dynamic, s.q, s.utils, s.speed = name, dynamic, quantum, utils, speed
        s.st = {p: {"cpu": c, "io": i, "i": 0, "rem": c[0], "ct": 0} for p, c, i in procs}
        s.queue, s.wait = list(s.st), []          # wait = [(waktu selesai I/O, pid)]
        s.t, s.rounds, s.segs, s.log = 0.0, [], [], []

    def wake(s):  # I/O selesai -> masuk ujung ready queue (FIFO, urut waktu selesai)
        due = sorted(w for w in s.wait if w[0] <= s.t + EPS)
        s.queue += [p for _, p in due]
        s.wait = [w for w in s.wait if w[0] > s.t + EPS]

    def advance(s, to, run=None, start=0.0, usage=0.0):
        """Majukan jam ke `to`; saat live, jam berjalan nyata sesuai --speed."""
        if LIVE and s.speed > 0:
            step = s.speed / FPS
            while s.t < to - EPS:
                nxt = min(to, s.t + step)
                time.sleep((nxt - s.t) / s.speed)
                s.t = nxt; s.wake(); s.draw(run, start, usage)
        s.t = rnd(to); s.wake()

    def draw(s, run, start, usage):
        if run:
            f = min(1, (s.t - start) / usage); n = int(f * 20)
            cpu = f"{col(run, run)} [{'█' * n}{'░' * (20 - n)}] {fmt(s.t - start)}/{fmt(usage)} ms"
        else: cpu = "idle"
        rq = " → ".join(col(p, p) for p in s.queue) or "(kosong)"
        io = ", ".join(f"{col(p, p)} (balik t={fmt(a)}, sisa {fmt(a - s.t)})" for a, p in sorted(s.wait)) or "-"
        g = "  ".join(col(x['id'], f"{x['id']}[{fmt(x['start'])}-{fmt(x['end'])}]") for x in s.segs[-8:])
        out = ["\033[H\033[J" + f"== {s.name} ==  t = {fmt(s.t)} ms   quantum = {fmt(s.q)} ms", "",
               f"CPU     : {cpu}", f"Ready Q : {rq}", f"I/O     : {io}", f"Gantt   : {g}", "", "Ronde terakhir:"] + s.log[-6:]
        print("\n".join(out), flush=True)

    def run(s):
        while s.queue or s.wait:
            if not s.queue:                         # CPU idle, tunggu I/O
                s.advance(min(a for a, _ in s.wait)); continue
            if len(s.rounds) >= MAX_ROUNDS: sys.exit("Error: terlalu banyak ronde (kemungkinan loop tak berujung).")
            pid = s.queue.pop(0); x = s.st[pid]
            usage, start = rnd(min(s.q, x["rem"])), s.t       # usage = min(quantum, sisa burst)
            s.advance(start + usage, pid, start, usage)
            x["rem"] = rnd(x["rem"] - usage)
            if x["rem"] <= EPS:
                if x["i"] == len(x["cpu"]) - 1: x["ct"], status = s.t, "Completed"
                else:
                    s.wait.append((rnd(s.t + x["io"][x["i"]]), pid))
                    x["i"] += 1; x["rem"] = x["cpu"][x["i"]]; status = "Moved to I/O"
            else: s.queue.append(pid); status = "Preempted"   # setelah wake => I/O lebih dulu
            sisa = x["rem"] if status == "Preempted" else 0
            r = {"round": len(s.rounds) + 1, "id": pid, "q": s.q, "usage": usage, "start": start,
                 "end": s.t, "rem": sisa, "status": status}
            if s.dynamic:                           # quantum baru dipakai eksekusi berikutnya
                u = s.utils[(r["round"] - 1) % len(s.utils)]    # urutan utilisasi diulang (siklus)
                r["util"], r["adj"] = u, ("Increase q" if u < 40 else "Acceptable" if u <= 80 else "Decrease q")
                s.q = rnd(s.q * (1.2 if u < 40 else 1.0 if u <= 80 else 0.8)); r["newq"] = s.q
            s.rounds.append(r); s.segs.append(r)
            s.log.append(f"  R{r['round']} {pid} q={fmt(r['q'])} pakai={fmt(usage)} "
                         + (f"util={fmt(r['util'])}% → q'={fmt(s.q)} " if s.dynamic else "") + status)
            if LIVE and s.speed > 0: s.draw(None, 0, 1)
        return s.result()

    def result(s):
        per = []
        for p, x in s.st.items():
            cpu, io = sum(x["cpu"]), sum(x["io"])
            per.append({"id": p, "ct": x["ct"], "tat": x["ct"], "cpu": cpu, "io": io, "wt": rnd(x["ct"] - cpu - io)})
        n = len(per); a = lambda k: sum(p[k] for p in per) / n
        return {"name": s.name, "dynamic": s.dynamic, "rounds": s.rounds, "per": per,
                "avgWT": a("wt"), "avgTAT": a("tat"), "avgCT": a("ct"),
                "totalCT": max(p["ct"] for p in per), "totalCPU": sum(p["cpu"] for p in per)}

# ---------------------------------------------------------------- laporan
def table(head, rows):
    rows = [[fmt(c) if isinstance(c, float) else str(c) for c in r] for r in rows]
    w = [max(len(h), *(len(r[i]) for r in rows)) for i, h in enumerate(head)]
    line = lambda r: " | ".join(c.ljust(w[i]) for i, c in enumerate(r))
    print(line(head)); print("-+-".join("-" * x for x in w))
    for r in rows: print(line(r))

def report(r):
    print(f"\n=== {r['name']} ===")
    if r["dynamic"]:
        table(["Round", "Proc", "PrevQ", "Usage", "Util%", "Adjustment", "NewQ", "Rem", "Start", "Finish"],
              [[x["round"], x["id"], x["q"], x["usage"], x["util"], x["adj"], x["newq"], x["rem"], x["start"], x["end"]] for x in r["rounds"]])
    else:
        table(["Round", "Proc", "Quantum", "Usage", "Rem", "Start", "Finish", "Status"],
              [[x["round"], x["id"], x["q"], x["usage"], x["rem"], x["start"], x["end"], x["status"]] for x in r["rounds"]])
    print()
    table(["Proc", "CT", "TAT", "CPU", "I/O", "WT"], [[p["id"], p["ct"], p["tat"], p["cpu"], p["io"], p["wt"]] for p in r["per"]])
    print(f"\nAvg WT = {fmt(r['avgWT'])} | Avg TAT = {fmt(r['avgTAT'])} | Avg CT = {fmt(r['avgCT'])} | Total CT = {fmt(r['totalCT'])} | Total CPU = {fmt(r['totalCPU'])}")

def compare(d, t):
    print("\n=== Perbandingan (lebih kecil = lebih baik) ===")
    rows = []
    for label, k in [("Avg waiting time", "avgWT"), ("Avg turnaround time", "avgTAT"),
                     ("Total completion time", "totalCT"), ("Total CPU time", "totalCPU")]:
        a, b = round(d[k], 2), round(t[k], 2)
        rows.append([label, a, b, "Seri" if a == b else "Dynamic RR" if a < b else "Traditional RR"])
    table(["Metrik", "Dynamic RR", "Traditional RR", "Lebih baik"], rows)

# ---------------------------------------------------------------- main
def main():
    ap = argparse.ArgumentParser(description="Simulator Dynamic RR vs Traditional RR (real-time)")
    ap.add_argument("--quantum", type=float, default=100)
    ap.add_argument("--utils", default="30,60,90,30,60,90,30", help="utilisasi CPU per ronde (%%); urutan diulang (siklus) jika ronde lebih banyak")
    ap.add_argument("--proc", action="append", help="mis. P2=40,30/80 (CPU burst / I/O burst)")
    ap.add_argument("--speed", type=float, default=100, help="ms simulasi per detik nyata (0 = tanpa animasi)")
    a = ap.parse_args()
    if a.quantum <= 0: sys.exit("Error: quantum harus lebih dari 0.")
    utils = parse_list(a.utils, "utilisasi")
    if not utils or any(u > 100 for u in utils): sys.exit("Error: utilisasi harus 1-100.")
    specs = a.proc or ["P1=200", "P2=40,30/80", "P3=100,50/50"]
    procs = [parse_proc(sp, i) for i, sp in enumerate(specs)]
    try:
        d = Sim("Dynamic RR", procs, True, a.quantum, utils, a.speed).run()
        t = Sim("Traditional RR", procs, False, a.quantum, utils, a.speed).run()
    except KeyboardInterrupt: sys.exit("\nDihentikan.")
    if LIVE and a.speed > 0: print("\033[H\033[J", end="")
    report(d); report(t); compare(d, t)

if __name__ == "__main__":
    main()
