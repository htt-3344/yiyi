/* ==========================================================================
 *  sokoban.c  ——  Windows 控制台推箱子（纯 C，只依赖 <windows.h>）
 *
 *  编译（MSVC）：   cl /nologo /W4 /utf-8 sokoban.c
 *  编译（MinGW）：  gcc -O2 -Wall -o sokoban.exe sokoban.c
 *
 *  玩法：用方向键把小人( @ )推着箱子( ■ )走，把每个箱子都推到目标点( ○ )上，
 *        箱子到位后会变成( ★ )，全部 ★ 即通关。
 *  按键：↑↓←→ / WASD  移动        P 暂停        R 重置本关        ESC 退出
 *
 *  实现要点：
 *    1) 全部输出走 WriteConsoleOutputW 一次性整屏写入，配合两个屏幕缓冲区
 *       交替显示（双缓冲），从根本上消除逐字符打印造成的闪烁。
 *    2) 使用 ReadConsoleInputW 直接读键盘事件，不经过行输入，
 *       所以按键不会回显、不会在屏幕上打出文字。
 *    3) 地形（墙/地板/目标点）与实体（箱子/小人）分层存储，
 *       因此小人站在目标点、箱子站在目标点都能正确显示。
 * ========================================================================== */

#define _WIN32_WINNT 0x0601
#include <windows.h>

/* 命令行方式调用 cl 时默认只链接 kernel32.lib，
   这里显式声明需要 user32.lib（弹窗 MessageBoxW 用到）。
   MinGW 默认就会链接 user32，无需处理。 */
#if defined(_MSC_VER)
#pragma comment(lib, "user32.lib")
#endif

/* ==========================================================================
 * 1. 画面尺寸与配色
 * ========================================================================== */

#define SCR_W        80          /* 控制台宽（列） */
#define SCR_H        20          /* 控制台高（行） */
#define MAP_TOP      5           /* 地图区起始行 */
#define MAP_AREA_H   9           /* 地图区可用行数 */
#define MAX_H        12          /* 关卡最大高度 */
#define MAX_W        20          /* 关卡最大宽度 */
#define LEVEL_COUNT  10          /* 关卡总数 */

/* 颜色：高 4 位是背景，低 4 位是前景；这里只用黑底 + 不同前景色 */
#define ATTR_WALL    (FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE)              /* 灰   —— 墙 */
#define ATTR_FLOOR   (FOREGROUND_INTENSITY)                                            /* 暗灰 —— 地板 */
#define ATTR_BOX     (FOREGROUND_RED | FOREGROUND_GREEN)                               /* 棕黄 —— 箱子 */
#define ATTR_GOAL    (FOREGROUND_RED | FOREGROUND_BLUE | FOREGROUND_INTENSITY)         /* 品红 —— 目标点 */
#define ATTR_DONE    (FOREGROUND_GREEN | FOREGROUND_INTENSITY)                         /* 亮绿 —— 箱子到位 */
#define ATTR_PLAYER  (FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY)       /* 亮青 —— 小人 */
#define ATTR_TEXT    (FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY) /* 白 */
#define ATTR_TITLE   (FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY)        /* 亮黄 —— 标题 */
#define ATTR_HINT    (FOREGROUND_GREEN | FOREGROUND_BLUE)                              /* 暗青 —— 提示 */
#define ATTR_FRAME   (FOREGROUND_BLUE | FOREGROUND_INTENSITY)                          /* 亮蓝 —— 边框 */

/* ==========================================================================
 * 2. 关卡数据
 *    写法与经典 Sokoban 一致，便于阅读和修改：
 *      '#' 墙      ' ' 地板      '.' 目标点
 *      '$' 箱子    '@' 小人      '*' 箱子已在目标点      '+' 小人站在目标点上
 *    每关用 NULL 结束；十关均由求解器验证可解，箱子数与最少推动数依次递增。
 * ========================================================================== */

