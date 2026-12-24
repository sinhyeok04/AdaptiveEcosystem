"""환경 두뇌를 종마다 고르기 — 그 종만 새 두뇌로 바꿔 끼웠을 때 나아지는 종만 바꾼다 (16 종을 한꺼번에 바꾸지 않음).

    python -X utf8 results/v3/r10/pick_species_env_r10.py --run ckpt/r10/env_flood --env flood --k 1 [--jobs 4]

- 시점 k 는 curve_env_r10.py · valid_env_r10.py 와 같다(학습 종마다 '출발 + k × 1M' 이하 가운데 가장 새 npz).
- 고르기 맵 60000~60031(32 개, 확인 맵 60200~60231 과 다름), 2,000 결정, 확률 뽑기.
  그 환경에서 '모두 평소 두뇌' 1 번 + 학습한 종마다 '그 종만 새 두뇌' 1 번씩 잰다.
- 바꾸는 조건: 그 종 생존율이 평소 두뇌보다 --margin(기본 3) %p 이상 높고, 16 종 점수가 --guard(기본 1) 점 넘게 내려가지 않음.
- 함께 바꾸기: 후보가 둘 이상이면 16 종 점수에 도움 되는 순서로 1 · 2 · … 종 묶음을 고르기 맵에서 같이 재고,
  16 종 점수가 가장 높은 묶음만 바꾼다(포식자 두뇌가 나아져 먹이 종이 줄어드는 것처럼 서로 맞물리는 것을 거름).
- 고른 묶음을 확인 맵에서 (평소 · 그 환경) 두 번 잰다(평소 두뇌 쪽은 valid/start_*.json 을 같이 쓴다).
- 결과 <run>/species/*.json · <run>/valid/sel_k<k>_<환경>_s60200.json · <run>/select_<env>_k<k>.json(요약, brains = 바꾸는 종만).
"""

from __future__ import annotations

import argparse
import hashlib
import json
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE))
from curve_env_r10 import starts  # noqa: E402
from valid_env_r10 import pick_k  # noqa: E402


def surv(d: dict) -> dict:
    return {s: 100 * v["end"] / max(1, v["start"]) for s, v in d["result"].items()}


def total(d: dict) -> dict:
    r = d["result"]
    return {"score": d["score"], "starved": sum(v["starved"] for v in r.values()), "bitten": sum(v["bitten"] for v in r.values()),
            "end": sum(v["end"] for v in r.values()), "start": sum(v["start"] for v in r.values())}


def tag(species) -> str:
    return hashlib.md5(",".join(sorted(species)).encode()).hexdigest()[:6]


def run_all(jobs, n: int):
    todo = [j for j in jobs if not j[0].exists()]
    running = []
    while todo or running:
        while todo and len(running) < n:
            o, c = todo.pop(0)
            running.append(subprocess.Popen(c, cwd=ROOT, stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT))
        time.sleep(5)
        running = [p for p in running if p.poll() is None]


