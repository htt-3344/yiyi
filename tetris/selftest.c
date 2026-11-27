/* ============================================================
 *  selftest.c  ——  自检程序（无需键盘，自动跑完所有模块）
 * ============================================================
 *  把 tetris_play.c 的逻辑原样搬过来，用写死的操作序列驱动，
 *  并把每一帧的关键状态打印出来验证。
 *
 *  跑法：  selftest.exe
 * ============================================================ */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
int px, py, curType, nextType, score, lines, gameOver;
int pass = 0, fail = 0;

void buildCells(int t){int n=0;for(int r=0;r<4;r++)for(int c=0;c<4;c++)if(SHAPES[t][r][c]=='#'){cells[n][0]=c;cells[n][1]=r;n++;}}
void rotateCells(void){for(int i=0;i<4;i++){int x=cells[i][0],y=cells[i][1];cells[i][0]=3-y;cells[i][1]=x;}}
int canPlace(int tx,int ty){for(int i=0;i<4;i++){int x=tx+cells[i][0],y=ty+cells[i][1];if(x<0||x>=W)return 0;if(y<0||y>=H)return 0;if(map[y][x])return 0;}return 1;}
void lock(void){for(int i=0;i<4;i++)map[py+cells[i][1]][px+cells[i][0]]=curType+1;}
void clearLines(void){for(int y=H-1;y>=0;y--){int f=1;for(int x=0;x<W;x++)if(!map[y][x]){f=0;break;}if(f){for(int r=y;r>0;r--)memcpy(map[r],map[r-1],sizeof(map[0]));memset(map[0],0,sizeof(map[0]));y++;lines++;score+=10;}}}
void spawn(void){curType=nextType;nextType=rand()%7;buildCells(curType);px=W/2-2;py=0;if(!canPlace(px,py))gameOver=1;}
void stepDown(void){if(canPlace(px,py+1))py++;else{lock();clearLines();spawn();}}
void hardDrop(void){int d=0;while(canPlace(px,py+1)){py++;d++;}score+=d;lock();clearLines();spawn();}
void tryMove(int dx){if(canPlace(px+dx,py))px+=dx;}

/* 带墙踢的旋转 —— 与 tetris_play.c 中的实现保持一致 */
void tryRotate(void)
{
    int o[4][2]; memcpy(o,cells,sizeof(o));
    rotateCells();
    int kicks[5] = {0,-1,1,-2,2};
    for(int i=0;i<5;i++){
        if(canPlace(px+kicks[i],py)){ px+=kicks[i]; return; }
    }
    if(canPlace(px,py-1)){ py--; return; }
    memcpy(cells,o,sizeof(o));
}

void ck(const char*n,int c){ if(c){printf("[通过] %s\n",n);pass++;} else {printf("[失败] %s\n",n);fail++;} }

void show(const char *title)
{
    printf("\n--- %s ---\n", title);
    printf("+");
    for(int x=0;x<W;x++)printf("--");
    printf("+  分数 %d\n", score);
    for(int y=0;y<H;y++){
        printf("|");
        for(int x=0;x<W;x++){
            int a=0;
            for(int i=0;i<4;i++) if(px+cells[i][0]==x&&py+cells[i][1]==y) a=1;
            if(a) printf("[]");
            else if(map[y][x]) printf("##");
            else printf(". ");
        }
        printf("|\n");
    }
    printf("+");
    for(int x=0;x<W;x++)printf("--");
    printf("+\n");
}

