/* ==========================================================================
 *  solve.c —— 推箱子关卡求解器（推动步 A*，加权）
 *
 *  用法:  solve.exe <关卡文件>
 *  关卡文件格式：经典 Sokoban 字符
 *    '#' 墙   '.' 目标   '$' 箱子   '@' 小人   '*' 箱子在目标   '+' 小人在目标
 *
 *  输出:  "OK <推动数>" 或 "UNSOLVABLE" 或 "TIMEOUT"
 *
 *  算法：以推动为搜索步；状态 = (箱子位图, 小人可达区域规范化)。
 *        启发式 = 所有箱子到最近目标的推动距离之和（可靠下界）。
 *        剪枝：死格（永远推不到目标的格子）+ 2x2 箱簇死锁。均为可靠剪枝，
 *        搜索穷尽即可断定无解；找到解即断定可解。
 * ========================================================================== */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>

#define MAXR   12
#define MAXC   24
#define SQ     (MAXR * MAXC)            /* 288 格 */
#define NB     5                        /* 288 位 = 5 个 uint64 */
#define MAXSTATES 6000000
#define TIME_LIMIT_SEC 120

/* ---------------- 基础数据 ---------------- */
static int    W, H;
static uint64_t wallMask[NB], goalMask[NB], floorMask[NB];
static int    goalCount, boxCount;
static uint64_t initBoxes[NB];
static int    initPlayer;
static int    pdist[SQ];               /* 推到最近目标的最少推动数，-1 = 死格 */
static int    sqIdx[MAXR][MAXC];

#define BIT(m, s)  ((m)[(s) >> 6] >> ((s) & 63) & 1u)
#define SETB(m, s) ((m)[(s) >> 6] |= 1ull << ((s) & 63))
#define CLRB(m, s) ((m)[(s) >> 6] &= ~(1ull << ((s) & 63)))

static const int DR[4] = { -1, 1, 0, 0 };
static const int DC[4] = { 0, 0, -1, 1 };

/* ---------------- 状态存储 ---------------- */
typedef struct {
    uint64_t b[NB];                   /* 箱子位图 */
    uint8_t  pnorm;                   /* 小人可达区域的最小格号 */
    uint8_t  g;                       /* 已用推动数 (<=255) */
} State;

static State *states;                 /* 状态池 */
static int    stateCount;
static int   *hashTab;                /* 开放寻址，存状态池下标+1，0=空 */
static uint64_t hashMask;

/* ---------------- 优先队列（二叉堆） ---------------- */
typedef struct { uint32_t idx; uint32_t f10; } HeapItem;
static HeapItem *heap;
static int heapLen;
static int heapCap;

static void heapPush(uint32_t idx, int f10)
{
    if (heapLen >= heapCap) { printf("HEAPFULL\n"); exit(0); }
    int i = heapLen++;
    heap[i].idx = idx;
    heap[i].f10 = (uint32_t)f10;
    while (i > 0) {
        int p = (i - 1) / 2;
        if (heap[p].f10 <= heap[i].f10) break;
        HeapItem t = heap[p]; heap[p] = heap[i]; heap[i] = t;
        i = p;
    }
}

static HeapItem heapPop(void)
{
    HeapItem top = heap[0];
    heap[0] = heap[--heapLen];
    int i = 0;
    for (;;) {
        int l = 2 * i + 1, r = l + 1, m = i;
        if (l < heapLen && heap[l].f10 < heap[m].f10) m = l;
        if (r < heapLen && heap[r].f10 < heap[m].f10) m = r;
        if (m == i) break;
        HeapItem t = heap[m]; heap[m] = heap[i]; heap[i] = t;
        i = m;
    }
    return top;
}

/* ---------------- 解析 ---------------- */
static char map[MAXR][MAXC + 2];

static int parse(const char *path)
{
    FILE *fp = fopen(path, "rb");
    char line[512];
    int r = 0, c, i;
    if (!fp) { fprintf(stderr, "cannot open %s\n", path); return 0; }

    memset(map, '#', sizeof(map));
    while (r < MAXR && fgets(line, sizeof(line), fp)) {
        int len = (int)strlen(line);
        while (len > 0 && (line[len-1] == '\n' || line[len-1] == '\r')) len--;
        if (len > MAXC) len = MAXC;
        memcpy(map[r], line, len);
        r++;
    }
    fclose(fp);
    H = r;
    W = 0;
    for (r = 0; r < H; r++) {
        int len = 0;
        for (c = 0; c < MAXC && map[r][c] != '#'; c++) ;
        /* 找本行宽度：最后一个非空格字符 */
        for (c = MAXC - 1; c >= 0; c--) {
            if (map[r][c] != ' ' && map[r][c] != '\0') { len = c + 1; break; }
        }
        if (len > W) W = len;
    }
    if (W < 1) W = 1;

    memset(wallMask, 0, sizeof wallMask);
    memset(goalMask, 0, sizeof goalMask);
    memset(floorMask, 0, sizeof floorMask);
    memset(initBoxes, 0, sizeof initBoxes);
    goalCount = boxCount = 0;
    initPlayer = -1;

    for (r = 0; r < H; r++) {
        for (c = 0; c < W; c++) {
            char ch = map[r][c];
            int s = r * MAXC + c;
            sqIdx[r][c] = s;
            if (ch == '#') { SETB(wallMask, s); continue; }
            SETB(floorMask, s);
            if (ch == '.' || ch == '*' || ch == '+') { SETB(goalMask, s); goalCount++; }
            if (ch == '$' || ch == '*') { SETB(initBoxes, s); boxCount++; }
            if (ch == '@' || ch == '+') initPlayer = s;
        }
    }
    if (initPlayer < 0 || boxCount != goalCount || boxCount == 0) {
        fprintf(stderr, "bad level: boxes=%d goals=%d player=%d\n",
                boxCount, goalCount, initPlayer);
        return 0;
    }
    for (i = 0; i < NB; i++)
        floorMask[i] &= ~wallMask[i];
    return 1;
}

