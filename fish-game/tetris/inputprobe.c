/* ============================================================
 *  inputprobe.c  ——  输入通道探针（开发调试用）
 * ============================================================
 *  跑 6 秒，同时监听两个通道：
 *      通道 A：_kbhit / _getch 事件队列
 *      通道 B：GetAsyncKeyState 状态轮询
 *  一旦某通道收到按键就打印出来，用来判断哪个通道在本机可用。
 *
 *  用法：inputprobe.exe
 *        然后按方向键 / WASD，看哪一行打出来。
 * ============================================================ */

#include <stdio.h>
#include <conio.h>
#include <windows.h>

#pragma comment(lib, "user32.lib")

static const char *NAME(int k)
{
    switch (k) {
        case VK_LEFT:  return "左";
        case VK_RIGHT: return "右";
        case VK_UP:    return "上";
        case VK_DOWN:  return "下";
        case 'A': return "A";
        case 'D': return "D";
        case 'W': return "W";
        case 'S': return "S";
        case VK_SPACE: return "空格";
    }
    return "?";
}

int main(void)
{
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);

    const int keys[] = { VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN, 'A', 'D', 'W', 'S', VK_SPACE };
    const int NK = (int)(sizeof(keys) / sizeof(keys[0]));

    int prev[16] = {0};

    printf("=========================================\n");
    printf("  输入通道探针   跑 6 秒\n");
    printf("  请按方向键，然后按 A / W / 空格\n");
    printf("=========================================\n\n");

    HWND con = GetConsoleWindow();
    HWND fg  = GetForegroundWindow();
    printf("GetConsoleWindow  = %p\n", (void *)con);
    printf("GetForegroundWindow = %p\n", (void *)fg);
    printf("两者相等? %s   <-- 上一版就是靠这个判断，相等才收键\n\n",
           (con == fg) ? "是" : "否（所以上一版把所有按键都丢了）");
    fflush(stdout);

    DWORD t0 = GetTickCount();
    int eventCount = 0, pollCount = 0;

    while (GetTickCount() - t0 < 6000) {

        /* ---- 通道 A：事件队列 ---- */
        while (_kbhit()) {
            int c = _getch();
            eventCount++;
            printf("[事件] 收到字节 %3d", c);
            if (c == 224 || c == 0) {
                int c2 = _getch();
                printf(" , %3d  -> %s", c2, NAME(
                       c2 == 72 ? VK_UP : c2 == 75 ? VK_LEFT :
                       c2 == 77 ? VK_RIGHT : c2 == 80 ? VK_DOWN : 0));
            } else if (c >= 32 && c < 127) {
                printf("  ('%c')", c);
            }
            printf("\n");
            fflush(stdout);
        }

        /* ---- 通道 B：状态轮询 ---- */
        for (int i = 0; i < NK; i++) {
            int now = (GetAsyncKeyState(keys[i]) & 0x8000) != 0;
            if (now && !prev[i]) {
                pollCount++;
                printf("[轮询] 检测到按住: %s\n", NAME(keys[i]));
                fflush(stdout);
            }
            prev[i] = now;
        }

        Sleep(16);
    }

    printf("\n-----------------------------------------\n");
    printf("事件通道收到: %d 次\n", eventCount);
    printf("轮询通道收到: %d 次\n", pollCount);
    printf("-----------------------------------------\n");
    if (eventCount == 0 && pollCount == 0)
        printf("两个通道都没收到按键。\n");
    else
        printf("可用通道: %s%s\n",
               pollCount ? "轮询" : "",
               eventCount ? (pollCount ? " + 事件" : "事件") : "");
    printf("\n按任意键退出...\n");
    _getch();
    return 0;
}
