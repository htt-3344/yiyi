/* ============================================================
 *  tetris.c  ——  俄罗斯方块 · 最简完整版
 * ============================================================
 *  这是最终成品。功能与 step5_game.c 一致，但：
 *    - 打印了注释，方便对照 steps/ 目录里的分步版本
 *    - 方块带颜色（ANSI 转义），好看一点点
 *    - 加了"下一个方块"预览和等级加速
 *
 *  ------------------------------------------------------------
 *  操作：  A / ←   左移
 *          D / →   右移
 *          S / ↓   软降（加速下落）
 *          W / ↑   旋转
 *          空格    硬降（直接落到底）
 *          Q       退出
 *  ------------------------------------------------------------
 *
 *  编译（在 steps 目录）:  build.bat
 *  非 Windows 平台:        gcc tetris.c -o tetris  然后 ./tetris
 * ============================================================ */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
  #include <conio.h>
  #include <windows.h>
  #define SLEEP(ms)  Sleep(ms)
  #define CLEAR()    printf("\033[2J\033[H")
#else
  #include <unistd.h>
  #include <termios.h>
  #include <fcntl.h>
  #define SLEEP(ms)  usleep((ms) * 1000)
  #define CLEAR()    printf("\033[2J\033[H")
#endif

/* ------------------------------------------------------------
 *  中文乱码的根本原因
 * ------------------------------------------------------------
 *  源文件是 UTF-8 编码，但 Windows 的 cmd 默认代码页是 936(GBK)。
 *  程序把 UTF-8 字节直接吐给 GBK 终端，双方对不上号，就花屏了。
 *
 *  解决办法：程序一启动就把终端代码页切成 UTF-8(65001)，
 *  让"我发的"和"终端认的"用同一套编码。
 *
 *  SetConsoleOutputCP / SetConsoleCP 是 Windows 提供的 API，
 *  只影响当前这个控制台窗口，不改系统设置，退出即恢复。
 * ------------------------------------------------------------ */
static void setupConsole(void)
{
#ifdef _WIN32
    SetConsoleOutputCP(65001);   /* 输出用 UTF-8 */
    SetConsoleCP(65001);         /* 输入用 UTF-8 */
#endif
}

/* ================= 常量 ================= */

#define W 10        /* 井宽 */
#define H 20        /* 井高 */

/* 7 种方块，每种用 4x4 的字符方阵描述 */
static const char *SHAPES[7][4] = {
    { "####", "....", "....", "...." },   /* I */
    { ".##.", ".##.", "....", "...." },   /* O */
    { "###.", ".#..", "....", "...." },   /* T */
    { ".##.", "##..", "....", "...." },   /* S */
    { "##..", ".##.", "....", "...." },   /* Z */
    { "#...", "###.", "....", "...." },   /* L */
    { "..#.", "###.", "....", "...." },   /* J */
};

/* 每种方块的颜色（ANSI 前景色） */
static const char *COLORS[7] = {
    "\033[96m",   /* I 亮青 */
    "\033[93m",   /* O 亮黄 */
    "\033[95m",   /* T 亮紫 */
    "\033[92m",   /* S 亮绿 */
    "\033[91m",   /* Z 亮红 */
    "\033[33m",   /* L 黄 */
    "\033[94m",   /* J 亮蓝 */
};
#define RESET "\033[0m"

/* ================= 全局状态 ================= */

int  map[H][W];         /* 已固化的方块：0=空，否则是颜色索引+1 */
int  cells[4][2];       /* 当前方块 4 格的相对坐标 */
int  px, py;            /* 当前方块原点 */
int  curType;           /* 当前方块类型 0..6 */
int  nextType;          /* 下一个方块类型 */
int  score;             /* 分数 */
int  lines;             /* 已消行数 */
int  gameOver;          /* 结束标志 */

/* ================= 方块操作 ================= */

/* 从字符方阵里解析出 4 个小格的相对坐标 */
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

/* 顺时针旋转 90 度。绕 4x4 方阵中心：(x,y) -> (3-y, x) */
void rotateCells(void)
{
    for (int i = 0; i < 4; i++) {
        int x = cells[i][0], y = cells[i][1];
        cells[i][0] = 3 - y;
        cells[i][1] = x;
    }
}

/* 能不能把当前方块放在 (tx, ty)？ */
int canPlace(int tx, int ty)
{
    for (int i = 0; i < 4; i++) {
        int x = tx + cells[i][0];
        int y = ty + cells[i][1];
        if (x < 0 || x >= W)  return 0;   /* 左右出界 */
        if (y < 0 || y >= H)  return 0;   /* 上下出界 */
        if (map[y][x] != 0)   return 0;   /* 撞到已固化的方块 */
    }
    return 1;
}

/* ================= 显示 ================= */

/* 画一个小方块（带颜色） */
static void block(int colorIdx)
{
    printf("%s[]" RESET, COLORS[colorIdx]);
}

void draw(void)
{
    printf("\033[H");     /* 光标回左上角，不擦屏（避免闪烁） */

    /* 顶边 + 分数 */
    printf("+");
    for (int x = 0; x < W; x++) printf("--");
    printf("+   分数 %-5d 消行 %-3d\n", score, lines);

    for (int y = 0; y < H; y++) {
        printf("|");
        for (int x = 0; x < W; x++) {

            /* 当前活动方块是否盖住这一格？ */
            int active = -1;
            for (int i = 0; i < 4; i++)
                if (px + cells[i][0] == x && py + cells[i][1] == y)
                    active = i;

            if (active >= 0)          block(curType);       /* 活动方块 */
            else if (map[y][x])       block(map[y][x] - 1);  /* 已固化的 */
            else                      printf("  ");          /* 空地 */
        }
        printf("|\n");
    }

    /* 底边 */
    printf("+");
    for (int x = 0; x < W; x++) printf("--");
    printf("+\n");

    /* 侧边信息 */
    printf("  下一个: ");
    for (int r = 0; r < 2; r++) {
        for (int c = 0; c < 4; c++) {
            if (SHAPES[nextType][r][c] == '#') block(nextType);
            else                               printf("  ");
        }
        if (r == 0) printf("      等级 %d", 1 + lines / 5);
        printf("\n           ");
    }
    printf("\n");

    printf("  A/← 左  D/→ 右  W/↑ 旋转  S/↓ 下落  空格 速降  Q 退出\n");
}

