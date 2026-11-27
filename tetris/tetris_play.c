/* ============================================================
 *  tetris_play.c  ——  俄罗斯方块 · 进阶操作版
 * ============================================================
 *
 *  【本版重点：输入系统绝对可靠】
 *
 *  为什么上一版"完全动不了"？
 *  ------------------------------------------------------------
 *  上一版为了"后台不抢键盘"，加了一句判断：
 *      if (GetConsoleWindow() != GetForegroundWindow()) 忽略按键;
 *  但我忽略了一个事实——
 *  在 Windows Terminal 里运行时，GetConsoleWindow() 返回的是
 *  一个隐藏的"伪控制台窗口"，它永远不等于前台窗口，
 *  于是每一帧都被判定为"不在前台"，所有按键全被丢掉。
 *  → 症状就是：画面在动，但按键一点反应都没有。
 *
 *  本版的解决办法：**双通道输入 + 自动选择**
 *  ------------------------------------------------------------
 *  通道 A【事件队列】_kbhit + _getch
 *      每次按键在队列里留下一条记录。按住不放时由系统自动
 *      重复投递（这就是键盘"自动重复"）。
 *      适合：快速点按、虚拟终端。
 *
 *  通道 B【状态轮询】GetAsyncKeyState
 *      直接问系统"这个键现在被按着吗"，没有队列，不丢键。
 *      适合：需要"按住"语义的场景，实现平滑连发。
 *
 *  每一帧的处理流程：
 *      1. 先把事件队列里的动作全部取出来（缓冲起来）
 *      2. 再查询所有键的当前按住状态
 *      3. 只要有任何键正被按住 → 走通道 B（能用 DAS 平滑连发）
 *         否则                    → 走通道 A（把缓冲的动作逐个执行）
 *
 *  这样：
 *    - 按住方向键 → 通道 B，160ms 后开始每 40ms 连发，非常跟手
 *    - 极快的点按（按下和松开都在一帧内）→ 通道 A，也不会丢
 *    - 某个通道在这台机器上失效 → 另一个通道照样能用
 *
 *  另外屏幕右下角会显示当前用的是哪个通道（"轮询"或"事件"），
 *  按一下键就能看出来了，方便排查。
 *
 *  ------------------------------------------------------------
 *  操作：  ← / A   左移（可按住连发）
 *          → / D   右移（可按住连发）
 *          ↓ / S   软降（按住持续加速）
 *          ↑ / W   旋转（贴墙自动让位）
 *          空格    硬降
 *          P       暂停
 *          N       游戏结束后重开
 *          Q       退出
 *  ------------------------------------------------------------
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
  #include <conio.h>
  #include <windows.h>
  /* GetAsyncKeyState 在 user32.dll 里，用 #pragma 让链接器自动去链 */
  #pragma comment(lib, "user32.lib")
  #define SLEEP(ms)  Sleep(ms)
#else
  #include <unistd.h>
  #include <termios.h>
  #include <fcntl.h>
  #define SLEEP(ms)  usleep((ms) * 1000)
#endif

#define CLEAR() printf("\033[2J\033[H")
#define HOME()  printf("\033[H")

/* 跨平台的"当前毫秒数" */
static long nowMs(void)
{
#ifdef _WIN32
    return (long)GetTickCount();
#else
    return (long)(clock() * 1000 / CLOCKS_PER_SEC);
#endif
}

/* ================= 手感参数（想微调改这里）================= */

#define FRAME_MS      16    /* 每帧 16ms ≈ 60 帧/秒 */
#define DAS_DELAY    160    /* 按住多少 ms 后开始连发 */
#define DAS_REPEAT    40    /* 连发间隔 ms */
#define SOFT_REPEAT   45    /* 按住↓时软降间隔 ms */

/* ================= 常量 ================= */

#define W 10
#define H 20

