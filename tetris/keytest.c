/* ============================================================
 *  keytest.c  ——  键盘诊断工具
 * ============================================================
 *  作用：把你在终端按的每一个键，原原本本打印出来。
 *        用来搞清楚"方向键到底送来什么字节"。
 *
 *  用法：
 *      keytest.exe
 *      然后随便按键（先按字母，再按方向键），程序会打印字节值。
 *      按 ESC 或 Q 退出。
 *
 *  正常结果应该是：
 *      按 A       -> 收到 1 个字节: 97   ('a')
 *      按 上方向键 -> 收到 2 个字节: 224, 72
 *      按 左方向键 -> 收到 2 个字节: 224, 75
 *
 *  如果按方向键收到的是 27, 91, 65（即 ESC [ A），
 *  说明这个终端用的是"VT100 转义序列"，不是 Windows 控制台协议，
 *  那就得换个跑法（见 README）。
 * ============================================================ */

#include <stdio.h>

#ifdef _WIN32
  #include <windows.h>
  #include <conio.h>

  static void setupConsole(void)
  {
      SetConsoleOutputCP(65001);
      SetConsoleCP(65001);
  }
#else
  #include <unistd.h>
  #include <termios.h>

  static void setupConsole(void) { }

  static struct termios g_old;
  static int g_raw = 0;

  static void kbdInit(void)
  {
      struct termios t;
      tcgetattr(0, &g_old);
      t = g_old;
      t.c_lflag &= ~(ICANON | ECHO);
      t.c_cc[VMIN] = 1;
      t.c_cc[VTIME] = 0;
      tcsetattr(0, TCSANOW, &t);
      g_raw = 1;
  }
  static void kbdRestore(void)
  {
      if (g_raw) tcsetattr(0, TCSANOW, &g_old);
  }
#endif

static const char *keyName(int code)
{
    switch (code) {
        case 72: return "上方向键";
        case 75: return "左方向键";
        case 77: return "右方向键";
        case 80: return "下方向键";
        case 27: return "ESC";
        default: return "";
    }
}

int main(void)
{
    setupConsole();

#ifdef _WIN32
    printf("========================================\n");
    printf("  键盘诊断工具\n");
    printf("========================================\n\n");
    printf("请依次按：\n");
    printf("  1) 字母键  w  a  s  d\n");
    printf("  2) 方向键  ←  ↑  →  ↓\n");
    printf("  3) 按 Q 退出\n\n");
    printf("（注意：屏幕不应该出现你按的字，只应该出现字节值）\n\n");
    fflush(stdout);

    int count = 0;
    for (;;) {
        if (!_kbhit()) {
            Sleep(10);
            continue;
        }

        int ch = _getch();
        count++;

        printf("[%3d] 第 1 字节 = %3d", count, ch);

        if (ch == 224 || ch == 0) {
            /* 扩展键：还有第二字节 */
            int ch2 = _getch();
            printf("   第 2 字节 = %3d", ch2);
            printf("   --> %s", keyName(ch2)[0] ? keyName(ch2) : "扩展键");
            printf("    [结论: 标准 Windows 控制台协议]");
        } else if (ch >= 32 && ch < 127) {
            printf("   ('%c')", ch);
        } else {
            printf("   --> %s", keyName(ch));
        }

        printf("\n");
        fflush(stdout);

        if (ch == 'q' || ch == 'Q' || ch == 27) {
            printf("\n退出。\n");
            break;
        }
    }
#else
    kbdInit();
    atexit(kbdRestore);

    printf("键盘诊断工具（Linux/macOS）\n");
    printf("随便按键，按 Q 退出。\n\n");
    fflush(stdout);

    while (1) {
        unsigned char buf[16];
        int n = (int)read(0, buf, sizeof(buf));
        if (n <= 0) continue;

        printf("收到 %d 个字节:", n);
        for (int i = 0; i < n; i++) printf(" %3d", buf[i]);
        printf("   ");
        if (buf[0] == 27) printf("--> ESC 序列（方向键）");
        else printf("--> '%c'", buf[0]);
        printf("\n");
        fflush(stdout);

        if (buf[0] == 'q' || buf[0] == 'Q') break;
    }
#endif

    return 0;
}