static const char *kLevels[LEVEL_COUNT][MAX_H] = {

    /* ---- 第 1 关：开阔房间，2 个箱子，熟悉手感 ---- */
    {
        "###########",
        "#         #",
        "#  .   .  #",
        "#         #",
        "#  $ @ $  #",
        "#         #",
        "###########",
        NULL
    },

    /* ---- 第 2 关：柱子切出三条通道，3 个箱子 ---- */
    {
        "#############",
        "#           #",
        "#  . .   .  #",
        "#   ## ##   #",
        "#   ## ##   #",
        "#  $  $  $  #",
        "#           #",
        "#     @     #",
        "#############",
        NULL
    },

    /* ---- 第 3 关：5 个箱子 + 错位柱阵，推错就堵死 ---- */
    {
        "##############",
        "#            #",
        "#  . . . . . #",
        "#            #",
        "#   ##  ##   #",
        "#            #",
        "#  $ $ $ $ $ #",
        "#      @     #",
        "##############",
        NULL
    },

    /* ---- 第 4 关：5 个箱子，双柱挡路、目标横向散开 ---- */
    {
        "####################",
        "#                  #",
        "# .   .   .   .  . #",
        "#                  #",
        "#   ##  ##         #",
        "#                  #",
        "#  $  $  $  $  $   #",
        "#        @         #",
        "####################",
        NULL
    },

    /* ---- 第 5 关：5 个箱子从上往下穿越两层长墙 ---- */
    {
        "####################",
        "#                  #",
        "# $   $   $   $  $ #",
        "#   ##   ## @ ##   #",
        "#    ##   ##       #",
        "#                  #",
        "#                  #",
        "# .   .   .   .  . #",
        "####################",
        NULL
    },

    /* ---- 第 6 关：6 个箱子下落，目标与箱子错位 ---- */
    {
        "####################",
        "#                  #",
        "# $  $  $  $  $  $ #",
        "#   ##   ## @ ##   #",
        "#    ##   ##       #",
        "#                  #",
        "#                  #",
        "# .  .  .  .  .  . #",
        "####################",
        NULL
    },

    /* ---- 第 7 关：6 个箱子下落，目标距离拉开 ---- */
    {
        "####################",
        "#                  #",
        "# $  $  $  $  $  $ #",
        "#   ##   ## @ ##   #",
        "#    ##   ##       #",
        "#                  #",
        "#                  #",
        "# .  .   .  .   . .#",
        "####################",
        NULL
    },

    /* ---- 第 8 关：6 个箱子下落，目标分散两端 ---- */
    {
        "####################",
        "#                  #",
        "# $  $  $  $  $  $ #",
        "#   ##   ##   ## @ #",
        "#    ##   ##       #",
        "#                  #",
        "#                  #",
        "#.   .   .   .  . .#",
        "####################",
        NULL
    },

    /* ---- 第 9 关：7 个箱子穿越窄道，左下双箱抢通道 ---- */
    {
        "####################",
        "#                  #",
        "#$$  $  $  $  $  $ #",
        "#   ##   ## @ ##   #",
        "#    ##   ##       #",
        "#                  #",
        "#                  #",
        "#. .   .  .  .  . .#",
        "####################",
        NULL
    },

    /* ---- 第 10 关：最终关：7 个箱子 + 中部挡墙 ---- */
    {
        "####################",
        "#                  #",
        "#$$  $  $  $  $  $ #",
        "#   ##   ##   ## @ #",
        "#    ##   ##       #",
        "#                  #",
        "#      ##   ##     #",
        "#.  .  .  .  .  . .#",
        "####################",
        NULL
    }
};

/* ==========================================================================
 * 3. 运行状态
 * ========================================================================== */

typedef struct {
    int  w, h;                        /* 当前关卡的宽高 */
    char tile[MAX_H][MAX_W];          /* 静态地形：'#' 墙 / ' ' 地板 / '.' 目标点 */
    char box [MAX_H][MAX_W];          /* 动态实体：1 表示该格有箱子 */
    int  pr, pc;                      /* 小人所在行列 */
    int  boxes;                       /* 箱子总数 */
    int  goals;                       /* 目标点总数 */
    int  done;                        /* 已经在目标点上的箱子数 */
    int  moves;                       /* 本关步数 */
    int  pushes;                      /* 本关推动次数 */
    int  index;                       /* 关卡序号：0 = 第 1 关 */
} Board;

typedef struct {
    int       totalMoves;             /* 所有关卡的步数总和 */
    int       totalPushes;            /* 所有关卡的推动次数总和 */
    ULONGLONG startTick;              /* 开局时间戳 */
    ULONGLONG pauseMs;                /* 累计暂停时长（计时时扣除） */
} RunStats;

