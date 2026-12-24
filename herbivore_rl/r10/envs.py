"""R10 환경 바뀜 (12 주차 · 적응 시연) — 학습 때 섞은 범위 밖의 '처음 보는' 환경을 맵 · 종 목록 · 날씨에 덧씌운다.

세계 규칙(world.Rules) · 감각 · 행동 계약은 그대로다. 바뀌는 것은 맵 층(먹이)과 날씨, 종마다 마릿수뿐이라
같은 두뇌 파일을 그대로 넣어 '이 환경에서 지금 두뇌가 어떤가'를 잴 수 있고, 같은 환경에서 이어 학습하면
그 환경에 맞춘 두뇌가 나온다(언리얼 R10 데모가 환경을 알아채면 이 두뇌로 바꿔 끼운다).

  normal   바뀜 없음
  drought  가뭄: 모든 먹이 층의 용량 · 재생 · 처음 양 × 0.2 (학습 범위 food_abundance 0.5~2.0 밖)
  winter   겨울: 눈(속도 × snow_speed) · 기온 낮음 + 먹이 × 0.35 (풀이 마름)
  hunters  사냥꾼 늘어남: 고기를 먹고 물 수 있는 종(늑대 · 표범 · 여우 · 밍크 · 검독수리)의 마릿수 × 3
  deforest 숲이 사라짐: 덤불 · 나무 그늘 · 은신처(cover_sight · cover_body · canopy)가 모두 0 — 숨을 곳이 없다
  plenty   풍년: 모든 먹이 층 × 3 (학습 범위 food_abundance 2.0 밖)
  peace    사냥꾼 사라짐: 사냥꾼 종 마릿수 0 — 먹잇감만 남는다
  catastrophe 대재앙: 위 나쁜 바뀜이 한꺼번에 — 눈 · 추움 + 먹이 × 0.2 + 숨을 곳 0 + 사냥꾼 × 3
  -- 지형 · 날씨 (먹이 양 · 마릿수는 그대로, 땅 · 물 · 하늘이 바뀜) --
  flood    대홍수: 큰비 + 땅 칸 40 % 가 물에 잠김 (낮은 칸부터, 같은 높이면 물가에서 가까운 칸부터 · 가장자리 깊이 0.3 m)
           — 그 칸의 땅 먹이 · 숨을 곳은 사라지고 물먹이가 얇게 깔림
  dryup    강 · 호수가 마름: 폭염 + 수면이 물 칸 깊이의 60 번째 백분위만큼 내려감 — 물 넓이 ≈ 18 %, 깊은 웅덩이만 남음, 젖은 풀밭 × 0.2
  quake    지진: 땅이 ± 8 m 솟고 꺼짐 + 맵을 가로지르는 바위 벽 3 줄(줄마다 틈 2 곳) — 길이 막히고 비탈이 가팔라짐
  storm    폭풍우: 큰비 · 짙은 안개(비 올 때 시야 × 0.35, 평소 × 0.9) + 물이 불어남(비 수위 + 0.8 m) · 물살 × 3
"""

from __future__ import annotations

import dataclasses
import math

import numpy as np

from r10 import mapgen as G
from r10 import terrain as T