static const char *SHAPES[7][4] = {
    { "####", "....", "....", "...." },   /* I */
    { ".##.", ".##.", "....", "...." },   /* O */
    { "###.", ".#..", "....", "...." },   /* T */
    { ".##.", "##..", "....", "...." },   /* S */
    { "##..", ".##.", "....", "...." },   /* Z */
    { "#...", "###.", "....", "...." },   /* L */
    { "..#.", "###.", "....", "...." },   /* J */
};

static const char *COLORS[7] = {
    "\033[96m", "\033[93m", "\033[95m", "\033[92m",
    "\033[91m", "\033[33m", "\033[94m",
};
#define RESET "\033[0m"

/* ================= 动作编码（两平台共用）================= */

enum {
    ACT_NONE = 0,
    ACT_LEFT, ACT_RIGHT, ACT_DOWN, ACT_ROTATE,
    ACT_DROP, ACT_PAUSE, ACT_QUIT, ACT_RESTART,
    ACT_COUNT
};

/* ================= 全局状态 ================= */

int  map[H][W];
int  cells[4][2];
int  px, py;
int  curType, nextType;
int  score, lines;
int  gameOver;
int  paused;

static const char *g_inputMode = "未检测到按键";   /* 当前输入通道，显示在界面上 */

/* ================= 控制台初始化 ================= */

#ifdef _WIN32
static DWORD g_oldInMode = 0;        /* 进入游戏前的原始输入模式 */
static int   g_modeSaved = 0;

/* 退出时把控制台恢复原样：
 * 不恢复的话，你退出游戏后 cmd 会一直处于"无回显"状态，
 * 敲命令看不见自己打什么，那才是真的难受。 */
static void restoreConsole(void)
{
    if (g_modeSaved) {
        HANDLE hin = GetStdHandle(STD_INPUT_HANDLE);
        if (hin && hin != INVALID_HANDLE_VALUE) {
            /* 先清空还堆在缓冲区里的按键，再恢复模式。
             * 不然退回 cmd 时这些按键会被当成你"打的字"回显出来。 */
            FlushConsoleInputBuffer(hin);
            SetConsoleMode(hin, g_oldInMode);
        }
        g_modeSaved = 0;
    }
    printf("\033[0m");   /* 别把颜色留在终端上 */
    fflush(stdout);
}

/* 按 Ctrl+C 或直接叉掉窗口时，atexit 不一定来得及跑，
 * 这里挂一个控制台事件回调兜底。 */
static BOOL WINAPI onCtrlEvent(DWORD type)
{
    (void)type;
    restoreConsole();
    return FALSE;        /* 返回 FALSE：交给系统默认处理，进程照常结束 */
}
#endif

static void setupConsole(void)
{
#ifdef _WIN32
    SetConsoleOutputCP(65001);   /* 输出 UTF-8，解决中文乱码 */
    SetConsoleCP(65001);

    /* ---------- 输出端：打开 VT 转义序列支持 ----------
     * 我们画面上色用的是 \033[9xm 这类 ANSI 码，
     * 老版 conhost 默认不认，得显式打开才会变成颜色而不是乱码。 */
    HANDLE hout = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hout && hout != INVALID_HANDLE_VALUE) {
        DWORD m = 0;
        if (GetConsoleMode(hout, &m)) {
            m |= ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING;
            SetConsoleMode(hout, m);
        }
    }

    /* ---------- 输入端：这才是"会打字"的根因 ----------
     * 控制台默认模式带这两个标志：
     *    ENABLE_LINE_INPUT   —— 按回车才把一整行交给程序
     *    ENABLE_ECHO_INPUT   —— 程序读到什么，就往屏幕上回显什么
     * 游戏要的是"按一下立刻算一个动作、屏幕上绝不出现字符"，
     * 所以这两条必须关掉。顺带关掉快速编辑和鼠标：
     *    ENABLE_QUICK_EDIT_MODE —— 鼠标点一下窗口画面就冻住（选择文本），
     *                              而且选中的字符会被框起来，看着像乱码
     *    ENABLE_MOUSE_INPUT     —— 我们不处理鼠标，关掉省事
     * 注意：关快速编辑必须同时置上 ENABLE_EXTENDED_FLAGS，否则不生效。 */
    HANDLE hin = GetStdHandle(STD_INPUT_HANDLE);
    if (hin && hin != INVALID_HANDLE_VALUE) {
        DWORD m = 0;
        if (GetConsoleMode(hin, &m)) {
            g_oldInMode = m;
            g_modeSaved = 1;

            m &= ~(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT |
                   ENABLE_QUICK_EDIT_MODE | ENABLE_MOUSE_INPUT);
            m |=   ENABLE_EXTENDED_FLAGS;
            SetConsoleMode(hin, m);

            /* 清掉程序启动前就已经躺在缓冲区里的按键，
             * 否则一开局会莫名其妙连走好几格。 */
            FlushConsoleInputBuffer(hin);
        }
    }

    atexit(restoreConsole);
    SetConsoleCtrlHandler(onCtrlEvent, TRUE);