static Board    gBoard;
static RunStats gRun;

/* ==========================================================================
 * 4. 屏幕缓冲 + 文本绘制（全部基于字符网格，一帧只写一次，无闪烁）
 * ========================================================================== */

static CHAR_INFO gScreen[SCR_H][SCR_W];   /* 整屏字符缓冲区 */

/* 屏幕（后面由控制台初始化函数填充） */
static HANDLE gOut;                       /* 原始输出句柄，退出时用于恢复 */
static HANDLE gIn;                        /* 输入句柄 */
static HANDLE gBuf[2];                    /* 两个屏幕缓冲区，交替显示 */
static int    gActive;                    /* 当前正在显示的缓冲区下标 */
static DWORD  gOldInMode;
static DWORD  gOldOutMode;

/* 判断是否为“全角”字符：中文、全角标点占 2 个字符格，对齐必须按 2 计算 */
static int IsWideChar(wchar_t ch)
{
    unsigned int cp = (unsigned int)ch;
    if (cp >= 0x1100 && cp <= 0x115F) return 1;   /* 韩文字母 */
    if (cp >= 0x2E80 && cp <= 0x303E) return 1;   /* 中日韩部首、符号 */
    if (cp >= 0x3041 && cp <= 0x33FF) return 1;   /* 假名、注音、兼容字符 */
    if (cp >= 0x3400 && cp <= 0x4DBF) return 1;   /* 汉字扩展 A */
    if (cp >= 0x4E00 && cp <= 0x9FFF) return 1;   /* 常用汉字 */
    if (cp >= 0xAC00 && cp <= 0xD7A3) return 1;   /* 韩文音节 */
    if (cp >= 0xF900 && cp <= 0xFAFF) return 1;   /* 兼容汉字 */
    if (cp >= 0xFE30 && cp <= 0xFE6F) return 1;   /* 兼容形式 */
    if (cp >= 0xFF00 && cp <= 0xFF60) return 1;   /* 全角 ASCII */
    if (cp >= 0xFFE0 && cp <= 0xFFE6) return 1;   /* 全角符号 */
    return 0;                                      /* 含 ■ ○ ★ · 等，按半角处理 */
}

/* 字符串在屏幕上占多少列 */
static int TextWidth(const wchar_t *s)
{
    int w = 0;
    while (*s != L'\0') {
        w += IsWideChar(*s) ? 2 : 1;
        s++;
    }
    return w;
}

/* 清屏：所有格子填成空格 */
static void ScreenClear(WORD attr)
{
    int r, c;
    for (r = 0; r < SCR_H; r++) {
        for (c = 0; c < SCR_W; c++) {
            gScreen[r][c].Char.UnicodeChar = L' ';
            gScreen[r][c].Attributes = attr;
        }
    }
}

/* 在 (row, col) 放一个字符，越界自动丢弃 */
static void PutChar(int row, int col, wchar_t ch, WORD attr)
{
    if (row < 0 || row >= SCR_H || col < 0 || col >= SCR_W) return;
    gScreen[row][col].Char.UnicodeChar = ch;
    gScreen[row][col].Attributes = attr;
}

/* 从 (row, col) 开始写一段文字；全角字符占两格，跟随格补空格 */
static void PutText(int row, int col, const wchar_t *s, WORD attr)
{
    while (*s != L'\0') {
        int w = IsWideChar(*s) ? 2 : 1;
        if (col >= 0) {
            PutChar(row, col, *s, attr);
            if (w == 2) PutChar(row, col + 1, L' ', attr);
        }
        col += w;
        s++;
    }
}

/* 文字居中 */
static void PutCenter(int row, const wchar_t *s, WORD attr)
{
    PutText(row, (SCR_W - TextWidth(s)) / 2, s, attr);
}

/* 文字右对齐：最后一个字符落在 rightCol 列 */
static void PutTextRight(int row, int rightCol, const wchar_t *s, WORD attr)
{
    PutText(row, rightCol - TextWidth(s) + 1, s, attr);
}

/* 画一条横线 */
static void DrawHLine(int row, int left, int right, WORD attr)
{
    int c;
    for (c = left; c <= right; c++) PutChar(row, c, L'-', attr);
}