ENVS = ("normal", "drought", "winter", "hunters", "deforest", "plenty", "peace", "catastrophe", "flood", "dryup", "quake", "storm")
FOOD_SCALE = {"drought": 0.2, "winter": 0.35, "plenty": 3.0, "catastrophe": 0.2}     # 없으면 1
HUNTER_MULT = {"hunters": 3, "peace": 0, "catastrophe": 3}                          # 없으면 1 · 0 이면 그 종은 세계에 없음
NO_COVER = ("deforest", "catastrophe")
LAND_FOOD = ("grass", "forbs", "browse", "wet_meadow", "roots")
FLOOD_Q = 40.0          # 땅 칸 40 % 가 잠김 (낮은 칸부터, 같은 높이면 물가에 가까운 칸부터)
FLOOD_RISE_M = 0.3      # 수면 = 마지막으로 잠긴 칸 높이 + 0.3 m (가장자리도 0.3 m — 걷기 깊이 0 인 몸은 못 들어감)
DRY_Q = 60.0            # 수면이 물 칸 깊이의 60 번째 백분위만큼 내려감 (물 넓이 ≈ 18 %, 가장 깊은 곳 ≈ 0.25 m 남음)
DRY_LEFT_M = 0.05       # 이보다 얕게 남으면 마른 땅
QUAKE_HEAVE_M = 8.0     # 땅 솟음 · 꺼짐 진폭 (노이즈 바탕 15 m — 30° 넘는 비탈 1 % → 27 %, 40° 넘는 곳 0.2 % → 6.5 %)
QUAKE_BASE_M = 15.0
QUAKE_WALLS = 3         # 바위 벽 줄 수
QUAKE_WALL_HALF_M = 1.0
QUAKE_GAP_HALF_M = 3.0  # 벽 틈 반폭
STORM_SIGHT = 0.35      # 비 올 때 시야 배수 (평소 Rules.rain_sight 0.9)
STORM_RISE_M = 0.8      # 비로 오르는 수위 (학습 범위 rain_rise_m 0~0.4 밖)
STORM_CURRENT = 3.0
WEATHER = {"winter": (0.0, 1.0, 0.05), "catastrophe": (0.0, 1.0, 0.05), "flood": (1.0, 0.0, 0.5), "dryup": (0.0, 0.0, 1.0),
           "storm": (1.0, 0.0, 0.3)}   # (비, 눈, 기온)
TERRAIN_ENVS = ("flood", "dryup", "quake", "storm")


def check(env: str) -> str:
    if env not in ENVS:
        raise ValueError(f"env {env!r} not in {ENVS}")
    return env


def apply_map(card, env: str):
    """맵 카드에 환경을 덧씌운 새 카드 (원본은 그대로)."""
    k = FOOD_SCALE.get(check(env), 1.0)
    if k != 1.0:
        card = dataclasses.replace(card, food_amount=(card.food_amount * k).astype(card.food_amount.dtype),
                                   food_cap=(card.food_cap * k).astype(card.food_cap.dtype),
                                   food_regen=(card.food_regen * k).astype(card.food_regen.dtype),
                                   food_dry=(card.food_dry * k).astype(card.food_dry.dtype))
    if env in NO_COVER:
        card = dataclasses.replace(card, cover_sight=np.zeros_like(card.cover_sight), cover_body=np.zeros_like(card.cover_body),
                                   canopy=np.zeros_like(card.canopy))
    if env in TERRAIN_ENVS:
        card = {"flood": _flood, "dryup": _dryup, "quake": _quake, "storm": _storm}[env](card)
        card.check()
    return card if env == "normal" else dataclasses.replace(card, meta={**card.meta, "env": env})


def _food_kind(kind: str) -> int:
    return T.FOOD_KINDS.index(kind)


def _dist_to_water(ws: np.ndarray) -> np.ndarray:
    """물 칸까지 4 이웃 걸음 수 (물 없으면 모두 inf)."""
    dist = np.where(ws, 0.0, np.inf)
    front = ws.copy()
    d = 0
    while front.any():
        d += 1
        nb = np.zeros_like(front)
        nb[1:, :] |= front[:-1, :]
        nb[:-1, :] |= front[1:, :]
        nb[:, 1:] |= front[:, :-1]
        nb[:, :-1] |= front[:, 1:]
        front = nb & np.isinf(dist)
        dist[front] = d
    return dist