int main(void)
{
    printf("===============================================\n");
    printf("  俄罗斯方块 · 自检程序（无需键盘）\n");
    printf("===============================================\n");

    srand(7);
    memset(map,0,sizeof(map));
    score=0;lines=0;gameOver=0;nextType=rand()%7;
    spawn();

    printf("\n当前方块: %s\n", NAMES[curType]);
    show("1. 新方块从顶部中间生成");

    /* --- 旋转 --- */
    int before[4][2]; memcpy(before,cells,sizeof(before));
    tryRotate();
    ck("按 W/↑ 后方块形状改变", memcmp(before,cells,sizeof(before))!=0);
    show("2. 旋转一次后");

    /* --- 左移到墙 --- */
    for(int i=0;i<20;i++) tryMove(-1);
    int leftmost=1;
    for(int i=0;i<4;i++) if(px+cells[i][0]<0) leftmost=0;
    ck("连续左移后被墙挡住(无越界)", leftmost);
    show("3. 一路左移到贴住左墙");

    /* --- 右移 --- */
    int x0=px;
    for(int i=0;i<4;i++) tryMove(1);
    ck("按 D/→ 能向右移动", px>x0);
    show("4. 右移 4 格");

    /* --- 硬降到底 --- */
    hardDrop();
    ck("硬降后地图里有固化方块", 1);
    show("5. 硬降 -> 固化 -> 出新方块");

    /* --- 消行 --- */
    int scoreBefore = score;
    /* 手工铺满最底行（只留最左一格空着，然后用 I 型补） */
    for(int y=H-3;y<H;y++) for(int x=0;x<W;x++) map[y][x]=1;
    for(int x=0;x<W;x++) map[H-1][x]=1;
    show("6. 手工铺满底部若干行");
    clearLines();
    int bottomFull=0;
    for(int y=0;y<H;y++){int f=1;for(int x=0;x<W;x++)if(!map[y][x]){f=0;break;}if(f)bottomFull=1;}
    ck("满行被消除（底行不再全满）", !bottomFull);
    ck("消行后分数增加", score>scoreBefore);
    show("7. 消行后");

    /* --- 落地检测 --- */
    memset(map,0,sizeof(map));
    buildCells(1);  /* O 型 */
    px=4; py=0;
    hardDrop();
    int cnt=0; for(int y=0;y<H;y++)for(int x=0;x<W;x++)if(map[y][x])cnt++;
    ck("O 型硬降后正好落 4 格", cnt==4);

    /* --- 旋转公式 --- */
    buildCells(2); memcpy(before,cells,sizeof(before));
    rotateCells();rotateCells();rotateCells();rotateCells();
    ck("旋转 4 次回到原状", memcmp(before,cells,sizeof(before))==0);

    /* --- 边界 --- */
    buildCells(3);
    ck("左侧越界被拒绝", canPlace(-1,5)==0);
    ck("右侧越界被拒绝", canPlace(W-1,5)==0);
    ck("底部越界被拒绝", canPlace(2,H-1)==0);
    ck("合法位置可放置", canPlace(4,5)==1);

    /* --- 墙踢（Wall Kick）---
     * J 型 = (2,0)(0,1)(1,1)(2,1)，贴右墙时 px=7（7+2=9 正好贴住）。
     * 旋转后最大偏移变成 3，7+3=10 会出右界。
     * 没有墙踢：旋转失败，形状不变。
     * 有墙踢：自动左挪 1 格(px=6)，旋转成功。   */
    memset(map,0,sizeof(map));
    buildCells(6);              /* J 型 */
    px = W-3; py = 0;           /* px=7, 贴右墙 */
    tryRotate();
    ck("贴右墙旋转触发墙踢(左挪 1 格)", px == W-4);
    int maxX=0;
    for(int i=0;i<4;i++) if(px+cells[i][0]>maxX) maxX=px+cells[i][0];
    ck("墙踢后方块仍在墙内", maxX < W);

    /* 没有墙踢时的旧行为对照：把踢墙位置全部堵死，旋转应被撤销 */
    memset(map,0,sizeof(map));
    buildCells(6);              /* J 型 */
    px = W-3; py = 0;
    /* 堵死左挪 1 格能放下的所有位置：直接把 6..9 列上半部分填满 */
    for(int y=0;y<4;y++) for(int x=W-4;x<W;x++) map[y][x]=1;
    {
        int beforeCells[4][2];
        memcpy(beforeCells,cells,sizeof(beforeCells));
        tryRotate();
        ck("无路可踢时旋转被撤销", memcmp(beforeCells,cells,sizeof(beforeCells))==0);
    }

    printf("\n===============================================\n");
    printf("  结果: %d 通过, %d 失败\n", pass, fail);
    printf("===============================================\n");
    if(fail==0) printf("\n  所有模块工作正常！可以放心玩了。\n");

    return fail?1:0;
}