def ev(env: str, seeds, decisions: int, out: Path, brains: dict) -> list:
    return [sys.executable, "-X", "utf8", str(HERE / "eval_env_r10.py"), "--env", env, "--set", "pick", "--seeds", *map(str, seeds),
            "--decisions", str(decisions), "--out", str(out)] + (["--brain", *[f"{s}={p}" for s, p in brains.items()]] if brains else [])


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--run", required=True)
    ap.add_argument("--env", required=True)
    ap.add_argument("--k", required=True)
    ap.add_argument("--pick", default="ckpt/r10/pick21")
    ap.add_argument("--seeds", type=int, nargs=2, default=[60000, 60032], help="고르기 맵")
    ap.add_argument("--valid-seeds", type=int, nargs=2, default=[60200, 60232], help="확인 맵")
    ap.add_argument("--decisions", type=int, default=2000)
    ap.add_argument("--margin", type=float, default=3.0, help="그 종 생존율이 이만큼(%%p) 넘게 올라야 바꿈")
    ap.add_argument("--guard", type=float, default=1.0, help="16 종 점수가 이만큼 넘게 내려가면 안 바꿈")
    ap.add_argument("--jobs", type=int, default=4)
    a = ap.parse_args(argv)
    run = ROOT / a.run
    picks = pick_k(run, starts(ROOT / a.pick), a.k)
    sd = run / "species"
    sd.mkdir(exist_ok=True)
    none_f = sd / f"none_{a.env}_s{a.seeds[0]}.json"
    one_f = {s: sd / f"k{a.k}_{s}_{a.env}_s{a.seeds[0]}.json" for s in picks}
    run_all([(none_f, ev(a.env, a.seeds, a.decisions, none_f, {}))]
            + [(one_f[s], ev(a.env, a.seeds, a.decisions, one_f[s], {s: p})) for s, p in picks.items()], a.jobs)
    base = json.loads(none_f.read_text(encoding="utf-8"))
    b_surv = surv(base)
    per, take = {}, {}
    for s, p in picks.items():
        d = json.loads(one_f[s].read_text(encoding="utf-8"))
        gain = surv(d)[s] - b_surv[s]
        dscore = d["score"] - base["score"]
        ok = gain >= a.margin and dscore >= -a.guard
        per[s] = {"before": round(b_surv[s], 1), "after": round(surv(d)[s], 1), "gain": round(gain, 1), "score_delta": round(dscore, 2), "take": ok,
                  "file": str(one_f[s].relative_to(ROOT)).replace("\\", "/")}
        if ok:
            take[s] = p
        print(f"{s:15s} 그 종 생존 {b_surv[s]:5.1f} → {surv(d)[s]:5.1f} ({gain:+5.1f}) · 16 종 점수 {dscore:+5.2f} → {'후보' if ok else '그대로'}", flush=True)
    combo = []
    if len(take) >= 2:
        order = sorted(take, key=lambda s: (-per[s]["score_delta"], -per[s]["gain"]))
        cf = {i: sd / f"k{a.k}_combo{i}_{tag(order[:i])}_{a.env}_s{a.seeds[0]}.json" for i in range(2, len(order) + 1)}
        run_all([(f, ev(a.env, a.seeds, a.decisions, f, {s: take[s] for s in order[:i]})) for i, f in cf.items()], a.jobs)
        combo = [{"species": order[:1], "score": round(base["score"] + per[order[0]]["score_delta"], 2), "file": per[order[0]]["file"]}]
        for i, f in cf.items():
            combo.append({"species": order[:i], "score": json.loads(f.read_text(encoding="utf-8"))["score"],
                          "file": str(f.relative_to(ROOT)).replace("\\", "/")})
        best = max(combo, key=lambda c: (round(c["score"], 2), -len(c["species"])))
        for c in combo:
            print(f"함께 바꿈 {len(c['species']):2d} 종 ({' '.join(c['species'])}) 16 종 점수 {c['score'] - base['score']:+5.2f}"
                  + (" ← 고름" if c is best else ""), flush=True)
        take = {s: take[s] for s in best["species"]}
    for s in per:
        per[s]["candidate"] = per[s]["take"]
        per[s]["take"] = s in take
    vd = run / "valid"
    vd.mkdir(exist_ok=True)
    table = {}
    vtag = f"sel_k{a.k}_{tag(take)}"
    files = {e: vd / f"{vtag}_{e}_s{a.valid_seeds[0]}.json" for e in ("normal", a.env)} if take else {}
    run_all([(f, ev(e, a.valid_seeds, a.decisions, f, take)) for e, f in files.items()]
            + [(vd / f"start_{e}_s{a.valid_seeds[0]}.json", ev(e, a.valid_seeds, a.decisions, vd / f"start_{e}_s{a.valid_seeds[0]}.json", {}))
               for e in ("normal", a.env)], a.jobs)        # 평소 두뇌는 바꾸는 종이 없어도 잰다
    for e in ("normal", a.env):
        for name, f in (("start", vd / f"start_{e}_s{a.valid_seeds[0]}.json"), ("sel", vd / f"{vtag}_{e}_s{a.valid_seeds[0]}.json")):
            if f.exists():
                t = total(json.loads(f.read_text(encoding="utf-8")))
                table[f"{name}|{e}"] = {"file": str(f.relative_to(ROOT)).replace("\\", "/"), **t}
                print(f"{'평소 두뇌' if name == 'start' else '고른 종만':6s} {e:8s} 점수 {t['score']:5.1f} · 굶음 {t['starved']:4d} · 물림 {t['bitten']:4d} · 산 {t['end']}/{t['start']}")
    summ = {"k": a.k, "env": a.env, "pick_seeds": a.seeds, "valid_seeds": a.valid_seeds, "decisions": a.decisions, "margin": a.margin, "guard": a.guard,
            "pick_base": {"file": str(none_f.relative_to(ROOT)).replace("\\", "/"), "score": base["score"]},
            "species": per, "combo": combo, "brains": {s: Path(p).name for s, p in take.items()}, "valid_tag": vtag, "table": table}
    (run / f"select_{a.env}_k{a.k}.json").write_text(json.dumps(summ, ensure_ascii=False, indent=1), encoding="utf-8")
    print(f"바꾸는 종 {len(take)} / {len(picks)}: {' '.join(sorted(take)) or '없음'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