#endif
}

/* ================= 方块操作 ================= */

void buildCells(int type)
{
    int n = 0;
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
            if (SHAPES[type][r][c] == '#') {
                cells[n][0] = c;
                cells[n][1] = r;
                n++;
            }
}

/* 顺时针旋转 90 度：(x,y) -> (3-y, x) */
void rotateCells(void)
{
    for (int i = 0; i < 4; i++) {
        int x = cells[i][0], y = cells[i][1];
        cells[i][0] = 3 - y;
        cells[i][1] = x;
    }
}

int canPlace(int tx, int ty)
{
    for (int i = 0; i < 4; i++) {
        int x = tx + cells[i][0];
        int y = ty + cells[i][1];
        if (x < 0 || x >= W)  return 0;
        if (y < 0 || y >= H)  return 0;
        if (map[y][x] != 0)   return 0;
    }
    return 1;
}

/* ================= 显示 ================= */

static void block(int colorIdx)
{
    printf("%s[]" RESET, COLORS[colorIdx]);
}

static void ghostBlock(void)
{
    printf("\033[90m::" RESET);
}

void draw(void)
{
    HOME();

    printf("+");
    for (int x = 0; x < W; x++) printf("--");
    printf("+   分数 %-5d 消行 %-3d 等级 %d\n", score, lines, 1 + lines / 5);

    /* 影子（落点提示） */
    int ghostY = py;
    if (!paused && !gameOver) {
        while (1) {
            int ok = 1;
            for (int i = 0; i < 4; i++) {
                int x = px + cells[i][0];
                int y = ghostY + 1 + cells[i][1];
                if (x < 0 || x >= W || y < 0 || y >= H || map[y][x]) { ok = 0; break; }
            }
            if (!ok) break;
            ghostY++;
        }
    }

    for (int y = 0; y < H; y++) {
        printf("|");
        for (int x = 0; x < W; x++) {

            int active = -1;
            for (int i = 0; i < 4; i++)
                if (px + cells[i][0] == x && py + cells[i][1] == y)
                    active = i;

            int isGhost = 0;
            if (active < 0 && !paused) {
                for (int i = 0; i < 4; i++)
                    if (px + cells[i][0] == x && ghostY + cells[i][1] == y)
                        isGhost = 1;
            }

            if (active >= 0)          block(curType);
            else if (map[y][x])       block(map[y][x] - 1);
            else if (isGhost)         ghostBlock();
            else                      printf("  ");
        }
        printf("|\n");
    }

    printf("+");
    for (int x = 0; x < W; x++) printf("--");
    printf("+\n");

    printf("  下一个: ");
    for (int r = 0; r < 2; r++) {
        for (int c = 0; c < 4; c++) {
            if (SHAPES[nextType][r][c] == '#') block(nextType);
            else                               printf("  ");
        }
        /* 右侧状态信息：输入通道 + 落点提示图例 */
        if (r == 0) printf("   :: 落点   输入:%s", g_inputMode);
        else        printf("            (按住←→连发)");
        printf("\n           ");
    }
    printf("\n");

    if (gameOver)       printf("  >>> 游戏结束！按 N 重开, 按 Q 退出 <<<\n");
    else if (paused)    printf("  >>> 已暂停，按 P 继续 <<<\n");
    else                printf("  ←/A 左  →/D 右  ↑/W 旋转  ↓/S 下落  空格 速降  P 暂停  Q 退出\n");
}