/* 画矩形边框（用 + - | 三个 ASCII 字符，避免宽度歧义） */
static void DrawFrame(int top, int left, int bottom, int right, WORD attr)
{
    int i;
    for (i = left + 1; i < right; i++) {
        PutChar(top, i, L'-', attr);
        PutChar(bottom, i, L'-', attr);
    }
    for (i = top + 1; i < bottom; i++) {
        PutChar(i, left, L'|', attr);
        PutChar(i, right, L'|', attr);
    }
    PutChar(top, left, L'+', attr);
    PutChar(top, right, L'+', attr);
    PutChar(bottom, left, L'+', attr);
    PutChar(bottom, right, L'+', attr);
}

/* --- 极简数字/字符串拼接（不引入 stdio.h） --- */
static wchar_t *AppendStr(wchar_t *p, const wchar_t *s)
{
    while (*s != L'\0') *p++ = *s++;
    return p;
}

static wchar_t *AppendInt(wchar_t *p, int v)
{
    wchar_t tmp[12];
    int n = 0;

    if (v < 0) { *p++ = L'-'; v = -v; }
    if (v == 0) { *p++ = L'0'; return p; }
    while (v > 0 && n < 11) { tmp[n++] = (wchar_t)(L'0' + v % 10); v /= 10; }
    while (n > 0) *p++ = tmp[--n];
    return p;
}

/* 毫秒 -> "mm:ss" */
static wchar_t *AppendClock(wchar_t *p, ULONGLONG ms)
{
    unsigned int total = (unsigned int)(ms / 1000);
    unsigned int m = total / 60, s = total % 60;

    if (m > 99) m = 99;                       /* 超过 99 分钟就截断显示 */
    *p++ = (wchar_t)(L'0' + m / 10);
    *p++ = (wchar_t)(L'0' + m % 10);
    *p++ = L':';
    *p++ = (wchar_t)(L'0' + s / 10);
    *p++ = (wchar_t)(L'0' + s % 10);
    return p;
}

/* 把整屏缓冲区的内容一次性送到“后台”缓冲区，再整体切换显示 —— 这就是不闪的关键 */
static void Present(void)
{
    int back = 1 - gActive;
    COORD size;
    COORD origin;
    SMALL_RECT region;

    size.X = SCR_W;
    size.Y = SCR_H;
    origin.X = 0;
    origin.Y = 0;
    region.Left = 0;
    region.Top = 0;
    region.Right = SCR_W - 1;
    region.Bottom = SCR_H - 1;

    WriteConsoleOutputW(gBuf[back], (CHAR_INFO *)gScreen, size, origin, &region);
    SetConsoleActiveScreenBuffer(gBuf[back]);
    gActive = back;
}

/* ==========================================================================
 * 5. 控制台初始化 / 复原
 * ========================================================================== */

static void ConsoleInit(void)
{
    COORD size;
    SMALL_RECT win, tiny;
    CONSOLE_CURSOR_INFO ci;
    int i;

    gOut = GetStdHandle(STD_OUTPUT_HANDLE);
    gIn  = GetStdHandle(STD_INPUT_HANDLE);

    /* 输入模式：保留 Ctrl+C 处理，但关掉所有会“回显/缓冲整行”的选项。
       配合 ReadConsoleInputW 使用，按任何键都不会在屏幕上打出字符。       */
    GetConsoleMode(gIn, &gOldInMode);
    SetConsoleMode(gIn, ENABLE_EXTENDED_FLAGS | ENABLE_PROCESSED_INPUT);

    GetConsoleMode(gOut, &gOldOutMode);

    /* 把窗口和缓冲区调整成固定尺寸：
       先把窗口缩到 1x1，再设缓冲区尺寸，最后把窗口放大到目标大小。 */
    tiny.Left = 0; tiny.Top = 0; tiny.Right = 1; tiny.Bottom = 1;
    SetConsoleWindowInfo(gOut, TRUE, &tiny);

    size.X = SCR_W;
    size.Y = SCR_H;
    SetConsoleScreenBufferSize(gOut, size);

    win.Left = 0; win.Top = 0; win.Right = SCR_W - 1; win.Bottom = SCR_H - 1;
    SetConsoleWindowInfo(gOut, TRUE, &win);

    /* 创建两个屏幕缓冲区用于双缓冲，并都不显示光标 */
    for (i = 0; i < 2; i++) {
        gBuf[i] = CreateConsoleScreenBuffer(GENERIC_READ | GENERIC_WRITE, 0, NULL,
                                            CONSOLE_TEXTMODE_BUFFER, NULL);
        if (gBuf[i] == INVALID_HANDLE_VALUE) ExitProcess(1);
        SetConsoleScreenBufferSize(gBuf[i], size);
        ci.dwSize = 1;
        ci.bVisible = FALSE;
        SetConsoleCursorInfo(gBuf[i], &ci);
    }

    gActive = 0;
    SetConsoleActiveScreenBuffer(gBuf[0]);
}

