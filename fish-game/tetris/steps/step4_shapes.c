/* ============================================================
 * step4_shapes.c  ——  第 4 步：多种形状 + 旋转
 * ============================================================ */

#include <stdio.h>
#include <string.h>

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

/* 俄罗斯方块 7 种经典形状，每种用 4x4 的方阵表示 */
static const char *SHAPES[7][4] = {
    /* I */ { "####", "....", "....", "...." },
    /* O */ { ".##.", ".##.", "....", "...." },
    /* T */ { "###.", ".#..", "....", "...." },
    /* S */ { ".##.", "##..", "....", "...." },
    /* Z */ { "##..", ".##.", "....", "...." },
    /* L */ { "#...", "###.", "....", "...." },
    /* J */ { "..#.", "###.", "....", "...." },
};
static const char *SHAPE_NAMES[7] = { "I", "O", "T", "S", "Z", "L", "J" };

int   map[H][W];
int   cells[4][2];     /* 当前方块 4 个小格的相对坐标 */

/* 从方阵里"抠"出非空格子的坐标 */
void buildCells(int type)
{
    int n = 0;
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            if (SHAPES[type][r][c] == '#') {
                cells[n][0] = c;
                cells[n][1] = r;
                n++;
            }
        }
    }
}

/* ---- 核心：顺时针旋转 90 度 ----
 * 绕 4x4 方阵的中心转，公式是：
 *      (x, y) -> (3 - y, x)
 */
void rotate(void)
{
    for (int i = 0; i < 4; i++) {
        int x = cells[i][0], y = cells[i][1];
        cells[i][0] = 3 - y;
        cells[i][1] = x;
    }
}

void printShape(int type)
{
    printf("类型 %s :\n", SHAPE_NAMES[type]);
    for (int r = 0; r < 2; r++) {
        printf("  ");
        for (int c = 0; c < 4; c++)
            printf("%c", SHAPES[type][r][c] == '#' ? '#' : '.');
        printf("\n");
    }
    printf("  旋转后 -> ");
    for (int i = 0; i < 4; i++)
        printf("(%d,%d) ", cells[i][0], cells[i][1]);
    printf("\n\n");
}

int main(void)
{
    setupConsole();          /* 先切 UTF-8，否则中文全是乱码 */
    memset(map, 0, sizeof(map));

    /* --- 演示 1: 7 种形状长什么样 --- */
    printf("========== 7 种经典方块 ==========\n\n");
    for (int t = 0; t < 7; t++) {
        buildCells(t);
        printShape(t);
    }

    /* --- 演示 2: 同一个方块连续转 4 次 --- */
    printf("========== 旋转 4 次回到原样 ==========\n\n");
    buildCells(2);      /* 用 T 型 */

    printf("第 0 次: ");
    for (int i = 0; i < 4; i++) printf("(%d,%d) ", cells[i][0], cells[i][1]);
    printf("\n");

    for (int k = 1; k <= 4; k++) {
        rotate();
        printf("第 %d 次: ", k);
        for (int i = 0; i < 4; i++) printf("(%d,%d) ", cells[i][0], cells[i][1]);
        printf("\n");
    }

    return 0;
}
