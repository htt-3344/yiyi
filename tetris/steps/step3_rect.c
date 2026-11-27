/* ============================================================
 * step3_rect.c  ——  第 3 步：一个真正的方块 + 边界检查
 * ============================================================
 * 前面方块只有 1 格。真实的俄罗斯方块每块有 4 格。
 * 这里先用手工写死的 4 个格子来代表一个方块。
 *
 * 关键概念：每一个小格都记录"相对方块原点的偏移"
 *     方块有一个原点 (px, py)
 *     每一小格相对原点的位置存在 cells[4][2] 里
 *     那么这一小格的绝对坐标 = (px + cells[i][0], py + cells[i][1])
 *
 * 边界检查 canPlace()：
 *     对 4 个小格逐个判断，只要有一个越界，整个方块就不能放在这里。
 *
 * 编译：build.bat step3_rect.c
 * ============================================================ */

#include <stdio.h>
#include <string.h>     /* 用 memset */

/* ------------------------------------------------------------
 *  中文乱码修复
 * ------------------------------------------------------------
 *  源文件是 UTF-8，但 Windows 的 cmd 默认代码页是 936(GBK)，
 *  两者对不上号，中文就会显示成花屏。
 *  这里在程序启动时把控制台代码页切成 UTF-8(65001)。
 *  用 #ifdef 包起来，是为了让同一份代码在 Linux 上也能编过。
 * ------------------------------------------------------------ */
#ifdef _WIN32
  #include <windows.h>
#endif

static void setupConsole(void)
{
#ifdef _WIN32
    SetConsoleOutputCP(65001);   /* 输出用 UTF-8 */
    SetConsoleCP(65001);         /* 输入用 UTF-8 */
#endif
}


#define W 10
#define H 20

int map[H][W];

/* ---- 方块定义：T 字形，4 个小格的相对坐标 {dx, dy} ---- */
/* # 形方块：左上角是 (0,0)
 *      X .
 *      X X
 */
static const int shape[4][2] = {
    {0, 0},
    {0, 1},
    {1, 1},
    {1, 2},
};

/* 检查"把方块放在 (px,py)"是否合法 */
int canPlace(int px, int py)
{
    for (int i = 0; i < 4; i++) {
        int x = px + shape[i][0];
        int y = py + shape[i][1];

        if (x < 0 || x >= W) return 0;   /* 左右越界 */
        if (y < 0 || y >= H) return 0;   /* 上下越界 */
        if (map[y][x] != 0)  return 0;   /* 撞到已有方块 */
    }
    return 1;
}

/* 把方块"刻"进地图（0=擦掉，1=画上） */
void stamp(int px, int py, int value)
{
    for (int i = 0; i < 4; i++) {
        int x = px + shape[i][0];
        int y = py + shape[i][1];
        map[y][x] = value;
    }
}

void draw(void)
{
    printf("+");
    for (int x = 0; x < W; x++) printf("--");
    printf("+\n");

    for (int y = 0; y < H; y++) {
        printf("|");
        for (int x = 0; x < W; x++)
            printf(map[y][x] ? "[]" : ". ");
        printf("|\n");
    }

    printf("+");
    for (int x = 0; x < W; x++) printf("--");
    printf("+\n");
}

int main(void)
{
    setupConsole();          /* 先切 UTF-8，否则中文全是乱码 */
    memset(map, 0, sizeof(map));

    int px = 3, py = 0;

    printf("=== 情况 1: 初始位置 (px=3, py=0) ===\n");
    printf("canPlace = %d  (1=能放, 0=不能放)\n\n", canPlace(px, py));
    stamp(px, py, 1);
    draw();

    /* 手动试试往左挪到 px=-1，应当越界 */
    stamp(px, py, 0);              /* 先擦掉旧的 */
    printf("\n=== 情况 2: 往左挪到 px=-1（应当越界）===\n");
    printf("canPlace(-1, 0) = %d\n", canPlace(-1, 0));

    printf("\n=== 情况 3: 往下挪到最底 py=18（应当越界）===\n");
    printf("canPlace(3, 18) = %d\n", canPlace(3, 18));

    printf("\n=== 情况 4: 挪到右下角附近 (px=8, py=17) ===\n");
    printf("canPlace(8, 17) = %d\n\n", canPlace(8, 17));
    stamp(8, 17, 1);
    draw();

    return 0;
}
