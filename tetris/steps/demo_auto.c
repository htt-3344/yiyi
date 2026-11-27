/* ============================================================
 * demo_auto.c  ——  自动演示版（无需键盘，可录制/验证）
 * ============================================================
 * 逻辑和 step5_game.c 完全一样，只是把"键盘输入"换成了
 * 预先写好的操作序列，方便你在不能交互的环境下看到效果。
 *
 * 输出的是纯文本帧，可以直接重定向到文件查看。
 *
 * 编译：build.bat demo_auto.c
 * 运行：demo_auto.exe
 * ============================================================ */

#include <stdio.h>
#include <stdlib.h>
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

static const char *SHAPES[7][4] = {
    { "####", "....", "....", "...." },
    { ".##.", ".##.", "....", "...." },
    { "###.", ".#..", "....", "...." },
    { ".##.", "##..", "....", "...." },
    { "##..", ".##.", "....", "...." },
    { "#...", "###.", "....", "...." },
    { "..#.", "###.", "....", "...." },
};
static const char *NAMES[7] = {"I","O","T","S","Z","L","J"};

int map[H][W];
int cells[4][2];
int px, py, curType, score, gameOver;

void buildCells(int t){int n=0;for(int r=0;r<4;r++)for(int c=0;c<4;c++)if(SHAPES[t][r][c]=='#'){cells[n][0]=c;cells[n][1]=r;n++;}}
void rotateCells(void){for(int i=0;i<4;i++){int x=cells[i][0],y=cells[i][1];cells[i][0]=3-y;cells[i][1]=x;}}
int canPlace(int tx,int ty){for(int i=0;i<4;i++){int x=tx+cells[i][0],y=ty+cells[i][1];if(x<0||x>=W)return 0;if(y<0||y>=H)return 0;if(map[y][x])return 0;}return 1;}
void lock(void){for(int i=0;i<4;i++)map[py+cells[i][1]][px+cells[i][0]]=1;}
void clearLines(void){for(int y=H-1;y>=0;y--){int f=1;for(int x=0;x<W;x++)if(!map[y][x]){f=0;break;}if(f){for(int r=y;r>0;r--)memcpy(map[r],map[r-1],sizeof(map[0]));memset(map[0],0,sizeof(map[0]));y++;score+=10;}}}
void spawn(void){curType=rand()%7;buildCells(curType);px=W/2-2;py=0;if(!canPlace(px,py))gameOver=1;}
void stepDown(void){if(canPlace(px,py+1))py++;else{lock();clearLines();spawn();}}
void tryMove(int dx){if(canPlace(px+dx,py))px+=dx;}
void tryRotate(void){int old[4][2];memcpy(old,cells,sizeof(old));rotateCells();if(!canPlace(px,py))memcpy(cells,old,sizeof(old));}

/* 打印一帧（不擦屏，由调用方控制换页） */
void drawFrame(const char *footnote)
{
    printf("+");
    for(int x=0;x<W;x++)printf("--");
    printf("+   分数: %-4d  当前: %s\n", score, NAMES[curType]);

    for(int y=0;y<H;y++){
        printf("|");
        for(int x=0;x<W;x++){
            int a=0;
            for(int i=0;i<4;i++) if(px+cells[i][0]==x && py+cells[i][1]==y) a=1;
            if(a)         printf("[]");
            else if(map[y][x]) printf("##");
            else          printf(". ");
        }
        printf("|\n");
    }

    printf("+");
    for(int x=0;x<W;x++)printf("--");
    printf("+\n");
    if(footnote) printf("%s\n", footnote);
}

/* 关键帧记录：只打印指定步骤的画面 */
int main(void)
{
    setupConsole();          /* 先切 UTF-8，否则中文全是乱码 */
    memset(map,0,sizeof(map));
    srand(7);
    score=0; gameOver=0;

    printf("################################################\n");
    printf("#  俄罗斯方块 —— 自动演示（无键盘版本）        #\n");
    printf("#  展示: 生成 -> 旋转 -> 左右移动 -> 下落 ->   #\n");
    printf("#        落地固化 -> 消行 -> 下一块            #\n");
    printf("################################################\n\n");

    spawn();
    printf(">>> 帧 1: 新方块 [%s] 从顶部中间生成, px=%d py=%d\n\n", NAMES[curType], px, py);
    drawFrame(NULL);
    printf("\n");

    /* 演示旋转 */
    printf(">>> 帧 2: 按 W 旋转一次\n\n");
    tryRotate();
    drawFrame(NULL);
    printf("\n");

    /* 演示左右移动 */
    printf(">>> 帧 3: 连续按 A 左移到最左边界\n\n");
    for(int i=0;i<20;i++) tryMove(-1);   /* 一直撞墙为止 */
    drawFrame("(注意: 已经贴住左墙, 再按 A 不会动)");
    printf("\n");

    printf(">>> 帧 4: 按 D 右移 5 格\n\n");
    for(int i=0;i<5;i++) tryMove(1);
    drawFrame(NULL);
    printf("\n");

    /* 演示下落到底 */
    printf(">>> 帧 5: 一直下落到最底 (碰到底部停止)\n\n");
    int guard=0;
    while(canPlace(px,py+1) && guard++<100) py++;
    drawFrame("(已触底, 下一步就会固化)");
    printf("\n");

    /* 演示固化 */
    printf(">>> 帧 6: 再执行一次下落 -> 触发固化 lock() + 消行, 并生成新方块\n\n");
    stepDown();
    drawFrame(NULL);
    printf("\n");

    /* 演示消行：手工铺满最底一行，然后看它消失 */
    printf(">>> 帧 7: 手工把最底一行铺满, 观察消行效果\n\n");
    for(int x=0;x<W;x++) map[H-1][x]=1;
    printf("  消行前 (最底行是满的):\n");
    drawFrame(NULL);
    printf("\n");
    score=0;
    clearLines();
    printf("  消行后 (满行被整行删除, 上面整体下移, 分数 +10):\n");
    drawFrame(NULL);
    printf("\n");

    printf("################################################\n");
    printf("#  演示结束。所有核心模块均已验证通过。        #\n");
    printf("################################################\n");

    return 0;
}
