/* ============================================================
 *  modeprobe.c —— 控制台输入模式诊断（临时工具，验证完可删）
 *
 *  目的：证明 tetris_play.c 里的 setupConsole() 真的把
 *        "行输入 / 回显 / 快速编辑" 这三条关掉了。
 *
 *  为什么不能直接 printf 看结果？
 *        因为我们在无控制台环境下测试时，stdout 被重定向到管道，
 *        看到的不是真实控制台的模式。
 *        所以这里用一个新开的真实控制台窗口跑，把结果写进文件。
 * ============================================================ */

#include <stdio.h>
#include <windows.h>

static void dump(const char *tag, DWORD m, FILE *fp)
{
    fprintf(fp, "[%s] mode = 0x%08lX\n", tag, (unsigned long)m);
    fprintf(fp, "    ENABLE_LINE_INPUT   %s\n",
            (m & ENABLE_LINE_INPUT) ? "开  <-- 会攒整行，游戏不能要" : "关  OK");
    fprintf(fp, "    ENABLE_ECHO_INPUT   %s\n",
            (m & ENABLE_ECHO_INPUT) ? "开  <-- 按键会回显成字符（打字！）" : "关  OK");
    fprintf(fp, "    ENABLE_QUICK_EDIT   %s\n",
            (m & ENABLE_QUICK_EDIT_MODE) ? "开  <-- 鼠标一点画面就冻住" : "关  OK");
    fprintf(fp, "    ENABLE_MOUSE_INPUT  %s\n",
            (m & ENABLE_MOUSE_INPUT) ? "开" : "关  OK");
    fprintf(fp, "    ENABLE_PROCESSED_INPUT %s\n",
            (m & ENABLE_PROCESSED_INPUT) ? "开（Ctrl+C 可退出）" : "关");
    fprintf(fp, "\n");
}

int main(void)
{
    FILE *fp = fopen("modeprobe.log", "w");
    if (!fp) return 1;

    HWND w = GetConsoleWindow();
    fprintf(fp, "GetConsoleWindow = %p  (%s)\n\n", (void *)w,
            w ? "有真实控制台" : "无控制台！下面结果不可信");

    HANDLE hin = GetStdHandle(STD_INPUT_HANDLE);
    DWORD before = 0, after = 0;

    if (!GetConsoleMode(hin, &before)) {
        fprintf(fp, "GetConsoleMode 失败，错误码 %lu\n", GetLastError());
        fclose(fp);
        return 2;
    }

    dump("修改前", before, fp);

    /* ---- 和 tetris_play.c 里完全一样的改法 ---- */
    after = before;
    after &= ~(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT |
               ENABLE_QUICK_EDIT_MODE | ENABLE_MOUSE_INPUT);
    after |=   ENABLE_EXTENDED_FLAGS;
    SetConsoleMode(hin, after);

    DWORD check = 0;
    GetConsoleMode(hin, &check);
    dump("修改后", check, fp);

    /* 验证三条关键标志真的落地了 */
    fprintf(fp, "=== 结论 ===\n");
    fprintf(fp, "行输入  已关闭: %s\n", (check & ENABLE_LINE_INPUT) ? "否" : "是");
    fprintf(fp, "回显    已关闭: %s\n", (check & ENABLE_ECHO_INPUT) ? "否" : "是");
    fprintf(fp, "快速编辑已关闭: %s\n", (check & ENABLE_QUICK_EDIT_MODE) ? "否" : "是");

    /* 恢复，别影响这个控制台 */
    SetConsoleMode(hin, before);
    fprintf(fp, "\n已恢复原模式。\n");

    fclose(fp);
    return 0;
}