static void ConsoleRestore(void)
{
    CONSOLE_CURSOR_INFO ci;

    SetConsoleActiveScreenBuffer(gOut);
    ci.dwSize = 25;
    ci.bVisible = TRUE;
    SetConsoleCursorInfo(gOut, &ci);
    CloseHandle(gBuf[0]);
    CloseHandle(gBuf[1]);
    SetConsoleMode(gIn, gOldInMode);
    SetConsoleMode(gOut, gOldOutMode);
}

/* 等待一个非修饰键按下，返回虚拟键码；返回 -1 表示输入流断开 */
static int ReadKey(void)
{
    INPUT_RECORD rec;
    DWORD n;

    for (;;) {
        if (!ReadConsoleInputW(gIn, &rec, 1, &n)) return -1;
        if (rec.EventType != KEY_EVENT) continue;
        if (!rec.Event.KeyEvent.bKeyDown) continue;

        switch (rec.Event.KeyEvent.wVirtualKeyCode) {
        case VK_SHIFT:
        case VK_CONTROL:
        case VK_MENU:
        case VK_CAPITAL:
        case VK_LWIN:
        case VK_RWIN:
            continue;                      /* 修饰键不算操作 */
        default:
            return (int)rec.Event.KeyEvent.wVirtualKeyCode;
        }
    }
}

/* ==========================================================================
 * 6. 关卡装载 / 重置
 * ========================================================================== */

static int StrLen(const char *s)
{
    int n = 0;
    while (s[n] != '\0') n++;
    return n;
}

/* 统计当前有多少箱子已经在目标点上 */
static void CountBoxesOnGoal(void)
{
    int r, c, n = 0;

    for (r = 0; r < gBoard.h; r++) {
        for (c = 0; c < gBoard.w; c++) {
            if (gBoard.box[r][c] && gBoard.tile[r][c] == '.') n++;
        }
    }
    gBoard.done = n;
}

static void LoadLevel(int index)
{
    const char **rows = kLevels[index];
    int r, c, h = 0, w = 0, len;

    if (index < 0 || index >= LEVEL_COUNT) return;

    /* 1) 先算出关卡实际宽高 */
    while (rows[h] != NULL) {
        len = StrLen(rows[h]);
        if (len > w) w = len;
        h++;
    }
    if (w > MAX_W) w = MAX_W;
    if (h > MAX_H) h = MAX_H;

    /* 2) 逐字符解析成 地形层 + 实体层 */
    gBoard.w = w;
    gBoard.h = h;
    gBoard.boxes = 0;
    gBoard.goals = 0;
    gBoard.done = 0;
    gBoard.moves = 0;
    gBoard.pushes = 0;
    gBoard.pr = 0;
    gBoard.pc = 0;

    for (r = 0; r < h; r++) {
        len = StrLen(rows[r]);
        for (c = 0; c < w; c++) {
            char ch = (c < len) ? rows[r][c] : ' ';

            gBoard.tile[r][c] = ' ';
            gBoard.box[r][c] = 0;

            switch (ch) {
            case '#':                                  /* 墙 */
                gBoard.tile[r][c] = '#';
                break;
            case '.':                                  /* 目标点 */
                gBoard.tile[r][c] = '.';
                gBoard.goals++;
                break;
            case '$':                                  /* 箱子 */
                gBoard.box[r][c] = 1;
                gBoard.boxes++;
                break;
            case '*':                                  /* 箱子在目标点上 */
                gBoard.tile[r][c] = '.';
                gBoard.box[r][c] = 1;
                gBoard.boxes++;
                gBoard.goals++;
                break;
            case '@':                                  /* 小人 */
                gBoard.pr = r;
                gBoard.pc = c;
                break;
            case '+':                                  /* 小人站在目标点上 */
                gBoard.tile[r][c] = '.';
                gBoard.pr = r;
                gBoard.pc = c;
                gBoard.goals++;
                break;
            default:                                   /* 空格 = 地板 */
                break;
            }
        }
    }

    gBoard.index = index;
    CountBoxesOnGoal();
}