/* ================= 游戏逻辑 ================= */

void spawn(void)
{
    curType  = nextType;
    nextType = rand() % 7;

    buildCells(curType);
    px = W / 2 - 2;
    py = 0;

    if (!canPlace(px, py))
        gameOver = 1;
}

void lock(void)
{
    for (int i = 0; i < 4; i++)
        map[py + cells[i][1]][px + cells[i][0]] = curType + 1;
}

void clearLines(void)
{
    for (int y = H - 1; y >= 0; y--) {
        int full = 1;
        for (int x = 0; x < W; x++)
            if (map[y][x] == 0) { full = 0; break; }

        if (full) {
            for (int r = y; r > 0; r--)
                memcpy(map[r], map[r - 1], sizeof(map[0]));
            memset(map[0], 0, sizeof(map[0]));
            y++;
            lines++;
            score += 10;
        }
    }
}

void stepDown(void)
{
    if (canPlace(px, py + 1)) {
        py++;
    } else {
        lock();
        clearLines();
        spawn();
    }
}

void hardDrop(void)
{
    int dropped = 0;
    while (canPlace(px, py + 1)) { py++; dropped++; }
    score += dropped;
    lock();
    clearLines();
    spawn();
}

void tryMove(int dx) { if (canPlace(px + dx, py)) px += dx; }

/* ------------------------------------------------------------
 *  带墙踢的旋转（Wall Kick）
 * ------------------------------------------------------------
 *  旋转放不下时，依次尝试：原地 / 左1 / 右1 / 左2 / 右2 / 上1，
 *  哪个位置放得下就用哪个；全都不行才撤销。
 * ------------------------------------------------------------ */
void tryRotate(void)
{
    int old[4][2];
    memcpy(old, cells, sizeof(old));
    rotateCells();

    static const int kicks[5] = { 0, -1, 1, -2, 2 };

    for (int i = 0; i < 5; i++) {
        if (canPlace(px + kicks[i], py)) {
            px += kicks[i];
            return;
        }
    }
    if (canPlace(px, py - 1)) {   /* 贴地时往上抬一格 */
        py--;
        return;
    }
    memcpy(cells, old, sizeof(old));   /* 撤销 */
}

void resetGame(void)
{
    memset(map, 0, sizeof(map));
    score = 0; lines = 0; gameOver = 0; paused = 0;
    nextType = rand() % 7;
    spawn();
}

/* ============================================================
 *  输入层
 * ============================================================ */

static void quitGame(void)
{
    CLEAR();
    printf("\n   谢谢玩！\n\n   最终分数 : %d\n   消行数   : %d\n\n", score, lines);
    exit(0);
}

/* 执行一个动作（两个通道最终都走这里，逻辑只写一份） */
static void executeAction(int act)
{
    switch (act) {
        case ACT_LEFT:    if (!paused && !gameOver) tryMove(-1);   break;
        case ACT_RIGHT:   if (!paused && !gameOver) tryMove(1);    break;
        case ACT_DOWN:    if (!paused && !gameOver) stepDown();    break;
        case ACT_ROTATE:  if (!paused && !gameOver) tryRotate();   break;
        case ACT_DROP:    if (!paused && !gameOver) hardDrop();    break;
        case ACT_PAUSE:   if (!gameOver) paused = !paused;         break;
        case ACT_RESTART: if (gameOver) { CLEAR(); resetGame(); }  break;
        case ACT_QUIT:    quitGame();                              break;
    }
}

#ifdef _WIN32

/* ---------- 每个动作对应的虚拟键码（方向键 和 字母键都要认）---------- */
static const int VK_MAIN[ACT_COUNT] = {
    0, VK_LEFT, VK_RIGHT, VK_DOWN, VK_UP, VK_SPACE, 'P', 'Q', 'N'
};
static const int VK_ALT[ACT_COUNT] = {
    0, 'A', 'D', 'S', 'W', VK_SPACE, 'P', 'Q', 'N'
};

