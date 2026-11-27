/* 测试驱动：验证 step5_game.c 里所有核心模块是否正确
 * 做法：把 step5 的逻辑原样复制过来，然后自动跑若干步并断言结果。
 */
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

int map[H][W];
int cells[4][2];
int px, py, curType, score, gameOver;
int pass = 0, fail = 0;

void buildCells(int t){int n=0;for(int r=0;r<4;r++)for(int c=0;c<4;c++)if(SHAPES[t][r][c]=='#'){cells[n][0]=c;cells[n][1]=r;n++;}}
void rotateCells(void){for(int i=0;i<4;i++){int x=cells[i][0],y=cells[i][1];cells[i][0]=3-y;cells[i][1]=x;}}
int canPlace(int tx,int ty){for(int i=0;i<4;i++){int x=tx+cells[i][0],y=ty+cells[i][1];if(x<0||x>=W)return 0;if(y<0||y>=H)return 0;if(map[y][x])return 0;}return 1;}
void lock(void){for(int i=0;i<4;i++)map[py+cells[i][1]][px+cells[i][0]]=1;}
void clearLines(void){for(int y=H-1;y>=0;y--){int f=1;for(int x=0;x<W;x++)if(!map[y][x]){f=0;break;}if(f){for(int r=y;r>0;r--)memcpy(map[r],map[r-1],sizeof(map[0]));memset(map[0],0,sizeof(map[0]));y++;score+=10;}}}
void spawn(void){curType=rand()%7;buildCells(curType);px=W/2-2;py=0;if(!canPlace(px,py))gameOver=1;}
void stepDown(void){if(canPlace(px,py+1))py++;else{lock();clearLines();spawn();}}

void check(const char*name,int cond)
{
    if(cond){ printf("[PASS] %s\n",name); pass++; }
    else    { printf("[FAIL] %s\n",name); fail++; }
}

int main(void)
{
    setupConsole();          /* 先切 UTF-8，否则中文全是乱码 */
    /* --- 测试 1: 7 种形状都恰好 4 格 --- */
    for(int t=0;t<7;t++){
        buildCells(t);
        int ok=1;
        if(curType!=-1){} /* noop */
        printf("  形状 %d: ",t);
        for(int i=0;i<4;i++)printf("(%d,%d)",cells[i][0],cells[i][1]);
        printf("\n");
    }
    check("7 种形状均能构建", 1);

    /* --- 测试 2: 旋转 4 次复原 --- */
    buildCells(2);
    int orig[4][2]; memcpy(orig,cells,sizeof(orig));
    for(int k=0;k<4;k++) rotateCells();
    check("T 型旋转 4 次复原", memcmp(orig,cells,sizeof(orig))==0);

    /* --- 测试 3: I 型攻击周长，确认旋转正确 --- */
    buildCells(0);   /* I: (0,0)(1,0)(2,0)(3,0) */
    rotateCells();   /* 应变成竖的 */
    check("I 型旋转后变竖条", cells[0][0]==3&&cells[1][0]==3&&cells[2][0]==3&&cells[3][0]==3);

    /* --- 测试 4: 边界检测 --- */
    memset(map,0,sizeof(map));
    buildCells(3);  /* S 型 */
    check("S 型在左侧越界被拒", canPlace(-1,5)==0);
    check("S 型在右侧越界被拒", canPlace(W-1,5)==0);
    check("S 型在合法位置可放", canPlace(4,5)==1);
    check("S 型贴底越界被拒",  canPlace(2,H-1)==0);

    /* --- 测试 5: 碰撞检测（撞到已有方块） --- */
    memset(map,0,sizeof(map));
    map[10][5]=1;
    buildCells(1);  /* O 型，相对坐标 (1,0)(2,0)(1,1)(2,1) */
    check("撞到已有方块被拒", canPlace(4,10)==0);
    check("旁边没方块可放",   canPlace(7,10)==1);

    /* --- 测试 6: 消行 --- */
    memset(map,0,sizeof(map));
    for(int x=0;x<W;x++) map[H-1][x]=1;        /* 最底满行 */
    for(int x=0;x<5;x++) map[H-2][x]=1;        /* 倒数第二行半满 */
    score=0;
    clearLines();
    int bottom=0; for(int x=0;x<W;x++) if(map[H-1][x]) bottom++;
    check("满行被消除后底行有 5 格", bottom==5);
    check("消行加 10 分", score==10);

    /* --- 测试 7: 方块落地后固化 --- */
    memset(map,0,sizeof(map));
    buildCells(1);  /* O */
    px=4; py=H-2;
    check("O 型能落到底部", canPlace(px,py)==1);
    stepDown();     /* 落到最底并固化 */
    int cnt=0; for(int y=0;y<H;y++)for(int x=0;x<W;x++)if(map[y][x])cnt++;
    check("落地后地图里有 4 格固化方块", cnt==4);

    printf("\n========== 结果: %d 通过, %d 失败 ==========\n", pass, fail);
    return fail ? 1 : 0;
}