def _flood(card):
    """땅 칸 FLOOD_Q % 가 잠김: 낮은 칸부터(1 cm 단위, 같은 높이면 물가에 가까운 칸부터 — 평평한 언리얼 섬도 같은 규칙).
    잠긴 칸 = 물(바닥 = 땅 높이, 수면 = 마지막 잠긴 칸 높이 + FLOOD_RISE_M), 그보다 낮은 물도 그 수면까지 차오름."""
    ws = card.water_sys > 0
    land = ~ws
    if not land.any():
        return card
    li = np.flatnonzero(land.ravel())
    zr = np.round(card.ground_z.ravel()[li].astype(np.float64) * 100.0)
    order = li[np.lexsort((li, _dist_to_water(ws).ravel()[li], zr))]
    take = order[:int(FLOOD_Q / 100.0 * len(li))]
    if len(take) == 0:
        return card
    lvl = float(card.ground_z.ravel()[take[-1]]) + FLOOD_RISE_M
    new = np.zeros(land.size, bool)
    new[take] = True
    new = new.reshape(land.shape)
    surf0 = card.water_surf0_z.copy()
    surf0[new] = lvl
    surf0[ws] = np.maximum(surf0[ws], lvl)
    bed = card.water_bed_z.copy()
    bed[new] = card.ground_z[new]
    amt, cap, reg, dry = card.food_amount.copy(), card.food_cap.copy(), card.food_regen.copy(), card.food_dry.copy()
    for k in LAND_FOOD:
        i = _food_kind(k)
        for a in (amt, cap, reg, dry):
            a[i][new] = 0.0
    i = _food_kind("aquatic")
    abund = float(card.meta.get("food_abundance", 1.0))
    base_cap, base_regen = G.FOOD_BASE["aquatic"]
    cap[i][new] = np.maximum(cap[i][new], G.AQUATIC_FLOOR * base_cap * abund)
    reg[i][new] = np.maximum(reg[i][new], base_regen * abund)
    amt[i][new] = np.maximum(amt[i][new], 0.5 * cap[i][new])
    cover, body, cur = card.cover_sight.copy(), card.cover_body.copy(), card.current.copy()
    cover[new] = 0.0
    body[new] = 0
    cur[new] = 0.0
    return dataclasses.replace(card, water_sys=(ws | new).astype(card.water_sys.dtype), water_surf0_z=surf0, water_bed_z=bed,
                               food_amount=amt, food_cap=cap, food_regen=reg, food_dry=dry, cover_sight=cover, cover_body=body, current=cur)


def _dryup(card):
    """수면이 물 칸 깊이의 DRY_Q 번째 백분위만큼 내려감: 얕은 물은 마른 땅(물먹이 사라짐), 깊은 웅덩이만 남음. 젖은 풀밭 × 0.2."""
    ws = card.water_sys > 0
    amt, cap, reg, dry = card.food_amount.copy(), card.food_cap.copy(), card.food_regen.copy(), card.food_dry.copy()
    i = _food_kind("wet_meadow")
    for a in (amt, cap, reg, dry):
        a[i] *= 0.2
    if not ws.any():
        return dataclasses.replace(card, food_amount=amt, food_cap=cap, food_regen=reg, food_dry=dry)
    drop = float(np.percentile((card.water_surf0_z - card.water_bed_z)[ws], DRY_Q))
    surf0 = card.water_surf0_z.copy()
    surf0[ws] -= drop
    still = ws & (surf0 - card.water_bed_z > DRY_LEFT_M)
    gone = ws & ~still
    surf0[gone] = card.ground_z[gone] - 1.0
    for k in ("aquatic", "drift"):
        j = _food_kind(k)
        for a in (amt, cap, reg, dry):
            a[j][gone] = 0.0
    cur = card.current.copy()
    cur[gone] = 0.0
    water = dataclasses.replace(card.water, amp_m=card.water.amp_m * 0.25)
    return dataclasses.replace(card, water_sys=still.astype(card.water_sys.dtype), water_surf0_z=surf0, current=cur, food_amount=amt,
                               food_cap=cap, food_regen=reg, food_dry=dry, water=water)


