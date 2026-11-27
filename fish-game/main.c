/* ============================================================================
 *  大鱼吃小鱼 (Fish Eat Fish) —— Windows 控制台小游戏
 * ----------------------------------------------------------------------------
 *  编译（二选一）：
 *      MSVC : cl /utf-8 /O2 main.c
 *      MinGW: gcc -std=c11 -O2 main.c -o fish.exe
 *  运行：在 Windows Terminal / cmd 窗口里直接运行生成的 exe
 * ----------------------------------------------------------------------------
 *  玩法：
 *      ↑ ↓ ← → 或 W A S D  控制大鱼移动
 *      P        暂停 / 继续
 *      R        游戏结束后重新开始
 *      ESC      退出
 *      吃到比自己小的鱼 -> 尺寸 +1、分数增加；撞到不小于自己的鱼 -> 游戏结束
 * ----------------------------------------------------------------------------
 *  画面：
 *      三档鱼身（小鱼 1 行 / 中鱼 3 行 / 大鱼 5 行）+ 摆尾动画，
 *      海底只有鱼：随机上浮的气泡，吃鱼时原地炸开小点。
 * ----------------------------------------------------------------------------
 *  技术要点（对应需求）：
 *      1. 关闭输入回显：改控制台输入模式，去掉 ENABLE_ECHO_INPUT / ENABLE_LINE_INPUT，
 *         并且全程不调用 ReadConsole / ReadFile，只用 ReadConsoleInput 读"按键事件"，
 *         所以按键永远不会在控制台里刷出字符。
 *      2. 无闪烁：用 CHAR_INFO 帧缓冲画好一整屏，再用一次 WriteConsoleOutputW
 *         整体贴到屏幕上（双缓冲）。
 *      3. 只依赖 windows.h + C 标准库，没有任何第三方图形库。
 * ==========================================================================*/

#define _WIN32_WINNT 0x0600          /* 需要 GetTickCount64 等 API */
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <time.h>

/* ============================== 参数配置 ============================== */

#define MAX_FISH      8      /* 场上同时存在的小鱼条数 */
#define TICK_MS       50     /* 逻辑帧间隔（毫秒），越小鱼游得越快 */
#define START_SIZE    4      /* 大鱼初始尺寸 */
#define MAX_SIZE      16     /* 大鱼尺寸上限（再大就只加分不加长了） */
#define MAX_FISH_SIZE 12     /* 小鱼尺寸上限 */

/* 配色（只改前景色，背景保持控制台默认的黑色）
 * 玩家柔和黄、小鱼亮绿、危险亮红、气泡浅青、特效暖黄 */
#define C_BORDER   (FOREGROUND_GREEN | FOREGROUND_BLUE  | FOREGROUND_INTENSITY) /* 青：边框（保持原样） */
#define C_HUD      (FOREGROUND_RED   | FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY) /* 白：文字 */
#define C_PLAYER   (FOREGROUND_RED   | FOREGROUND_GREEN)                       /* 柔和黄：玩家大鱼 */
#define C_SAFE     (FOREGROUND_GREEN | FOREGROUND_INTENSITY)                    /* 亮绿：能吃的鱼 */
#define C_SAFE_DIM (FOREGROUND_GREEN)                                           /* 暗绿：最小的鱼 */
#define C_DANGER   (FOREGROUND_RED   | FOREGROUND_INTENSITY)                    /* 亮红：危险的鱼 */
#define C_BUBBLE   (FOREGROUND_GREEN | FOREGROUND_BLUE  | FOREGROUND_INTENSITY) /* 浅青：气泡 */
#define C_SPARK    (FOREGROUND_RED   | FOREGROUND_GREEN | FOREGROUND_INTENSITY) /* 暖黄：吃鱼特效 */
#define C_SPARK_DIM (FOREGROUND_RED  | FOREGROUND_GREEN)                        /* 暗黄：特效余烬 */

/* ============================== 数据结构 ============================== */

/* 一条小鱼 */
typedef struct {
    int x, y;      /* 鱼身中心在"场地内部坐标系"里的位置（左上角为 0,0） */
    int dir;       /* 游动方向：+1 向右，-1 向左 */
    int size;      /* 体型：1 ~ MAX_FISH_SIZE */
    int kind;      /* 品种：小丑鱼 / 剑鱼 / 河豚 / 鲨鱼 / 带鱼 */
    int speed;     /* 每移动一格需要经过多少个逻辑帧（越大越慢） */
    int timer;     /* 帧计时器，配合 speed 实现速度差异 */
    int alive;     /* 是否在场上 */
} Fish;

/* 大鱼（玩家） */
typedef struct {
    int x, y;      /* 鱼身中心位置 */
    int dir;       /* 朝向：+1 向右，-1 向左（只影响画法） */
    int size;      /* 体型：越大游得越"长" */
    int score;     /* 分数 */
    int eaten;     /* 已吃条数 */
} Player;

/* ============================== 鱼的品种 ============================== */