/* ---------------- 死格计算（目标反向拉 BFS） ---------------- */
static void computeDead(void)
{
    int queue[SQ], qh = 0, qt = 0, s, d, i;
    for (s = 0; s < SQ; s++) pdist[s] = -1;
    for (s = 0; s < SQ; s++)
        if (BIT(goalMask, s)) { pdist[s] = 0; queue[qt++] = s; }
    while (qh < qt) {
        int cur = queue[qh++], base = pdist[cur];
        int cr = cur / MAXC, cc = cur % MAXC;
        for (d = 0; d < 4; d++) {
            int sr = cr - DR[d], sc = cc - DC[d];          /* 箱子来源 */
            int tr = cr - 2 * DR[d], tc = cc - 2 * DC[d];  /* 小人站位 */
            if (sr < 0 || sr >= H || sc < 0 || sc >= W) continue;
            if (tr < 0 || tr >= H || tc < 0 || tc >= W) continue;
            int src = sr * MAXC + sc, stand = tr * MAXC + tc;
            if (!BIT(floorMask, src) || !BIT(floorMask, stand)) continue;
            if (pdist[src] < 0) { pdist[src] = base + 1; queue[qt++] = src; }
        }
    }
    for (i = 0; i < NB; i++)
        (void)i;  /* floorMask 保持不变，死格用 pdist 判断 */
}

/* ---------------- 小人可达区域 ---------------- */
static int reachBuf[SQ];
static int playerReach(const uint64_t boxes[NB], int start)
{
    int stack[SQ], top = 0, minsq = SQ, s, d;
    memset(reachBuf, 0, sizeof reachBuf);
    reachBuf[start] = 1;
    stack[top++] = start;
    while (top > 0) {
        int cur = stack[--top];
        int cr = cur / MAXC, cc = cur % MAXC;
        if (cur < minsq) minsq = cur;
        for (d = 0; d < 4; d++) {
            int nr = cr + DR[d], nc = cc + DC[d];
            if (nr < 0 || nr >= H || nc < 0 || nc >= W) continue;
            int n = nr * MAXC + nc;
            if (reachBuf[n]) continue;
            if (BIT(wallMask, n) || BIT(boxes, n)) continue;
            reachBuf[n] = 1;
            stack[top++] = n;
        }
    }
    (void)s;
    return minsq;
}

/* ---------------- 2x2 箱簇死锁 ---------------- */
static int frozen2x2(int dest, const uint64_t b[NB])
{
    int dr, dc;
    for (dr = -1; dr <= 0; dr++) {
        for (dc = -1; dc <= 0; dc++) {
            int tl = dest + dr * MAXC + dc;
            int tr = tl + 1, bl = tl + MAXC, br = bl + 1;
            if (BIT(b, tl) && BIT(b, tr) && BIT(b, bl) && BIT(b, br)) {
                if (!(BIT(goalMask, tl) && BIT(goalMask, tr) &&
                      BIT(goalMask, bl) && BIT(goalMask, br)))
                    return 1;
            }
        }
    }
    return 0;
}

/* ---------------- 启发式 ---------------- */
static int hcost(const uint64_t b[NB])
{
    int s, h = 0;
    for (s = 0; s < SQ; s++)
        if (BIT(b, s)) {
            if (pdist[s] < 0) return -1;
            h += pdist[s];
        }
    return h;
}

static int isGoal(const uint64_t b[NB])
{
    int i;
    for (i = 0; i < NB; i++)
        if (b[i] != goalMask[i]) return 0;
    return 1;
}

/* ---------------- 状态注册（查重） ---------------- */
static uint64_t stateHash(const State *st)
{
    uint64_t h = 1469598103934665603ull;
    int i;
    for (i = 0; i < NB; i++) h = (h ^ st->b[i]) * 1099511628211ull;
    h = (h ^ st->pnorm) * 1099511628211ull;
    return h;
}

static int stateEq(const State *a, const State *b)
{
    int i;
    for (i = 0; i < NB; i++) if (a->b[i] != b->b[i]) return 0;
    return a->pnorm == b->pnorm;
}