/* ==========================================================================
 * 7. 游戏逻辑
 * ========================================================================== */

/* 该格是不是走不过去（越界或墙） */
static int IsBlocked(int r, int c)
{
    if (r < 0 || r >= gBoard.h || c < 0 || c >= gBoard.w) return 1;
    return gBoard.tile[r][c] == '#';
}

/* 尝试往 (dr, dc) 走一步：不能走返回 0，走了返回 1 */
static int TryMove(int dr, int dc)
{
    int nr = gBoard.pr + dr;
    int nc = gBoard.pc + dc;
    int br, bc;

    if (IsBlocked(nr, nc)) return 0;                  /* 前方是墙 */

    if (gBoard.box[nr][nc]) {                         /* 前方有箱子，看看能不能推 */
        br = nr + dr;
        bc = nc + dc;
        if (IsBlocked(br, bc) || gBoard.box[br][bc]) return 0;   /* 箱子后面堵住了 */

        gBoard.box[nr][nc] = 0;
        gBoard.box[br][bc] = 1;
        gBoard.pushes++;
    }

    gBoard.pr = nr;
    gBoard.pc = nc;
    gBoard.moves++;
    CountBoxesOnGoal();
    return 1;
}

/* 关卡是否完成 */
static int IsLevelCleared(void)
{
    return gBoard.boxes > 0 && gBoard.done == gBoard.boxes;
}

/* ==========================================================================
 * 8. 画面绘制
 * ========================================================================== */

/* 画地图 */
static void DrawMap(void)
{
    int top  = MAP_TOP + (MAP_AREA_H - gBoard.h) / 2;
    int left = (SCR_W - gBoard.w) / 2;
    int r, c;

    for (r = 0; r < gBoard.h; r++) {
        for (c = 0; c < gBoard.w; c++) {
            int srow = top + r;
            int scol = left + c;
            char t    = gBoard.tile[r][c];
            int  hasBox = gBoard.box[r][c];
            int  isMan  = (r == gBoard.pr && c == gBoard.pc);
            wchar_t ch;
            WORD    attr;

            if (t == '#') {                       /* 墙 */
                ch = L'#';
                attr = ATTR_WALL;
            } else if (hasBox && t == '.') {      /* 箱子已到位 */
                ch = L'★';
                attr = ATTR_DONE;
            } else if (hasBox) {                  /* 普通箱子 */
                ch = L'■';
                attr = ATTR_BOX;
            } else if (isMan && t == '.') {       /* 小人站在目标点上 */
                ch = L'@';
                attr = ATTR_TEXT;
            } else if (isMan) {                   /* 小人 */
                ch = L'@';
                attr = ATTR_PLAYER;
            } else if (t == '.') {                /* 空目标点 */
                ch = L'○';
                attr = ATTR_GOAL;
            } else {                              /* 地板 */
                ch = L'·';
                attr = ATTR_FLOOR;
            }
            PutChar(srow, scol, ch, attr);
        }
    }
}

/* 图例：每个符号用和地图上一致的颜色 */
static void DrawLegend(int row)
{
    static const wchar_t *labels[6]  = { L"箱子", L"目标点", L"已就位", L"小人", L"地板", L"墙" };
    static const wchar_t  glyphs[6]  = { L'■', L'○', L'★', L'@', L'·', L'#' };
    static const WORD     attrs[6]   = { ATTR_BOX, ATTR_GOAL, ATTR_DONE, ATTR_PLAYER, ATTR_FLOOR, ATTR_WALL };

    int i, w = 0, col;

    for (i = 0; i < 6; i++) {
        w += 1 + 1 + TextWidth(labels[i]) + 3;         /* 符号 + 空格 + 文字 + 间隔 */
    }
    col = (SCR_W - (w - 3)) / 2;

    for (i = 0; i < 6; i++) {
        PutChar(row, col, glyphs[i], attrs[i]);
        PutText(row, col + 2, labels[i], ATTR_HINT);
        col += 1 + 1 + TextWidth(labels[i]) + 3;
    }
}