def _quake(card):
    """땅(물 아닌 칸)이 ± QUAKE_HEAVE_M 솟고 꺼짐 + 가장자리에서 가장자리로 바위 벽 QUAKE_WALLS 줄(줄마다 틈 2 곳). 맵 시드로 정해짐."""
    rng = np.random.default_rng([int(card.meta.get("seed", 0)), 0x5210_0E0A])
    h, w = card.h, card.w
    land = card.water_sys == 0
    heave = G.noise(rng, h, w, 3, QUAKE_BASE_M) * QUAKE_HEAVE_M
    z = (card.ground_z + np.where(land, heave, 0.0)).astype(card.ground_z.dtype)
    yy, xx = np.mgrid[0:h, 0:w]
    cx, cy = xx + 0.5, yy + 0.5
    wall = np.zeros((h, w), bool)

    def edge_point():
        side = int(rng.integers(4))
        u = rng.uniform(0.1, 0.9)
        return [(u * w, 0.0), (u * w, float(h)), (0.0, u * h), (float(w), u * h)][side], side

    for _ in range(QUAKE_WALLS):
        (x0, y0), s0 = edge_point()
        while True:
            (x1, y1), s1 = edge_point()
            if s1 != s0:
                break
        dx, dy = x1 - x0, y1 - y0
        ln2 = max(dx * dx + dy * dy, 1e-9)
        t = np.clip(((cx - x0) * dx + (cy - y0) * dy) / ln2, 0.0, 1.0)
        on = np.hypot(cx - (x0 + t * dx), cy - (y0 + t * dy)) <= QUAKE_WALL_HALF_M
        ln = math.sqrt(ln2)
        for g in rng.uniform(0.15, 0.85, 2):
            on &= np.abs(t - g) * ln > QUAKE_GAP_HALF_M
        wall |= on
    wall &= land
    block, cover, body = card.block.copy(), card.cover_sight.copy(), card.cover_body.copy()
    block[wall] = 1
    cover[wall] = 1.0
    body[wall] = 0
    amt, cap, reg, dry = card.food_amount.copy(), card.food_cap.copy(), card.food_regen.copy(), card.food_dry.copy()
    for a in (amt, cap, reg, dry):
        a[:, wall] = 0.0
    return dataclasses.replace(card, ground_z=z, block=block, cover_sight=cover, cover_body=body, food_amount=amt, food_cap=cap,
                               food_regen=reg, food_dry=dry)


def _storm(card):
    """물이 불어남: 비 수위 오름 ≥ STORM_RISE_M · 물살 × STORM_CURRENT (큰비 · 안개 시야는 apply_world)."""
    if not (card.water_sys > 0).any():
        return card
    water = dataclasses.replace(card.water, rain_rise_m=max(card.water.rain_rise_m, STORM_RISE_M))
    return dataclasses.replace(card, current=(card.current * STORM_CURRENT).astype(card.current.dtype), water=water)


def is_hunter(card: dict) -> bool:
    return (card.get("diet", {}).get("meat") or 0) > 0 and (card.get("combat", {}).get("kill_mass_ratio") or 0) > 0


def count_mult(card: dict, env: str) -> int:
    return HUNTER_MULT.get(check(env), 1) if is_hunter(card) else 1


def apply_world(world, env: str) -> None:
    """세계를 만든 뒤 날씨를 덮어쓴다 (겨울 · 대재앙 = 눈 · 추움, 홍수 · 폭풍우 = 큰비, 강 마름 = 폭염). 폭풍우는 비 시야 배수도."""
    wx = WEATHER.get(check(env))
    if wx is None:
        return
    world.weather[:, 0], world.weather[:, 1], world.weather[:, 2] = wx
    if env == "storm":
        world.rules = dataclasses.replace(world.rules, rain_sight=STORM_SIGHT)
    if env in TERRAIN_ENVS:
        world._update_water()      # 비가 바뀌면 수위(비 오름)도 바로 (겨울 · 대재앙은 예전 그대로 — 이미 잰 표와 같게)
        world.level_prev = world.level.copy()