/* 每个品种的剪影都不一样：尾巴、身体花纹、嘴巴、鱼鳍各有各的写法 */
enum {
    KIND_CLOWN = 0,   /* 小丑鱼：鳞片身体 + 背鳍腹鳍，最常见 */
    KIND_SWORD,       /* 剑鱼：光滑细长，尖嘴，游得最快 */
    KIND_PUFFER,      /* 河豚：圆鼓鼓一身小刺，慢吞吞 */
    KIND_SHARK,       /* 鲨鱼：深色厚身，高高的背鳍 */
    KIND_EEL,         /* 带鱼：一条波浪，又细又长 */
    KIND_PLAYER,      /* 玩家大鱼（不在随机池里） */
    KIND_COUNT
};

/* 一个品种的字符画配方：身体填充字符 + 上下鱼鳍
 * 尾巴统一是 "><"（摆动时变成 ">>"），眼睛 NPC 用 o、玩家用 O */
typedef struct {
    wchar_t        body;     /* 身体填充字符 */
    const wchar_t *fin_top;  /* 背鳍，L"" 表示这个品种没有 */
    const wchar_t *fin_bot;  /* 腹鳍 */
} KindArt;

static const KindArt g_kind_art[KIND_COUNT] = {
    /* 小丑鱼 */ { L'(', L"/^\\",   L"\\/"   },
    /* 剑鱼   */ { L'=', L"",       L""      },
    /* 河豚   */ { L'O', L"\\|/",   L"/|\\"  },
    /* 鲨鱼   */ { L'#', L"/\\/\\", L"\\/"   },
    /* 带鱼   */ { L'~', L"",       L""      },
    /* 玩家   */ { L'(', L"/\\/\\", L"\\/\\/" }
};

/* ============================== 全局状态 ============================== */

static HANDLE  g_out = INVALID_HANDLE_VALUE;   /* 标准输出句柄 */
static HANDLE  g_in  = INVALID_HANDLE_VALUE;   /* 标准输入句柄 */

static DWORD   g_saved_in_mode = 0;            /* 原始输入模式，退出时还原 */
static int     g_have_saved_mode = 0;
static CONSOLE_CURSOR_INFO g_saved_cursor;     /* 原始光标信息，退出时还原 */
static int     g_have_saved_cursor = 0;

static CHAR_INFO *g_buf = NULL;                /* 帧缓冲（双缓冲用） */
static int g_w = 0, g_h = 0;                   /* 当前窗口宽高（字符数） */
static int g_ox = 0, g_oy = 0;                 /* 窗口左上角在屏幕缓冲区里的坐标 */
static int g_fw = 0, g_fh = 0;                 /* 场地内部宽高 */

static Player g_player;                        /* 玩家 */
static Fish   g_fish[MAX_FISH];                /* 小鱼数组 */

static int g_running  = 1;   /* 0 = 退出程序 */
static int g_paused   = 0;   /* 1 = 暂停中 */
static int g_gameover = 0;   /* 1 = 游戏已结束 */
static int g_dirty    = 1;   /* 1 = 需要重绘 */
static int g_tick     = 0;   /* 逻辑帧计数，用来做尾巴摆动等动画 */

/* ============================== 海底氛围 ============================== */

#define MAX_BUBBLES 40    /* 同时上浮的气泡上限 */
#define MAX_SPARKS  48    /* 吃鱼特效的小点上限 */

typedef struct {
    float   x, y;         /* 位置（用浮点，气泡上升才够细腻） */
    float   vy;           /* 上升速度：每帧多少格 */
    wchar_t ch;           /* 画成 o 还是 O */
    int     alive;
} Bubble;

typedef struct {
    float x, y;           /* 当前位置 */
    float vx, vy;         /* 速度 */
    int   life;           /* 剩余帧数，<=0 表示空闲 */
    int   life0;          /* 初始帧数，用来算闪烁节奏 */
} Spark;

static Bubble g_bub[MAX_BUBBLES];
static Spark  g_spark[MAX_SPARKS];

/* 下面几个函数定义在绘制区，但逻辑区要先用，这里先声明一下 */
static void effects_update(void);
static void sparks_burst(int cx, int cy);

/* ============================== 小工具 ============================== */