/* 主界面 */
static void DrawGame(void)
{
    wchar_t  buf[96];
    wchar_t *p;

    ScreenClear(ATTR_TEXT);

    /* 外框 */
    DrawFrame(1, 1, SCR_H - 2, SCR_W - 2, ATTR_FRAME);

    /* 标题 */
    PutCenter(2, L"★  推  箱  子   S O K O B A N  ★", ATTR_TITLE);

    /* 左上角：关卡进度 */
    p = buf;
    p = AppendStr(p, L"关卡 ");
    p = AppendInt(p, gBoard.index + 1);
    p = AppendStr(p, L" / ");
    p = AppendInt(p, LEVEL_COUNT);
    *p = L'\0';
    PutText(3, 4, buf, ATTR_HINT);

    /* 右上角：步数 / 推动 / 箱子完成数 */
    p = buf;
    p = AppendStr(p, L"步数 ");
    p = AppendInt(p, gBoard.moves);
    p = AppendStr(p, L"    推动 ");
    p = AppendInt(p, gBoard.pushes);
    p = AppendStr(p, L"    箱子 ");
    p = AppendInt(p, gBoard.done);
    p = AppendStr(p, L" / ");
    p = AppendInt(p, gBoard.boxes);
    *p = L'\0';
    PutTextRight(3, SCR_W - 4, buf, ATTR_HINT);

    /* 分隔线 */
    DrawHLine(4, 3, SCR_W - 4, ATTR_FRAME);

    /* 地图 */
    DrawMap();

    /* 底部：提示与图例 */
    DrawHLine(SCR_H - 6, 3, SCR_W - 4, ATTR_FRAME);
    PutCenter(SCR_H - 5, L"方向键 / W A S D  移动      P  暂停      R  重置本关      ESC  退出", ATTR_HINT);
    DrawLegend(SCR_H - 4);
}

/* 在 [left, right] 区间内居中 */
static void PutCenterIn(int row, int left, int right, const wchar_t *s, WORD attr)
{
    PutText(row, left + (right - left + 1 - TextWidth(s)) / 2, s, attr);
}

/* 暂停蒙版：先把整块地图区域清空，再在正中画一个提示框 */
static void DrawPausePanel(void)
{
    int top = MAP_TOP, bottom = MAP_TOP + MAP_AREA_H - 1;
    int ptop = MAP_TOP + 2, pbottom = ptop + 4;
    int pleft = 26, pright = 53;
    int r, c;

    /* 清空地图区域（只留下外框），避免面板下面露出半截地图 */
    for (r = top; r <= bottom; r++) {
        for (c = 2; c < SCR_W - 2; c++) {
            gScreen[r][c].Char.UnicodeChar = L' ';
            gScreen[r][c].Attributes = ATTR_TEXT;
        }
    }

    DrawFrame(ptop, pleft, pbottom, pright, ATTR_TITLE);
    PutCenterIn(ptop + 1, pleft + 1, pright - 1, L"暂 停 中", ATTR_TITLE);
    PutCenterIn(ptop + 2, pleft + 1, pright - 1, L"按 P 继续游戏", ATTR_TEXT);
    PutCenterIn(ptop + 3, pleft + 1, pright - 1, L"按 ESC 退出游戏", ATTR_HINT);
}

/* 暂停：返回 1 继续游戏，返回 0 表示玩家要退出 */
static int DoPause(void)
{
    ULONGLONG t0 = GetTickCount64();

    for (;;) {
        int key;

        DrawGame();
        DrawPausePanel();
        Present();

        key = ReadKey();
        if (key == 'P' || key == 'p') {
            gRun.pauseMs += GetTickCount64() - t0;
            return 1;
        }
        if (key == VK_ESCAPE) {
            gRun.pauseMs += GetTickCount64() - t0;
            return 0;
        }
    }
}