/* ================= 游戏逻辑 ================= */

/* 生成新方块；如果出生位置就被占，游戏结束 */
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

/* 把活动方块固化进地图。+1 是因为 0 表示空地 */
void lock(void)
{
    for (int i = 0; i < 4; i++)
        map[py + cells[i][1]][px + cells[i][0]] = curType + 1;
}

/* 消行：从下往上扫，满行就删掉，上面的整体下移 */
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

            y++;              /* 整体下移了，这一行要重新看 */
            lines++;
            score += 10;
        }
    }
}

/* 下落一格；下不去就固化、消行、出新块 */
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

/* 硬降：一直落到底 */
void hardDrop(void)
{
    int dropped = 0;
    while (canPlace(px, py + 1)) { py++; dropped++; }
    score += dropped;          /* 速降给点奖励分 */
    lock();
    clearLines();
    spawn();
}

void tryMove(int dx) { if (canPlace(px + dx, py)) px += dx; }

/* 旋转；转完放不下就撤销（简化版"墙踢"） */
void tryRotate(void)
{
    int old[4][2];
    memcpy(old, cells, sizeof(old));
    rotateCells();
    if (!canPlace(px, py))
        memcpy(cells, old, sizeof(old));
}

/* ================= 键盘 ================= */

#ifdef _WIN32

/* 返回 0 表示没按键；否则返回一个"动作码" */
enum { ACT_NONE, ACT_LEFT, ACT_RIGHT, ACT_DOWN, ACT_ROTATE, ACT_DROP, ACT_QUIT };

int readKey(void)
{
    if (!_kbhit()) return ACT_NONE;

    int ch = _getch();
    if (ch == 224) {                 /* 方向键前缀 */
        ch = _getch();
        switch (ch) {
            case 75: return ACT_LEFT;
            case 77: return ACT_RIGHT;
            case 80: return ACT_DOWN;
            case 72: return ACT_ROTATE;
        }
        return ACT_NONE;
    }
    switch (ch) {
        case 'a': case 'A': return ACT_LEFT;
        case 'd': case 'D': return ACT_RIGHT;
        case 's': case 'S': return ACT_DOWN;
        case 'w': case 'W': return ACT_ROTATE;
        case ' ':            return ACT_DROP;
        case 'q': case 'Q': return ACT_QUIT;
    }
    return ACT_NONE;
}

#else   /* Linux / macOS：用 termios 做非阻塞读取 */

static struct termios g_old;
static int g_raw = 0;

void kbdInit(void)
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

void kbdRestore(void)
{
    if (g_raw) tcsetattr(0, TCSANOW, &g_old);
}

int readKey(void)
{
    char buf[8];
    int n = read(0, buf, sizeof(buf));
    if (n <= 0) return ACT_NONE;

    if (buf[0] == 27 && n >= 3) {     /* ESC [ x 方向键 */
        switch (buf[2]) {
            case 'D': return ACT_LEFT;
            case 'C': return ACT_RIGHT;
            case 'B': return ACT_DOWN;
            case 'A': return ACT_ROTATE;
        }
        return ACT_NONE;
    }
    switch (buf[0]) {
        case 'a': case 'A': return ACT_LEFT;
        case 'd': case 'D': return ACT_RIGHT;
        case 's': case 'S': return ACT_DOWN;
        case 'w': case 'W': return ACT_ROTATE;
        case ' ':            return ACT_DROP;
        case 'q': case 'Q': return ACT_QUIT;
    }
    return ACT_NONE;
}

#endif

/* ================= 入口 ================= */

int main(void)
{
    setupConsole();          /* 先切 UTF-8，否则中文全是乱码 */

    memset(map, 0, sizeof(map));
    srand((unsigned)time(NULL) ? (unsigned)time(NULL) : 12345);

    score = 0; lines = 0; gameOver = 0;
    nextType = rand() % 7;

#ifndef _WIN32
    kbdInit();
    atexit(kbdRestore);
#endif

    CLEAR();

    spawn();      /* 生成第一个方块 */

    int fallTimer = 0;

    while (!gameOver) {

        draw();

        /* --- 键盘 --- */
        switch (readKey()) {
            case ACT_LEFT:   tryMove(-1);      break;
            case ACT_RIGHT:  tryMove(1);       break;
            case ACT_DOWN:   stepDown(); fallTimer = 0; break;
            case ACT_ROTATE: tryRotate();      break;
            case ACT_DROP:   hardDrop(); fallTimer = 0; break;
            case ACT_QUIT:   gameOver = 1;     break;
        }

        /* --- 自动下落：等级越高越快 --- */
        int delay = 12 - lines / 5;     /* 每消 5 行快一档 */
        if (delay < 3) delay = 3;

        if (++fallTimer >= delay) {
            fallTimer = 0;
            stepDown();
        }

        SLEEP(40);
    }

    CLEAR();
    printf("\n   游戏结束！\n\n");
    printf("   最终分数 : %d\n", score);
    printf("   消行数   : %d\n\n", lines);

    return 0;
}