static int clamp_int(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

/* ---------------------------- 鱼的字符图案 ----------------------------
 * 鱼按体型分三档，长相不一样，隔着屏幕也能一眼分出大小：
 *   小鱼（1~3）  1 行：            ><(((o>
 *   中鱼（4~7）  3 行：背鳍 + 鱼身 + 腹鳍
 *   大鱼（8+ ）  5 行：在大鱼身上再加背脊线 `___/  \___` 和腹线 `---\  /---`，
 *                     身体更厚、鳍更长，看起来是有分量的大家伙
 * 尾巴在游动时会轻微开合（"><" <-> ">>"），像真的在摆尾。
 * 渲染、碰撞、边界全部走 fish_metrics，三者尺寸永远一致。
 * ------------------------------------------------------------------- */

#define SPRITE_MAX_W 30   /* 图案最大宽度（玩家体型上限 16 -> 22 列） */
#define SPRITE_ROWS  5    /* 图案最多占 5 行：鳍 / 背线 / 鱼身 / 腹线 / 鳍 */

/* 体型 -> 档位：0 小鱼 / 1 中鱼 / 2 大鱼 */
static int fish_tier(int size)
{
    if (size <= 3) return 0;
    if (size <= 7) return 1;
    return 2;
}

/* 体型 -> 图案宽高（w 为字宽，h 为行数：1 / 3 / 5）
 * 越大的鱼画得越宽，档位越高行数越多，纵向也跟着"长大" */
static void fish_metrics(int size, int kind, int *w, int *h)
{
    int t, width;

    (void)kind;                             /* 宽度只看体型，品种只改花纹 */
    if (size < 1) size = 1;
    t = fish_tier(size);

    width = size + 4 + t;                   /* 尾巴 + 身体 + 眼睛 + 嘴 (+ 大鱼的轮廓) */
    if (width > SPRITE_MAX_W) width = SPRITE_MAX_W;

    *w = width;
    *h = (t == 0) ? 1 : (t == 1 ? 3 : 5);
}

/* 一条鱼占用的矩形，碰撞判定和边界裁剪都用它 */
static void sprite_box(int cx, int cy, int size, int kind,
                       int *x0, int *y0, int *x1, int *y1)
{
    int w, h;

    fish_metrics(size, kind, &w, &h);
    *x0 = cx - w / 2;
    *x1 = *x0 + w - 1;
    *y0 = cy - (h - 1) / 2;
    *y1 = *y0 + h - 1;
}

/* ============================== 帧缓冲操作 ============================== */

/* 往屏幕坐标 (x,y) 写一个字符；超出窗口自动丢弃 */
static void screen_put(int x, int y, wchar_t ch, WORD attr)
{
    CHAR_INFO *cell;
    if (!g_buf) return;
    if (x < 0 || x >= g_w || y < 0 || y >= g_h) return;
    cell = &g_buf[y * g_w + x];
    cell->Char.UnicodeChar = ch;
    cell->Attributes      = attr;
}

/* 往"场地内部坐标"写字符；(0,0) 对应屏幕上的第一个场地格 */
static void field_put(int fx, int fy, wchar_t ch, WORD attr)
{
    if (fx < 0 || fx >= g_fw || fy < 0 || fy >= g_fh) return;
    screen_put(fx + 1, fy + 2, ch, attr);   /* 左留 1 列边框，上留 1 行 HUD + 1 行边框 */
}

/* 把窗口尺寸同步到程序内部变量；窗口被拉伸/缩小后会自动重建帧缓冲 */
static void screen_sync(void)
{
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    int w = 80, h = 25, ox = 0, oy = 0;

    if (GetConsoleScreenBufferInfo(g_out, &csbi)) {
        w  = csbi.srWindow.Right  - csbi.srWindow.Left + 1;
        h  = csbi.srWindow.Bottom - csbi.srWindow.Top  + 1;
        ox = csbi.srWindow.Left;
        oy = csbi.srWindow.Top;
    }
    if (w < 1) w = 1;
    if (h < 1) h = 1;

    g_ox = ox;
    g_oy = oy;
    g_fw = w - 2;    /* 左右各一列边框 */
    g_fh = h - 4;    /* 顶部 HUD 1 行 + 上下边框 2 行 + 底部提示 1 行 */

    if (w != g_w || h != g_h || g_buf == NULL) {
        CHAR_INFO *nb = (CHAR_INFO *)realloc(g_buf, sizeof(CHAR_INFO) * (size_t)w * (size_t)h);
        if (!nb) return;                 /* 内存不足：保留旧缓冲，不至于崩溃 */
        g_buf = nb;
        g_w = w;
        g_h = h;
        g_dirty = 1;
    }
}

/* 把整块帧缓冲一次性贴到控制台（关键：一帧只写一次，画面不闪） */
static void screen_flush(void)
{
    SMALL_RECT region;
    COORD     buf_size;
    COORD     buf_origin;

    if (!g_buf) return;

    buf_size.X   = (SHORT)g_w;
    buf_size.Y   = (SHORT)g_h;
    buf_origin.X = 0;
    buf_origin.Y = 0;

    region.Left   = (SHORT)g_ox;
    region.Top    = (SHORT)g_oy;
    region.Right  = (SHORT)(g_ox + g_w - 1);
    region.Bottom = (SHORT)(g_oy + g_h - 1);

    WriteConsoleOutputW(g_out, g_buf, buf_size, buf_origin, &region);
}

/* ============================== 控制台初始化 / 还原 ============================== */

static void console_init(void)
{
    g_out = GetStdHandle(STD_OUTPUT_HANDLE);
    g_in  = GetStdHandle(STD_INPUT_HANDLE);

    /* --- 需求重点：关闭输入回显 ---
     * ENABLE_ECHO_INPUT  : 关掉，输入不再回显到屏幕
     * ENABLE_LINE_INPUT  : 关掉，不必等回车，一个一个按键立刻可读
     * ENABLE_PROCESSED_INPUT : 关掉，Ctrl+C 不再直接杀进程（统一由 ESC 退出）
     * ENABLE_QUICK_EDIT_MODE : 关掉，避免鼠标点一下控制台就把程序"卡住"（选中状态）
     * 注意：改快速编辑模式前必须先置上 ENABLE_EXTENDED_FLAGS。            */
    if (GetConsoleMode(g_in, &g_saved_in_mode)) {
        DWORD mode = g_saved_in_mode;
        mode &= ~(ENABLE_ECHO_INPUT | ENABLE_LINE_INPUT | ENABLE_PROCESSED_INPUT);
        mode |=  ENABLE_EXTENDED_FLAGS;
        mode &= ~ENABLE_QUICK_EDIT_MODE;
        SetConsoleMode(g_in, mode);
        g_have_saved_mode = 1;
    }

    /* 隐藏光标，画面更干净 */
    if (GetConsoleCursorInfo(g_out, &g_saved_cursor)) {
        CONSOLE_CURSOR_INFO ci = g_saved_cursor;
        ci.bVisible = FALSE;
        SetConsoleCursorInfo(g_out, &ci);
        g_have_saved_cursor = 1;
    }

    SetConsoleTitleW(L"Fish Eat Fish - C Console Game");
}

static void console_restore(void)
{
    DWORD written = 0;
    COORD home = { 0, 0 };

    if (g_have_saved_mode)   SetConsoleMode(g_in, g_saved_in_mode);
    if (g_have_saved_cursor) SetConsoleCursorInfo(g_out, &g_saved_cursor);

    /* 退出时清屏并把光标放回左上角，控制台不会留下残影 */
    if (g_buf && g_w > 0 && g_h > 0) {
        FillConsoleOutputCharacterW(g_out, L' ', (DWORD)(g_w * g_h), home, &written);
        FillConsoleOutputAttribute(g_out, C_HUD, (DWORD)(g_w * g_h), home, &written);
    }
    SetConsoleCursorPosition(g_out, home);
}

/* ============================== 游戏逻辑 ============================== */

/* 把一条鱼的中心点夹在场地内，保证整条鱼（含鱼鳍）不会压到边框 */
static void clamp_body(int *x, int *y, int size, int kind)
{
    int w, h;

    fish_metrics(size, kind, &w, &h);
    *x = clamp_int(*x, w / 2, g_fw - 1 - w / 2);
    *y = clamp_int(*y, (h - 1) / 2, g_fh - 1 - (h - 1) / 2);
}

/* 生成/重置一条小鱼 */
static void fish_spawn(Fish *f)
{
    int max_size = g_player.size + 2;      /* 越大只的玩家会遇到越大的鱼，难度递增 */
    int i;

    if (max_size > MAX_FISH_SIZE) max_size = MAX_FISH_SIZE;
    if (max_size < 4)             max_size = 4;

    f->size  = 1 + rand() % max_size;
    f->kind  = rand() % KIND_PLAYER;       /* 随机一个品种（不含玩家） */
    f->dir   = (rand() % 2) ? 1 : -1;
    f->alive = 1;

    /* 不同品种游速不同：剑鱼最快，河豚最慢 */
    switch (f->kind) {
    case KIND_SWORD:  f->speed = 2 + rand() % 2; break;
    case KIND_PUFFER: f->speed = 4 + rand() % 3; break;
    case KIND_SHARK:  f->speed = 3 + rand() % 3; break;
    default:          f->speed = 2 + rand() % 4; break;
    }
    f->timer = rand() % f->speed;

    /* 随机位置，但要避开大鱼身边，防止一出生就撞上 */
    for (i = 0; i < 30; i++) {
        int fx0, fy0, fx1, fy1, px0, py0, px1, py1;

        f->x = rand() % (g_fw > 0 ? g_fw : 1);
        f->y = rand() % (g_fh > 0 ? g_fh : 1);
        clamp_body(&f->x, &f->y, f->size, f->kind);

        sprite_box(f->x, f->y, f->size, f->kind, &fx0, &fy0, &fx1, &fy1);
        sprite_box(g_player.x, g_player.y, g_player.size, KIND_PLAYER, &px0, &py0, &px1, &py1);
        if (fy1 < py0 || py1 < fy0) break;                  /* 不同行，直接放行 */
        if (fx1 < px0 - 8 || px1 < fx0 - 8) break;          /* 同一行但离得够远 */
    }
}

/* 重开一局 */
static void game_reset(void)
{
    int i;

    g_player.size  = START_SIZE;
    g_player.dir   = 1;
    g_player.score = 0;
    g_player.eaten = 0;
    g_player.x     = g_fw / 2;
    g_player.y     = g_fh / 2;
    clamp_body(&g_player.x, &g_player.y, g_player.size, KIND_PLAYER);

    for (i = 0; i < MAX_FISH; i++) fish_spawn(&g_fish[i]);

    /* 气泡与特效全部重新开始 */
    for (i = 0; i < MAX_BUBBLES; i++) g_bub[i].alive = 0;
    for (i = 0; i < MAX_SPARKS; i++)  g_spark[i].life = 0;

    g_paused   = 0;
    g_gameover = 0;
    g_dirty    = 1;
}

/* 两个矩形是否相交（鱼有 1 / 3 / 5 行高，所以按矩形判定） */
static int rect_hit(int ax0, int ay0, int ax1, int ay1,
                    int bx0, int by0, int bx1, int by1)
{
    if (ax1 < bx0 || bx1 < ax0) return 0;
    if (ay1 < by0 || by1 < ay0) return 0;
    return 1;
}

/* 碰撞判定：能吃掉就长大加分，吃不掉就结束 */
static void check_collision(void)
{
    int i;

    for (i = 0; i < MAX_FISH; i++) {
        Fish *f = &g_fish[i];
        int fx0, fy0, fx1, fy1, px0, py0, px1, py1;

        if (!f->alive) continue;

        sprite_box(f->x, f->y, f->size, f->kind, &fx0, &fy0, &fx1, &fy1);
        sprite_box(g_player.x, g_player.y, g_player.size, KIND_PLAYER, &px0, &py0, &px1, &py1);
        if (!rect_hit(fx0, fy0, fx1, fy1, px0, py0, px1, py1)) continue;

        if (f->size < g_player.size) {
            /* 吃掉：原地炸开小点，然后加分 + 长大，再换一条新鱼 */
            sparks_burst(f->x, f->y);
            g_player.score += f->size * 10;
            g_player.eaten++;
            if (g_player.size < MAX_SIZE) g_player.size++;
            clamp_body(&g_player.x, &g_player.y, g_player.size, KIND_PLAYER);
            fish_spawn(f);
            g_dirty = 1;
        } else {
            /* 体型 >= 自己的鱼都吃不动，撞上就结束 */
            g_gameover = 1;
            g_dirty    = 1;
            return;
        }
    }
}

/* 一个逻辑帧：小鱼游动 + 碰撞检测 */
static void update(void)
{
    int i;

    if (g_paused || g_gameover) return;
    if (g_fw < 10 || g_fh < 4)  return;    /* 窗口太小，先不跑逻辑 */

    effects_update();                      /* 气泡上浮、特效推进、尾巴摆动计时 */

    for (i = 0; i < MAX_FISH; i++) {
        Fish *f = &g_fish[i];
        int sw, sh, half;

        if (!f->alive) continue;

        /* 速度慢的鱼隔几帧才动一次，形成快慢差别 */
        if (++f->timer < f->speed) continue;
        f->timer = 0;

        fish_metrics(f->size, f->kind, &sw, &sh);
        half = sw / 2;

        /* 水平游动，撞到左右墙就掉头 */
        f->x += f->dir;
        if (f->x <= half) {
            f->x = half;
            f->dir = 1;
        } else if (f->x >= g_fw - 1 - half) {
            f->x = g_fw - 1 - half;
            f->dir = -1;
        }

        /* 偶尔上下漂一格，让鱼群看起来更"活" */
        if (rand() % 10 == 0) {
            int top = (sh - 1) / 2;
            int ny  = f->y + ((rand() % 2) ? 1 : -1);
            if (ny >= top && ny <= g_fh - 1 - top) f->y = ny;
        }
    }

    check_collision();
}

/* ============================== 绘制 ============================== */

/* 一条鱼的图案（先画成右游，再整体镜像成左游） */
typedef struct {
    int w, h;                                /* 实际占用的宽高 */
    wchar_t row[SPRITE_ROWS][SPRITE_MAX_W];  /* 每行一张字符画，空位填空格 */
} Sprite;

/* 镜像一个字符：左游的鱼就是把右游的鱼翻过来 */
static wchar_t mirror_char(wchar_t c)
{
    switch (c) {
    case L'<':  return L'>';
    case L'>':  return L'<';
    case L'(':  return L')';
    case L')':  return L'(';
    case L'/':  return L'\\';
    case L'\\': return L'/';
    default:    return c;
    }
}

/* 把一段图案从 (row, x) 开始摆进 sprite，超出宽度的部分直接丢掉 */
static void sprite_put_run(Sprite *s, int row, int x, const wchar_t *str)
{
    int i;
    if (!str) return;
    for (i = 0; str[i] != L'\0'; i++) {
        int px = x + i;
        if (px < 0 || px >= s->w) continue;
        s->row[row][px] = str[i];
    }
}

/* 生成鱼的字符图案
 *   t=0 小鱼：单行     ><(((o>
 *   t=1 中鱼：3 行     背鳍 / 鱼身 / 腹鳍
 *   t=2 大鱼：5 行     背鳍 / 背脊线 / 鱼身 / 腹线 / 腹鳍
 * flick 为 1 时尾巴闭合一下（"><" -> ">>"），游动时就有摆尾的感觉 */
static void sprite_build(Sprite *s, int size, int kind, int dir, int flick)
{
    const KindArt *art = &g_kind_art[kind];
    wchar_t eye = (kind == KIND_PLAYER) ? L'O' : L'o';
    int t, i, brow, fin_x, r, c;

    fish_metrics(size, kind, &s->w, &s->h);
    t = fish_tier(size);

    for (r = 0; r < SPRITE_ROWS; r++)
        for (c = 0; c < SPRITE_MAX_W; c++) s->row[r][c] = L' ';

    if (t == 0) {
        /* 小鱼：单行，一条细细的身子，尾巴一摆就是整条鱼在抖 */
        s->row[0][0] = L'>';
        s->row[0][1] = flick ? L'>' : L'<';
        for (i = 2; i < s->w - 3; i++) s->row[0][i] = art->body;
        s->row[0][s->w - 3] = eye;              /* 眼睛贴近鱼头 */
        s->row[0][s->w - 2] = L')';             /* 收一下口鼻 */
        s->row[0][s->w - 1] = L'>';
    } else {
        /* 鱼身：尾巴 "><" + 身体 + 眼睛 + 收窄的鱼头 + 鱼嘴 ">" */
        brow = (t == 1) ? 1 : 2;
        for (i = 2; i < s->w - 3; i++) s->row[brow][i] = art->body;
        s->row[brow][0] = L'>';
        s->row[brow][1] = flick ? L'>' : L'<';
        s->row[brow][s->w - 3] = eye;
        s->row[brow][s->w - 2] = L')';
        s->row[brow][s->w - 1] = L'>';

        /* 背鳍位置：中鱼居中，大鱼靠后一点，给背脊线留出长度 */
        fin_x = (t == 1) ? (s->w / 2 - 1) : 5;
        if (fin_x < 3)        fin_x = 3;
        if (fin_x > s->w - 6) fin_x = s->w - 6;

        if (t == 1) {
            /* 中鱼：上下各一片鱼鳍 */
            sprite_put_run(s, 0, fin_x, art->fin_top);
            sprite_put_run(s, 2, fin_x, art->fin_bot);
        } else {
            /* 大鱼：背脊线 ___/  \___ 与腹线 ---\  /---，鳍从缺口里长出来 */
            for (i = 2; i <= fin_x; i++)        s->row[1][i] = L'_';
            s->row[1][fin_x + 1]                = L'/';
            s->row[1][fin_x + 4]                = L'\\';
            for (i = fin_x + 5; i < s->w - 1; i++) s->row[1][i] = L'_';

            for (i = 2; i <= fin_x; i++)        s->row[3][i] = L'-';
            s->row[3][fin_x + 1]                = L'\\';
            s->row[3][fin_x + 4]                = L'/';
            for (i = fin_x + 5; i < s->w - 1; i++) s->row[3][i] = L'-';

            sprite_put_run(s, 0, fin_x + 1, art->fin_top);
            sprite_put_run(s, 4, fin_x + 1, art->fin_bot);
        }
    }

    /* 向左游：每一行左右翻转 */
    if (dir < 0) {
        for (r = 0; r < SPRITE_ROWS; r++) {
            for (c = 0; c < s->w / 2; c++) {
                wchar_t t2 = s->row[r][c];
                s->row[r][c] = mirror_char(s->row[r][s->w - 1 - c]);
                s->row[r][s->w - 1 - c] = mirror_char(t2);
            }
            if (s->w & 1) s->row[r][s->w / 2] = mirror_char(s->row[r][s->w / 2]);
        }
    }
}

/* 画一条鱼；空格跳过不画，避免把相邻的鱼擦掉 */
static void draw_sprite(int cx, int cy, int size, int kind, int dir, WORD attr)
{
    Sprite s;
    int x0, y0, c, r, flick;

    /* 摆尾相位按位置错开，一群鱼不会整齐划一地一起抖 */
    flick = (((g_tick / 4) + cx) & 1);
    sprite_build(&s, size, kind, dir, flick);

    x0 = cx - s.w / 2;
    y0 = cy - (s.h - 1) / 2;
    for (r = 0; r < s.h; r++)
        for (c = 0; c < s.w; c++)
            if (s.row[r][c] != L' ')
                field_put(x0 + c, y0 + r, s.row[r][c], attr);
}

/* 按危险程度给颜色：能吃的绿、危险的红、玩家黄 */
static WORD fish_color(int size)
{
    if (size >= g_player.size) return C_DANGER;
    return (size <= 2) ? C_SAFE_DIM : C_SAFE;
}

/* ============================== 气泡 / 特效 ============================== */

/* 冒一个新气泡：从水底随机位置出发 */
static void bubble_spawn(void)
{
    int i;

    for (i = 0; i < MAX_BUBBLES; i++) {
        if (g_bub[i].alive) continue;
        g_bub[i].alive = 1;
        g_bub[i].x     = 1.0f + (float)(rand() % (g_fw > 2 ? g_fw - 2 : 1));
        g_bub[i].y     = (float)(g_fh - 1 + rand() % 3);
        g_bub[i].vy    = 0.10f + (float)(rand() % 8) * 0.02f;  /* 0.10~0.24 格/帧 */
        g_bub[i].ch    = (rand() % 6 == 0) ? L'O' : L'o';
        return;
    }
}

/* 气泡上浮：一路轻轻晃，碰到顶部就消失 */
static void bubbles_update(void)
{
    int i;

    if (g_fw > 3 && rand() % 100 < 6) bubble_spawn();    /* 稀稀落落地冒才自然 */

    for (i = 0; i < MAX_BUBBLES; i++) {
        if (!g_bub[i].alive) continue;
        g_bub[i].y -= g_bub[i].vy;
        g_bub[i].x += (float)((rand() % 5) - 2) * 0.05f;
        if (g_bub[i].x < 0.0f)              g_bub[i].x = 0.0f;
        if (g_bub[i].x > (float)(g_fw - 1)) g_bub[i].x = (float)(g_fw - 1);
        if (g_bub[i].y < 0.0f) g_bub[i].alive = 0;        /* 到顶，消失 */
    }
}

static void bubbles_draw(void)
{
    int i;

    for (i = 0; i < MAX_BUBBLES; i++) {
        if (!g_bub[i].alive) continue;
        field_put((int)g_bub[i].x, (int)g_bub[i].y, g_bub[i].ch, C_BUBBLE);
    }
}

/* 吃掉一条鱼：在原来的位置炸开几个小点 */
static void sparks_burst(int cx, int cy)
{
    int i, n = 7;

    for (i = 0; i < MAX_SPARKS && n > 0; i++) {
        if (g_spark[i].life > 0) continue;
        g_spark[i].x     = (float)cx;
        g_spark[i].y     = (float)cy;
        g_spark[i].vx    = (float)((rand() % 7) - 3) * 0.30f;
        g_spark[i].vy    = (float)((rand() % 5) - 2) * 0.25f;
        g_spark[i].life0 = 8 + rand() % 5;
        g_spark[i].life  = g_spark[i].life0;
        n--;
    }
}

static void sparks_update(void)
{
    int i;

    for (i = 0; i < MAX_SPARKS; i++) {
        if (g_spark[i].life <= 0) continue;
        g_spark[i].x  += g_spark[i].vx;
        g_spark[i].y  += g_spark[i].vy;
        g_spark[i].vy += 0.03f;              /* 稍微往下坠，像碎屑 */
        g_spark[i].life--;
    }
}

/* 小点越来越小、越来越暗：* -> + -> . */
static void sparks_draw(void)
{
    int i;

    for (i = 0; i < MAX_SPARKS; i++) {
        int k;
        if (g_spark[i].life <= 0) continue;
        k = g_spark[i].life * 3 / (g_spark[i].life0 > 0 ? g_spark[i].life0 : 1);
        field_put((int)g_spark[i].x, (int)g_spark[i].y,
                  (k >= 2) ? L'*' : (k == 1 ? L'+' : L'.'),
                  (k >= 1) ? C_SPARK : C_SPARK_DIM);
    }
}

/* 所有动态特效推进一帧（暂停时整体冻结） */
static void effects_update(void)
{
    bubbles_update();
    sparks_update();
    g_tick++;
}

/* 在屏幕坐标画一串文字 */
static void draw_text(int x, int y, const wchar_t *s, WORD attr)
{
    int i;
    for (i = 0; s[i] != L'\0'; i++) screen_put(x + i, y, s[i], attr);
}

/* 在指定矩形里居中画一串文字 */
static void draw_text_center(int x, int y, int w, const wchar_t *s, WORD attr)
{
    int len = (int)wcslen(s);
    draw_text(x + (w - len) / 2, y, s, attr);
}

/* 画一个矩形框（会先把框内清空，用来盖住下面的鱼） */
static void draw_box(int x, int y, int w, int h, WORD attr)
{
    int i, j;
    for (j = 0; j < h; j++) {
        for (i = 0; i < w; i++) {
            wchar_t ch = L' ';
            if (i == 0 || i == w - 1)      ch = (j == 0 || j == h - 1) ? L'+' : L'|';
            else if (j == 0 || j == h - 1) ch = L'-';
            screen_put(x + i, y + j, ch, attr);
        }
    }
}

/* 场地边框 */
static void draw_border(void)
{
    int x, y;
    for (x = 0; x < g_w; x++) {
        screen_put(x, 1,         L'-', C_BORDER);
        screen_put(x, g_h - 2,   L'-', C_BORDER);
    }
    for (y = 1; y <= g_h - 2; y++) {
        screen_put(0,         y, L'|', C_BORDER);
        screen_put(g_w - 1,   y, L'|', C_BORDER);
    }
    screen_put(0,       1,       L'+', C_BORDER);
    screen_put(g_w - 1, 1,       L'+', C_BORDER);
    screen_put(0,       g_h - 2, L'+', C_BORDER);
    screen_put(g_w - 1, g_h - 2, L'+', C_BORDER);
}

/* 顶部状态栏：实时分数 + 大鱼尺寸 */
static void draw_hud(void)
{
    wchar_t line[128];
    swprintf(line, 128,
             L" FISH EAT FISH    SCORE %05d    SIZE %d/%d    EATEN %d ",
             g_player.score, g_player.size, MAX_SIZE, g_player.eaten);
    draw_text(0, 0, line, C_HUD);
}

/* 底部操作提示 */
static void draw_hint(void)
{
    draw_text(1, g_h - 1, L"WASD / ARROWS move    P pause    R restart    ESC quit", C_BORDER);
}

/* 暂停提示框 */
static void draw_pause_box(void)
{
    int bw = 30, bh = 6;
    int x = (g_w - bw) / 2, y = (g_h - bh) / 2;

    draw_box(x, y, bw, bh, C_BORDER);
    draw_text_center(x, y + 2, bw, L"P A U S E D", C_HUD);
    draw_text_center(x, y + 4, bw, L"P to resume / ESC to quit", C_BORDER);
}

/* 游戏结束提示框 */
static void draw_over_box(void)
{
    int bw = 36, bh = 7;
    int x = (g_w - bw) / 2, y = (g_h - bh) / 2;
    wchar_t line[64];

    draw_box(x, y, bw, bh, C_DANGER);
    draw_text_center(x, y + 1, bw, L"G A M E   O V E R", C_DANGER);
    swprintf(line, 64, L"SCORE %d    SIZE %d", g_player.score, g_player.size);
    draw_text_center(x, y + 3, bw, line, C_HUD);
    draw_text_center(x, y + 5, bw, L"R restart / ESC quit", C_HUD);
}

/* 渲染一整帧 */
static void render(void)
{
    int i;

    screen_sync();
    if (!g_buf) return;

    /* 1. 清屏（整块缓冲填空格） */
    for (i = 0; i < g_w * g_h; i++) {
        g_buf[i].Char.UnicodeChar = L' ';
        g_buf[i].Attributes       = C_HUD;
    }

    /* 2. 窗口太小就只提示 */
    if (g_fw < 10 || g_fh < 4) {
        draw_text(0, 0, L"Window too small. Please enlarge the console window.", C_DANGER);
        screen_flush();
        return;
    }

    /* 3. 场景：鱼在最底层，气泡和特效浮在上面 */
    draw_border();
    draw_hud();
    draw_hint();

    for (i = 0; i < MAX_FISH; i++) {
        if (!g_fish[i].alive) continue;
        draw_sprite(g_fish[i].x, g_fish[i].y, g_fish[i].size, g_fish[i].kind, g_fish[i].dir,
                    fish_color(g_fish[i].size));
    }
    draw_sprite(g_player.x, g_player.y, g_player.size, KIND_PLAYER, g_player.dir, C_PLAYER);

    bubbles_draw();
    sparks_draw();

    /* 4. 浮层（盖在场景上面） */
    if (g_gameover)      draw_over_box();
    else if (g_paused)   draw_pause_box();

    screen_flush();
}

/* ============================== 输入处理 ============================== */

/* 用 ReadConsoleInput 读"按键事件"，按键不经过标准输入流，绝对不会回显 */
static void handle_input(void)
{
    DWORD count = 0;
    int moved = 0;

    while (GetNumberOfConsoleInputEvents(g_in, &count) && count > 0) {
        INPUT_RECORD rec;
        DWORD got = 0;
        KEY_EVENT_RECORD *k;

        if (!ReadConsoleInputW(g_in, &rec, 1, &got) || got == 0) return;
        if (rec.EventType != KEY_EVENT) continue;

        k = &rec.Event.KeyEvent;
        if (!k->bKeyDown) continue;              /* 只处理按下，忽略抬起和自动重复的抬起 */

        switch (k->wVirtualKeyCode) {
        case VK_ESCAPE:                          /* 退出 */
            g_running = 0;
            break;

        case VK_UP:
        case 'W':                                /* 上：↑ 或 W */
            if (!g_paused && !g_gameover) {
                g_player.y--;
                clamp_body(&g_player.x, &g_player.y, g_player.size, KIND_PLAYER);
                g_dirty = 1;
                moved   = 1;
            }
            break;

        case VK_DOWN:
        case 'S':                                /* 下：↓ 或 S */
            if (!g_paused && !g_gameover) {
                g_player.y++;
                clamp_body(&g_player.x, &g_player.y, g_player.size, KIND_PLAYER);
                g_dirty = 1;
                moved   = 1;
            }
            break;

        case VK_LEFT:
        case 'A':                                /* 左：← 或 A */
            if (!g_paused && !g_gameover) {
                g_player.x--;
                g_player.dir = -1;
                clamp_body(&g_player.x, &g_player.y, g_player.size, KIND_PLAYER);
                g_dirty = 1;
                moved   = 1;
            }
            break;

        case VK_RIGHT:
        case 'D':                                /* 右：→ 或 D */
            if (!g_paused && !g_gameover) {
                g_player.x++;
                g_player.dir = 1;
                clamp_body(&g_player.x, &g_player.y, g_player.size, KIND_PLAYER);
                g_dirty = 1;
                moved   = 1;
            }
            break;

        case 'P':                                /* 暂停 / 继续 */
            if (!g_gameover) {
                g_paused = !g_paused;
                g_dirty  = 1;
            }
            break;

        case 'R':                                /* 重新开始 */
            if (g_gameover) game_reset();
            break;

        default:
            break;
        }
    }

    /* 按键移动后立刻判定一次碰撞，手感比等到下一个逻辑帧更跟手 */
    if (moved) check_collision();
}

/* ============================== 主循环 ============================== */

static void game_loop(void)
{
    ULONGLONG last = GetTickCount64();
    ULONGLONG acc  = 0;
    int need_first_render = 1;

    while (g_running) {
        ULONGLONG now;
        int ticked = 0;

        screen_sync();
        handle_input();

        /* 固定步长推进逻辑，保证不同性能的机器上鱼游得一样快 */
        now  = GetTickCount64();
        acc += now - last;
        last = now;
        if (acc > 250) acc = 250;                /* 卡顿后不要一次性补太多帧 */

        while (acc >= TICK_MS) {
            acc -= TICK_MS;
            update();
            ticked = 1;
        }

        if (ticked || g_dirty || need_first_render) {
            render();
            g_dirty = 0;
            need_first_render = 0;
        }

        Sleep(10);                               /* 让出 CPU，同时保证按键响应及时 */
    }
}

int main(void)
{
    srand((unsigned)time(NULL));

    console_init();
    screen_sync();        /* 先拿到窗口尺寸，再初始化鱼的位置 */
    game_reset();
    game_loop();
    console_restore();

    return 0;
}