/* 最终胜利界面（只负责画） */
static void DrawVictory(void)
{
    wchar_t  buf[96];
    wchar_t *p;
    int      i;

    ScreenClear(ATTR_TEXT);
    DrawFrame(1, 1, SCR_H - 2, SCR_W - 2, ATTR_FRAME);

    /* 撒一些星星做装饰（只放在文字行以外的空白处） */
    {
        static const int starRow[8] = { 2, 2, 3, 5, 7, 12, 16, 17 };
        static const int starCol[8] = { 6, 72, 14, 66, 8, 74, 12, 68 };
        for (i = 0; i < 8; i++) {
            PutChar(starRow[i], starCol[i], L'★',
                    (i % 3 == 0) ? ATTR_TITLE : ATTR_DONE);
        }
    }

    PutCenter(4, L"★       全  部  通  关       ★", ATTR_TITLE);

    p = buf;
    p = AppendStr(p, L"恭 喜 你 征 服 了 全 部  ");
    p = AppendInt(p, LEVEL_COUNT);
    p = AppendStr(p, L"  个 关 卡 ！");
    *p = L'\0';
    PutCenter(6, buf, ATTR_DONE);

    /* 三行统计：标签固定一列、数值固定一列，保证对齐 */
    PutText(9, 30, L"总 步 数", ATTR_HINT);
    p = buf; p = AppendInt(p, gRun.totalMoves);  *p = L'\0';
    PutText(9, 46, buf, ATTR_TEXT);

    PutText(10, 30, L"总 推 动", ATTR_HINT);
    p = buf; p = AppendInt(p, gRun.totalPushes); *p = L'\0';
    PutText(10, 46, buf, ATTR_TEXT);

    PutText(11, 30, L"总 用 时", ATTR_HINT);
    p = buf;
    p = AppendClock(p, GetTickCount64() - gRun.startTick - gRun.pauseMs);
    *p = L'\0';
    PutText(11, 46, buf, ATTR_TEXT);

    PutCenter(14, L"按  R  重新挑战          按  ESC  退出游戏", ATTR_HINT);
}

/* 最终胜利界面：返回 1 表示重新挑战，返回 0 表示退出 */
static int ShowVictory(void)
{
    for (;;) {
        int key;

        DrawVictory();
        Present();

        key = ReadKey();
        if (key == 'R' || key == 'r') return 1;
        if (key == VK_ESCAPE)         return 0;
    }
}

/* ==========================================================================
 * 9. 主循环
 * ========================================================================== */

int main(void)
{
    int level = 0;
    int running = 1;

    ConsoleInit();

    gRun.totalMoves  = 0;
    gRun.totalPushes = 0;
    gRun.pauseMs     = 0;
    gRun.startTick   = GetTickCount64();
    LoadLevel(level);

    while (running) {
        int key;

        DrawGame();
        Present();

        key = ReadKey();
        if (key < 0) break;                       /* 输入流断开，安全退出 */

        if (key == VK_ESCAPE) {                   /* 退出 */
            running = 0;
            break;
        }
        if (key == 'P' || key == 'p') {           /* 暂停 */
            if (!DoPause()) { running = 0; break; }
            continue;
        }
        if (key == 'R' || key == 'r') {           /* 重置本关 */
            LoadLevel(level);
            continue;
        }

        switch (key) {                            /* 移动 */
        case VK_UP:    case 'W': case 'w': TryMove(-1, 0); break;
        case VK_DOWN:  case 'S': case 's': TryMove( 1, 0); break;
        case VK_LEFT:  case 'A': case 'a': TryMove( 0, -1); break;
        case VK_RIGHT: case 'D': case 'd': TryMove( 0, 1); break;
        default: break;
        }

        if (IsLevelCleared()) {
            gRun.totalMoves  += gBoard.moves;
            gRun.totalPushes += gBoard.pushes;

            /* 先把“最后一个箱子归位”的画面显示出来，再弹窗，观感更自然 */
            DrawGame();
            Present();

            if (level + 1 < LEVEL_COUNT) {
                /* 还有下一关：弹窗提示，确认后进入下一关 */
                MessageBoxW(GetConsoleWindow(),
                            L"恭喜通关！进入下一关",
                            L"推箱子",
                            MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
                level++;
                LoadLevel(level);
            } else {
                /* 最后一关也过了：最终胜利界面 */
                if (ShowVictory()) {
                    level = 0;
                    gRun.totalMoves  = 0;
                    gRun.totalPushes = 0;
                    gRun.pauseMs     = 0;
                    gRun.startTick   = GetTickCount64();
                    LoadLevel(0);
                } else {
                    running = 0;
                }
            }
        }
    }

    ConsoleRestore();
    return 0;
}