static int   prevHeld[ACT_COUNT];      /* 上一帧按住状态（边沿检测用） */
static DWORD downAt[ACT_COUNT];        /* 按下时刻（DAS 计时） */
static DWORD lastRepeat[ACT_COUNT];    /* 上次连发时刻 */

/* 查询某动作是否正被按住 */
static int held(int k)
{
    SHORT s1 = GetAsyncKeyState(VK_MAIN[k]);
    SHORT s2 = GetAsyncKeyState(VK_ALT[k]);
    return ((s1 & 0x8000) != 0) || ((s2 & 0x8000) != 0);
}

/* 从 conio 事件队列取一个动作；没有事件返回 ACT_NONE。
 * 三种格式都处理：
 *    224,xx   Windows 控制台方向键
 *    27,[,x   VT100 方向键（某些终端）
 *    单字符   字母 / 空格 */
static int nextEventAction(void)
{
    if (!_kbhit()) return ACT_NONE;

    int ch = _getch();

    if (ch == 224 || ch == 0) {
        int c2 = _getch();
        switch (c2) {
            case 72: return ACT_ROTATE;
            case 75: return ACT_LEFT;
            case 77: return ACT_RIGHT;
            case 80: return ACT_DOWN;
        }
        return ACT_NONE;
    }

    if (ch == 27) {
        if (!_kbhit()) return ACT_NONE;
        if (_getch() != '[') return ACT_NONE;
        switch (_getch()) {
            case 'A': return ACT_ROTATE;
            case 'B': return ACT_DOWN;
            case 'C': return ACT_RIGHT;
            case 'D': return ACT_LEFT;
        }
        return ACT_NONE;
    }

    switch (ch) {
        case 'a': case 'A': return ACT_LEFT;
        case 'd': case 'D': return ACT_RIGHT;
        case 's': case 'S': return ACT_DOWN;
        case 'w': case 'W': return ACT_ROTATE;
        case ' ':            return ACT_DROP;
        case 'p': case 'P': return ACT_PAUSE;
        case 'q': case 'Q': return ACT_QUIT;
        case 'n': case 'N': return ACT_RESTART;
    }
    return ACT_NONE;
}

/* 每帧调用：双通道取输入 */
static void handleInput(void)
{
    /* --- 通道 A：先把事件队列里的动作全部取出来（最多 16 条）---
     * 注意这里必须"取到队列真的空为止"，不能一遇到不认识的键就退出：
     * 否则没被消费的按键会一直堆在缓冲区里，
     * 等你退出游戏回到 cmd，它们会被一次性回显出来 —— 那就是"打字"的来源。 */
    int buf[16];
    int n = 0;
    while (_kbhit()) {
        int a = nextEventAction();
        if (a != ACT_NONE && n < 16) buf[n++] = a;
    }

    /* --- 通道 B：查询所有键当前是否被按住 --- */
    int cur[ACT_COUNT];
    int anyHeld = 0;
    for (int k = 1; k < ACT_COUNT; k++) {
        cur[k] = held(k);
        if (cur[k]) anyHeld = 1;
    }

    DWORD t = GetTickCount();

    if (anyHeld) {
        /* ========== 主通道：轮询（按住语义 + DAS 连发）========== */
        g_inputMode = "轮询";

        /* 先把"纯点按"补上：
         * 如果某个键的按下和松开都发生在一帧之内，
         * 轮询看不到它（查询时已经松开了），但事件队列里有记录。
         * 判据：事件里有这个动作，但此刻它并没有被按住。 */
        for (int i = 0; i < n; i++) {
            int a = buf[i];
            if (a > 0 && a < ACT_COUNT && !cur[a])
                executeAction(a);
        }

        for (int k = 1; k < ACT_COUNT; k++) {
            if (!cur[k]) continue;

            int isTrigger = (k == ACT_ROTATE || k == ACT_DROP ||
                             k == ACT_PAUSE  || k == ACT_QUIT || k == ACT_RESTART);

            if (isTrigger) {
                /* 触发型：只在"从松到按"的那一帧执行一次 */
                if (!prevHeld[k]) executeAction(k);
            } else {
                /* 连发型：刚按下立即动一格；按住够久就开始连发 */
                if (!prevHeld[k]) {
                    executeAction(k);
                    downAt[k]     = t;
                    lastRepeat[k] = t;
                } else if (t - downAt[k] >= DAS_DELAY &&
                           t - lastRepeat[k] >=
                               (DWORD)(k == ACT_DOWN ? SOFT_REPEAT : DAS_REPEAT)) {
                    executeAction(k);
                    lastRepeat[k] = t;
                }
            }
        }
    } else if (n > 0) {
        /* ========== 备用通道：事件队列（轮询不可用时靠它）========== */
        g_inputMode = "事件";
        for (int i = 0; i < n; i++) executeAction(buf[i]);
    }

    for (int k = 1; k < ACT_COUNT; k++) prevHeld[k] = cur[k];
}

