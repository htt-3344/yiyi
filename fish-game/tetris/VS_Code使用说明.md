# 在 VS Code 里玩这个俄罗斯方块

## 三步搞定

### 第 1 步：用 VS Code 打开文件夹

打开 VS Code → 文件 → 打开文件夹 → 选 **`D:\C语言`**（注意是上层目录，不是 tetris）。

> 为什么要打开 `D:\C语言` 而不是 `D:\C语言\tetris`？
> 因为 `.vscode` 配置放在 `D:\C语言\.vscode\`，打开上层目录才能读到配置。
> 如果你只想看 tetris 文件夹，把 `.vscode` 整个复制进 `tetris\` 也行。

### 第 2 步：装 C/C++ 扩展

打开后右下角会弹提示"是否安装推荐扩展"，点**安装**。或者手动装：

```
Ctrl+Shift+P  →  输入 "扩展: 显示推荐的扩展"  →  安装 C/C++
```

> 你现在的扩展里只有 Python 那套，**必须补装 C/C++**，否则没有语法高亮和调试。

### 第 3 步：玩

打开 `tetris\tetris_play.c`，然后按 `Ctrl+Shift+P`，输入：

```
任务: 运行任务  →  启动俄罗斯方块
```

**或者更简单：直接双击 `D:\C语言\tetris\play.bat`。**

---

## ⚠️ 最重要的一点：别用 F5 玩

VS Code 的 **F5 / 运行按钮**会把程序跑在**集成终端**里（PowerShell 或 Git Bash），
而 `_getch()` 是直接跟 Windows 控制台对话的，在集成终端里**收不到真实按键**。

**这就是你按方向键没反应、反而打出字母的原因。**

| 方式 | 方向键能用吗 | 适合 |
|---|---|---|
| F5 / 运行按钮 | ❌ 不行 | 看变量、打断点、调试逻辑 |
| 「运行游戏(独立窗口)」任务 | ✅ 可以 | **玩游戏** |
| 双击 `play.bat` | ✅ 可以 | **玩游戏（最省事）** |

---

## 已配好的任务清单

按 `Ctrl+Shift+B` 或 `Ctrl+Shift+P` → `任务: 运行任务`：

| 任务名 | 作用 |
|---|---|
| **编译当前文件** | 编译你正打开的那个 .c（默认任务，Ctrl+Shift+B 直接触发） |
| 编译并运行(集成终端) | 编译后在 VS Code 终端里跑。适合 selftest 这类不用按键的 |
| **运行游戏(独立窗口)** | 编译后弹出一个真 cmd 窗口跑。**玩游戏用这个** |
| **启动俄罗斯方块** | 等于双击 play.bat |

---

## 调试配置（F5）

按 F5 会让你选一个配置：

| 配置名 | 说明 |
|---|---|
| C 程序：编译并调试（集成终端） | 默认。能打断点、看变量。**方向键不能用** |
| C 程序：独立窗口运行（方向键可用） | 弹出真 cmd 窗口。**方向键能用**，但调试体验差一些 |

**推荐做法**：
- 想搞懂**逻辑**（比如为什么消行会错）→ 用第一个，打断点单步看
- 想**玩游戏** → 用第二个，或者直接 play.bat

---

## 打开哪个文件学什么

| 文件 | 内容 | 界面 |
|---|---|---|
| `tetris\steps\step0_hello.c` | 终端画网格 | 静态输出 |
| `tetris\steps\step1_move.c` | 让方块动（重画循环） | 动画 |
| `tetris\steps\step2_board.c` | 画围墙 | 静态 |
| `tetris\steps\step3_rect.c` | **边界检查**（核心） | 静态 |
| `tetris\steps\step4_shapes.c` | 7 种形状 + 旋转 | 静态 |
| `tetris\steps\step5_game.c` | 组装成游戏 | ⚠ 需键盘 |
| `tetris\selftest.c` | 无需键盘自检 | 静态 |
| `tetris\tetris_play.c` | **最终版游戏** | ⚠ 需键盘 |

step0 ~ step4 都是"跑完就停"的演示程序，F5 用集成终端完全没问题，中文也不会乱码。

---

## 中文会乱码吗

**不会**。所有程序启动时都调了：

```c
SetConsoleOutputCP(65001);   /* 切 UTF-8 */
```

编译脚本 `vscode_build.bat` / `vscode_run.bat` 里也加了 `chcp 65001`。

---

## 万一还是有问题

### 任务列表里看不到任务

确认你是打开 **`D:\C语言`** 这个文件夹，而不是 `D:\C语言\tetris`。
`.vscode\tasks.json` 必须在上层才能被读到。

### 提示找不到 cl.exe

检查这个文件是否存在：

```
C:\Program Files\Microsoft Visual Studio\18\Community\VC\Tools\MSVC\14.51.36231\bin\Hostx64\x64\cl.exe
```

如果版本号不一样（比如 `14.52.x`），改一下 `tetris\vscode_build.bat` 和
`vscode_run.bat` 里的 `set "MSVC=..."` 那一行。

### 集成终端里中文乱码

VS Code 默认就是 UTF-8，一般不会。如果真乱了：
`Ctrl+,` → 搜 `terminal.integrated.defaultProfile.windows` → 确认用的是 PowerShell 或 Command Prompt。

### 想确认键盘在哪能收按键

在 cmd 里跑：

```bat
cd D:\C语言\tetris
keytest.exe
```

然后按方向键。它会打印收到的字节值，一看便知。
