/* ============================================================
 * step5_game.c  ——  第 5 步：组装成一个"能玩"的俄罗斯方块
 * ============================================================
 * 前 4 步把零件都验证过了，这一步只是把它们拼起来：
 *
 *   step0  printf 画网格        ->  draw()
 *   step1  坐标 + 重画循环       ->  main() 里的大循环
 *   step2  地图 + 边框           ->  map[][] + draw()
 *   step3  方块 + canPlace()     ->  canPlace() / stamp()
 *   step4  多形状 + rotate()     ->  spawn() / tryRotate()
 *
 * 新增的两块逻辑（都是顺手的事）：
 *   lock()   落地后把方块"固化"进地图
 *   clearLines()  消行
 *
 * ---------------- 操作 ----------------
 *   A / 左方向键  : 左移
 *   D / 右方向键  : 右移
 *   S / 下方向键  : 加速下落
 *   W / 上方向键  : 旋转
 *   Q             : 退出
 * --------------------------------------
 *
 * 编译：build.bat step5_game.c
 * 运行：step5_game.exe
 * ============================================================ */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <conio.h>      /* _kbhit / _getch，Windows 专用 */
#include <windows.h>    /* Sleep */

/* ------------------------------------------------------------
 *  中文乱码修复
 * ------------------------------------------------------------
 *  源文件是 UTF-8，但 Windows 的 cmd 默认代码页是 936(GBK)，
 *  两者对不上号，中文就会显示成花屏。
 *  这里在程序启动时把控制台代码页切成 UTF-8(65001)。
 *  用 #ifdef 包起来，是为了让同一份代码在 Linux 上也能编过。
 * ------------------------------------------------------------ */
static void setupConsole(void)
{
#ifdef _WIN32
    SetConsoleOutputCP(65001);   /* 输出用 UTF-8 */
    SetConsoleCP(65001);         /* 输入用 UTF-8 */
#endif
}


#define W 10
#define H 20

/* ---------------- 7 种方块 ---------------- */
static const char *SHAPES[7][4] = {
    { "####", "....", "....", "...." },   /* I */
    { ".##.", ".##.", "....", "...." },   /* O */
    { "###.", ".#..", "....", "...." },   /* T */
    { ".##.", "##..", "....", "...." },   /* S */
    { "##..", ".##.", "....", "...." },   /* Z */
    { "#...", "###.", "....", "...." },   /* L */
    { "..#.", "###.", "....", "...." },   /* J */
};

/* ---------------- 全局状态 ---------------- */
int map[H][W];          /* 已固化的方块 */
int cells[4][2];        /* 当前方块 4 格的相对坐标 */
int px, py;             /* 当前方块原点 */
int curType;            /* 当前方块类型 */
int score;              /* 分数 */
int gameOver;           /* 结束标志 */

/* ---------------- 基础工具 ---------------- */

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

/* 尝试把方块放在 (tx,ty)，能不能放？ */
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

/* ---------------- 显示 ---------------- */

void draw(void)
{
    printf("\033[H");            /* 光标回左上角，不擦屏，避免闪烁 */

    /* 顶边 */
    printf("+");
    for (int x = 0; x < W; x++) printf("--");
    printf("+        分数: %d\n", score);

    for (int y = 0; y < H; y++) {
        printf("|");
        for (int x = 0; x < W; x++) {
            /* 先判断当前活动方块有没有盖住这一格 */
            int active = 0;
            for (int i = 0; i < 4; i++)
                if (px + cells[i][0] == x && py + cells[i][1] == y)
                    active = 1;

            if (active)          printf("[]");   /* 活动方块高亮 */
            else if (map[y][x])  printf("##");   /* 已固化的 */
            else                 printf(". ");
        }
        printf("|\n");
    }

    printf("+");
    for (int x = 0; x < W; x++) printf("--");
    printf("+\n");

    printf("控制: A左 D右 S下 W旋转 Q退出\n");
}

/* ---------------- 游戏逻辑 ---------------- */

/* 生成新方块 */
void spawn(void)
{
    curType = rand() % 7;
    buildCells(curType);
    px = W / 2 - 2;     /* 从中间偏左出生 */
    py = 0;

    /* 出生位置就被占了 -> 游戏结束 */
    if (!canPlace(px, py))
        gameOver = 1;
}

/* 把活动方块固化进地图 */
void lock(void)
{
    for (int i = 0; i < 4; i++)
        map[py + cells[i][1]][px + cells[i][0]] = 1;
}

/* 消行：从下往上扫，满行就删掉，上面的整体下移 */
void clearLines(void)
{
    for (int y = H - 1; y >= 0; y--) {
        int full = 1;
        for (int x = 0; x < W; x++)
            if (map[y][x] == 0) { full = 0; break; }

        if (full) {
            /* 把 y 以上的每一行都往下搬一行 */
            for (int r = y; r > 0; r--)
                memcpy(map[r], map[r - 1], sizeof(map[0]));
            memset(map[0], 0, sizeof(map[0]));

            y++;            /* 因为整体下移了，这一行要重新检查 */
            score += 10;
        }
    }
}

/* 尝试下落一格；下不去就固化、消行、出新块 */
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

/* 尝试左右移动 */
void tryMove(int dx)
{
    if (canPlace(px + dx, py))
        px += dx;
}

/* 尝试旋转：转完放不下就转回去（墙踢简化版） */
void tryRotate(void)
{
    int old[4][2];
    memcpy(old, cells, sizeof(old));

    rotateCells();

    if (!canPlace(px, py))
        memcpy(cells, old, sizeof(old));    /* 放不下 -> 撤销 */
}

/* ---------------- 入口 ---------------- */

int main(void)
{
    setupConsole();          /* 先切 UTF-8，否则中文全是乱码 */
    memset(map, 0, sizeof(map));
    srand(12345);           /* 固定种子，方便复现 */
    score = 0;
    gameOver = 0;

    printf("\033[2J");      /* 开局擦一次屏 */
    spawn();

    int fallTimer = 0;
    const int fallDelay = 12;    /* 每 12 个 tick 下落一格，可自己调 */

    while (!gameOver) {

        draw();

        /* --- 处理键盘 --- */
        if (_kbhit()) {
            int ch = _getch();
            /* 方向键是两字节，第一字节是 224，再读一次 */
            if (ch == 224) {
                ch = _getch();
                switch (ch) {
                    case 75: tryMove(-1); break;   /* 左 */
                    case 77: tryMove(1);  break;   /* 右 */
                    case 80: stepDown();  break;   /* 下 */
                    case 72: tryRotate(); break;   /* 上 */
                }
            } else {
                switch (ch) {
                    case 'a': case 'A': tryMove(-1); break;
                    case 'd': case 'D': tryMove(1);  break;
                    case 's': case 'S': stepDown();  break;
                    case 'w': case 'W': tryRotate(); break;
                    case 'q': case 'Q': gameOver = 1; break;
                }
            }
        }

        /* --- 自动下落 --- */
        if (++fallTimer >= fallDelay) {
            fallTimer = 0;
            stepDown();
        }

        Sleep(50);      /* 50ms 一帧 */
    }

    printf("\033[2J\033[H");
    printf("游戏结束！得分: %d\n", score);

    return 0;
}