/* 返回状态池下标；若新状态更好则记录并返回正数，否则返回 -1 */
static int registerState(const State *st)
{
    uint64_t h = stateHash(st) & hashMask;
    for (;;) {
        int v = hashTab[h];
        if (v == 0) {
            if (stateCount >= MAXSTATES) return -2;    /* 状态池满 */
            states[stateCount] = *st;
            hashTab[h] = stateCount + 1;
            return stateCount++;
        }
        if (stateEq(&states[v - 1], st)) {
            if (st->g < states[v - 1].g) {
                states[v - 1].g = st->g;
                return v - 1;                           /* 更优，重新入队 */
            }
            return -1;                                  /* 已有更优 */
        }
        h = (h + 1) & hashMask;
    }
}

/* ---------------- 主搜索 ---------------- */
int main(int argc, char **argv)
{
    State st0;
    uint64_t t0;
    int i, s, d, k, idx, idx0;
    double weight = 3.0;
    if (argc > 2) weight = atof(argv[2]);

    if (argc < 2) { fprintf(stderr, "usage: solve <levelfile>\n"); return 2; }
    if (!parse(argv[1])) return 2;

    computeDead();
    for (s = 0; s < SQ; s++)
        if (BIT(initBoxes, s) && pdist[s] < 0) { printf("UNSOLVABLE\n"); return 0; }

    /* 哈希表尺寸：2 的幂 */
    hashMask = (1ull << 24) - 1;
    hashTab = calloc((size_t)hashMask + 1, sizeof(int));
    states  = calloc(MAXSTATES, sizeof(State));
    heapCap = MAXSTATES * 4 + 16;
    heap    = calloc(heapCap, sizeof(HeapItem));
    if (!hashTab || !states || !heap) { printf("OOM\n"); return 2; }

    memset(&st0, 0, sizeof st0);
    for (i = 0; i < NB; i++) st0.b[i] = initBoxes[i];
    st0.pnorm = (uint8_t)playerReach(initBoxes, initPlayer);
    st0.g = 0;
    idx0 = registerState(&st0);
    if (idx0 < 0) { printf("OOM\n"); return 2; }
    heapPush((uint32_t)idx0, (int)(hcost(initBoxes) * weight * 10));

    t0 = (uint64_t)time(NULL);
    while (heapLen > 0) {
        HeapItem it = heapPop();
        State *cur = &states[it.idx];
        int g = cur->g;
        int bpos[SQ], nb = 0;
        int reach[SQ];
        int stack[SQ], top = 0;

        if ((uint64_t)time(NULL) - t0 > TIME_LIMIT_SEC) { printf("TIMEOUT\n"); return 0; }
        if (isGoal(cur->b)) { printf("OK %d\n", g); return 0; }

        for (s = 0; s < SQ; s++) if (BIT(cur->b, s)) bpos[nb++] = s;

        /* 小人从 pnorm 出发的可达区域 */
        memset(reach, 0, sizeof reach);
        reach[cur->pnorm] = 1;
        stack[top++] = cur->pnorm;
        while (top > 0) {
            int c2 = stack[--top];
            int cr = c2 / MAXC, cc = c2 % MAXC;
            for (d = 0; d < 4; d++) {
                int nr = cr + DR[d], nc = cc + DC[d];
                int n;
                if (nr < 0 || nr >= H || nc < 0 || nc >= W) continue;
                n = nr * MAXC + nc;
                if (reach[n]) continue;
                if (BIT(wallMask, n) || BIT(cur->b, n)) continue;
                reach[n] = 1;
                stack[top++] = n;
            }
        }

        for (k = 0; k < nb; k++) {
            int b = bpos[k];
            int br = b / MAXC, bc = b % MAXC;
            for (d = 0; d < 4; d++) {
                int behindR = br - DR[d], behindC = bc - DC[d];
                int destR = br + DR[d], destC = bc + DC[d];
                int behind, dest, h;
                State ns;

                if (behindR < 0 || behindR >= H || behindC < 0 || behindC >= W) continue;
                if (destR < 0 || destR >= H || destC < 0 || destC >= W) continue;
                behind = behindR * MAXC + behindC;
                dest   = destR * MAXC + destC;
                if (!reach[behind]) continue;
                if (!BIT(floorMask, dest) || BIT(cur->b, dest)) continue;
                if (pdist[dest] < 0) continue;             /* 死格 */

                memcpy(ns.b, cur->b, sizeof ns.b);
                CLRB(ns.b, b);
                SETB(ns.b, dest);
                if (!BIT(goalMask, dest) && frozen2x2(dest, ns.b)) continue;

                ns.g = (uint8_t)(g + 1);
                ns.pnorm = (uint8_t)playerReach(ns.b, b);
                h = hcost(ns.b);
                if (h < 0) continue;
                idx = registerState(&ns);
                if (idx == -1) continue;                   /* 已有更优 */
                if (idx == -2) { printf("LIMIT\n"); return 0; }
                heapPush((uint32_t)idx, (int)((g + 1 + h * weight) * 10));
            }
        }
    }
    printf("UNSOLVABLE\n");
    return 0;
}