#else   /* ============ Linux / macOS：只用事件通道 ============ */

static struct termios g_old;
static int g_raw = 0;

static void kbdInit(void)
{
    struct termios t;
    tcgetattr(0, &g_old);
    t = g_old;
    t.c_lflag &= ~(ICANON | ECHO);
    t.c_cc[VMIN] = 0;
    t.c_cc[VTIME] = 0;
    tcsetattr(0, TCSANOW, &t);
    g_raw = 1;
}

static void kbdRestore(void)
{
    if (g_raw) tcsetattr(0, TCSANOW, &g_old);
}

static int getByte(void)
{
    unsigned char c;
    int n = (int)read(0, &c, 1);
    return (n == 1) ? (int)c : -1;
}

static int nextEventAction(void)
{
    int ch = getByte();
    if (ch < 0) return ACT_NONE;

    if (ch == 27) {
        int a = getByte();
        if (a < 0) return ACT_NONE;
        if (a != '[') return ACT_NONE;
        switch (getByte()) {
            case 'A': return ACT_ROTATE;
            case 'B': return ACT_DOWN;
            case 'C': return ACT_RIGHT;
            case 'D': return ACT_LEFT;
        }
        return ACT_NONE;
    }

    switch (ch) {
        case 'a': case 'A': return ACT_LEFT;
        case 'd': case 'D': return ACT_RIGHT;
        case 's': case 'S': return ACT_DOWN;
        case 'w': case 'W': return ACT_ROTATE;
        case ' ':            return ACT_DROP;
        case 'p': case 'P': return ACT_PAUSE;
        case 'q': case 'Q': return ACT_QUIT;
        case 'n': case 'N': return ACT_RESTART;
    }
    return ACT_NONE;
}

static void handleInput(void)
{
    g_inputMode = "事件";
    for (;;) {
        int a = nextEventAction();
        if (a == ACT_NONE) break;
        executeAction(a);
    }
}

#endif /* _WIN32 */

/* ================= 入口 ================= */

int main(void)
{
    setupConsole();

#ifndef _WIN32
    kbdInit();
    atexit(kbdRestore);
#endif

    srand((unsigned)time(NULL));
    CLEAR();
    resetGame();

    long lastFall = nowMs();
    long lastFrameDraw = 0;

    while (1) {

        handleInput();

        /* ---- 自动下落（按 ms 计时，随消行数加速）---- */
        if (!paused && !gameOver) {
            int gravity = 650 - lines * 25;
            if (gravity < 120) gravity = 120;

            long t = nowMs();
            if (t - lastFall >= gravity) {
                lastFall = t;
                stepDown();
            }
        } else {
            lastFall = nowMs();
        }

        /* ---- 画面：每 2 帧重绘一次（约 30fps 显示，省 CPU 且不闪）---- */
        long t = nowMs();
        if (t - lastFrameDraw >= 33) {
            lastFrameDraw = t;
            draw();
        }

        SLEEP(FRAME_MS);
    }

    return 0;
}
