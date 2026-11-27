# -*- coding: utf-8 -*-
"""推箱子关卡求解器：以“推动”为步的 A* 搜索。

用法: python solver.py cand.py [名字...]
输出每个候选关卡的最少推动数；解不出则判为不可解。
剪枝：死格（永远到不了目标）+ 冻结死锁（推完就被卡死）。
"""
import sys, heapq, time
from collections import deque

def parse(text):
    lines = [l.rstrip('\n') for l in text.strip('\n').split('\n')]
    w = max(len(l) for l in lines)
    walls, goals, boxes, floors = set(), set(), set(), set()
    player = None
    for r, l in enumerate(lines):
        for c, ch in enumerate(l):
            if ch == '#':
                walls.add((r, c))
            else:
                floors.add((r, c))
                if ch in '.*+': goals.add((r, c))
                if ch in '$*':  boxes.add((r, c))
                if ch in '@+':  player = (r, c)
    assert player is not None
    assert len(boxes) == len(goals), "boxes=%d goals=%d" % (len(boxes), len(goals))
    return walls, goals, frozenset(boxes), player, w, len(lines)

DIRS = [(-1,0,'U'),(1,0,'D'),(0,-1,'L'),(0,1,'R')]

def player_reach(walls, boxes, start):
    seen = {start}
    q = deque([start])
    while q:
        r, c = q.popleft()
        for dr, dc, _ in DIRS:
            n = (r+dr, c+dc)
            if n not in seen and n not in walls and n not in boxes:
                seen.add(n)
                q.append(n)
    return seen

def push_dist_map(walls, floors, goals):
    """每个格子上的箱子推到最近目标的最少推动数（忽略其他箱子/小人），
    由目标反向“拉”BFS 得到。不在表中的格子 = 死格。"""
    dist = {}
    q = deque()
    for g in goals:
        dist[g] = 0
        q.append(g)
    while q:
        cur = q.popleft()
        d = dist[cur]
        for dr, dc, _ in DIRS:
            src   = (cur[0]-dr,   cur[1]-dc)     # 箱子从 src 被推到 cur
            stand = (cur[0]-2*dr, cur[1]-2*dc)   # 小人站在 src 后面一格
            if src in floors and stand in floors and src not in dist:
                dist[src] = d + 1
                q.append(src)
    return dist

def frozen_2x2(dest, nboxes, goals_f):
    """推动后若形成 2x2 箱簇且簇内有箱子不在目标上 -> 永久死锁，剪掉。
    （2x2 箱簇中每个箱子上下左右都被箱子/墙顶住，谁也动不了）"""
    r, c = dest
    for dr in (-1, 0):
        for dc in (-1, 0):
            tl = (r+dr,   c+dc)
            tr = (r+dr,   c+dc+1)
            bl = (r+dr+1, c+dc)
            br = (r+dr+1, c+dc+1)
            if (tl in nboxes and tr in nboxes and bl in nboxes and br in nboxes):
                if not (tl in goals_f and tr in goals_f and
                        bl in goals_f and br in goals_f):
                    return True
    return False

def solve(text, time_limit=90.0, node_limit=8000000, weight=3.0):
    walls, goals, boxes0, player, w, h = parse(text)
    floors = {(r, c) for r in range(h) for c in range(w)
              if (r, c) not in walls}
    pdist = push_dist_map(walls, floors, goals)
    dead = {s for s in floors if s not in pdist}
    if any(b in dead for b in boxes0):
        return None, 0                          # 初始就有箱子在死格
    goals_f = frozenset(goals)

    def hcost(boxes):
        return sum(pdist[b] for b in boxes)

    reach0 = player_reach(walls, boxes0, player)
    start = (boxes0, min(reach0))
    best = {start: 0}
    pq = [(hcost(boxes0) * weight, 0, start)]
    nodes = 0
    t0 = time.time()
    while pq:
        if time.time() - t0 > time_limit:
            return None, -1                     # 超时
        f, g, (boxes, pnorm) = heapq.heappop(pq)
        if best.get((boxes, pnorm), 1 << 30) != g:
            continue
        nodes += 1
        if nodes > node_limit:
            return None, -1
        if boxes == goals_f:
            return g, nodes
        reach = player_reach(walls, boxes, pnorm)
        for b in boxes:
            for dr, dc, _ in DIRS:
                behind = (b[0]-dr, b[1]-dc)
                dest   = (b[0]+dr, b[1]+dc)
                if behind not in reach:
                    continue
                if dest in walls or dest in boxes or dest not in floors:
                    continue
                if dest in dead:
                    continue
                nboxes = frozenset((boxes - {b}) | {dest})
                if dest not in goals_f and frozen_2x2(dest, nboxes, goals_f):
                    continue                    # 推完即成死簇
                nreach = player_reach(walls, nboxes, b)
                nstate = (nboxes, min(nreach))
                ng = g + 1
                if ng < best.get(nstate, 1 << 30):
                    best[nstate] = ng
                    heapq.heappush(pq, (ng + hcost(nboxes) * weight, ng, nstate))
    return None, nodes                       # 搜索空间穷尽，确认不可解

if __name__ == '__main__':
    mod = __import__(sys.argv[1].replace('.py', ''))
    names = sys.argv[2:] if len(sys.argv) > 2 else list(mod.C.keys())
    for name in names:
        text = mod.C[name]
        walls, goals, boxes, p, w, h = parse(text)
        try:
            res, nodes = solve(text)
        except AssertionError as e:
            print("%-6s 尺寸 %dx%d  数据错误: %s" % (name, w, h, e))
            continue
        if res is None:
            tag = "超时" if nodes == -1 else "不可解"
            print("%-6s 尺寸 %dx%d 箱%d 目%d  %s(nodes=%s)" %
                  (name, w, h, len(boxes), len(goals), tag, nodes))
        else:
            print("%-6s 尺寸 %dx%d 箱%d 目%d  可解, 推动 %d" %
                  (name, w, h, len(boxes), len(goals), res))
