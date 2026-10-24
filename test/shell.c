/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *            Copyright (C) 2018 Institute of Computing Technology, CAS
 *               Author : Han Shukai (email : hanshukai@ict.ac.cn)
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *                  The shell acts as a task running in user mode.
 *       The main function is to make system calls through the user's output.
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this
 * software and associated documentation files (the "Software"), to deal in the Software
 * without restriction, including without limitation the rights to use, copy, modify,
 * merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
 * persons to whom the Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * */

#include <stdio.h>
#include <stdint.h>
#include <unistd.h>
#include <string.h>
#include <ctype.h>

#define SHELL_BEGIN 20

int main(void)
{
    sys_move_cursor(0, SHELL_BEGIN);
    printf("------------------- COMMAND -------------------\n");
    printf("> root@UCAS_OS: ");

    while (1)
    {
        // TODO [P3-task1]: call syscall to read UART port



        static char line[128]; // [P3修改] 整行缓冲；static 让多次 while 迭代保留已输入内容。
        static int length = 0; // [P3修改] 已保存字符数，始终给 NUL 留一格。
        static int command_row = SHELL_BEGIN + 1; // [P3修改] 命令区从分割线下一行开始。
        static int last_was_cr = 0; // [P3修改] 串口 CRLF 只当一次回车处理。
        int ch = sys_getchar(); // [P3修改] 通过 ecall 轮询 UART，不能在 U 态直接读硬件。
        if (ch == -1) continue; // [P3修改] 暂无字符，保留缓冲等下一轮。
        if (ch == '\n' && last_was_cr) { last_was_cr = 0; continue; } // [P3修改] 跳过 CR 后紧跟的 LF。
        last_was_cr = ch == '\r'; // [P3修改] 记录这一字符是否为 CR。
        if (ch == 8 || ch == 127) { // [P3修改] 两种常见退格码都支持。
            if (length > 0) { --length; printf("\b"); } // [P3修改] 不允许删掉命令提示符。
            continue; // [P3修改] 退格不触发命令执行。
        } // [P3修改] 与本块的流程和接口配套。
        if (ch != '\r' && ch != '\n') { // [P3修改] 普通可打印字符加入当前行。
            if (ch >= 32 && ch < 127 && length < sizeof(line) - 1) { // [P3修改] 有界整行输入。
                line[length++] = ch; // [P3修改] 保存命令文本。
                printf("%c", ch); // [P3修改] 逐字回显输入。
            } // [P3修改] 与本块的流程和接口配套。
            continue; // [P3修改] 只有回车才解析完整命令。
        } // [P3修改] 与本块的流程和接口配套。
        line[length] = 0; // [P3修改] 字符串以 NUL 结束，供 strcmp 和 exec 使用。
        printf("\n"); // [P3修改] 光标移到输出行。



// TODO [P3-task1]: parse input
        // note: backspace maybe 8('\b') or 127(delete)



        char *words[18]; // [P3修改] command + 最多 16 个 argv + 可选后台标记。
        int count = 0; // [P3修改] 本行实际单词数。
        char *p = line; // [P3修改] 在本行内部用 NUL 分隔空白，不额外分配字符串。
        while (*p && count < 18) { // [P3修改] 按空格/制表符切分参数。
            while (*p == ' ' || *p == '\t') ++p; // [P3修改] 跳过连续空白。
            if (!*p) break; // [P3修改] 行末结束。
            words[count++] = p; // [P3修改] 记录本词起点。
            while (*p && *p != ' ' && *p != '\t') ++p; // [P3修改] 找本词终点。
            if (*p) *p++ = 0; // [P3修改] 切断本词并准备扫描下一个。
        } // [P3修改] 与本块的流程和接口配套。





        // TODO [P3-task1]: ps, exec, kill, clear



        if (count && !strcmp(words[0], "ps")) { // [P3修改] ps 显示进程与实际运行核。
            sys_ps(); // [P3修改] 内核只查看 PCB，不由 Shell 猜进程状态。
        } else if (count && !strcmp(words[0], "exec")) { // [P3修改] exec 程序名 参数... [&]。
            int background = count > 2 && !strcmp(words[count - 1], "&"); // [P3修改] 末尾 & 不传给子进程。
            int argc = count - 1 - background; // [P3修改] argc 包含程序名，但不包括 exec 和 &。
            if (argc < 1 || argc > 16) printf("usage: exec name [args] [&]\n"); // [P3修改] 与内核的参数上限配套。
            else { // [P3修改] 内核会深拷贝整张参数表，下一行输入可复用 line。
                pid_t pid = sys_exec(words[1], argc, &words[1]); // [P3修改] 按名称创建进程。
                if (!pid) printf("exec failed\n"); // [P3修改] 不存在或资源不足按接口报告。
                else if (!background) sys_waitpid(pid); // [P3修改] 默认前台等待；后台则立即给新提示符。
            } // [P3修改] 与本块的流程和接口配套。
        } else if (count && !strcmp(words[0], "kill")) { // [P3修改] kill 后面必须是十进制 PID。
            int pid = 0; // [P3修改] 不额外引入未包含的库函数。
            int valid = count == 2 && *words[1]; // [P3修改] 只能有一个非空 PID 参数。
            if (valid) for (char *digit = words[1]; *digit; ++digit) { // [P3修改] 逐位解析数字。
                if (*digit < '0' || *digit > '9') { valid = 0; break; } // [P3修改] 拒绝非数字。
                pid = pid * 10 + *digit - '0'; // [P3修改] 十进制累加。
            } // [P3修改] 与本块的流程和接口配套。
            if (!valid || pid <= 0) printf("usage: kill pid\n"); // [P3修改] idle 不作为用户进程杀死。
            else printf("kill %d: %s\n", pid, sys_kill(pid) ? "done" : "not found"); // [P3修改] 报告真实结果。
        } else if (count && !strcmp(words[0], "clear")) { // [P3修改] 没有额外改用户库框架接口，Shell 用既有输出 API 清屏。
            register long clear_no asm("a7") = 24; // [P3修改] tiny_libc/include/syscall.h 中 SYSCALL_CLEAR=24，使用框架已有清屏服务。
            register long clear_result asm("a0") = 0; // [P3修改] a0 是 ecall 返回值槽，此处不需要额外参数。
            asm volatile("ecall" : "+r"(clear_result) : "r"(clear_no) : "memory"); // [P3修改] 直接走已有内核 screen_clear，连物理终端残留也清除；不新增非TODO用户库函数。
            command_row = SHELL_BEGIN + 1; // [P3修改] 清屏后命令输入从分隔线下一行重新开始。
            sys_move_cursor(0, SHELL_BEGIN); // [P3修改] 重绘命令区分隔线。
            printf("------------------- COMMAND -------------------"); // [P3修改] 与框架首屏风格保持一致。
        } else if (count) { // [P3修改] 无法识别的命令不应误执行。
            printf("unknown command: %s\n", words[0]); // [P3修改] 给用户明确反馈。
        } // [P3修改] 与本块的流程和接口配套。
        length = 0; // [P3修改] 下一条命令从空缓冲开始。
        if (!(count && !strcmp(words[0], "clear"))) command_row += 3; // [P3修改] 普通命令下移三行；clear 已把输入行重置，不再额外下移。
        if (command_row >= 44) { // [P3修改] 到屏幕底部前清理下半屏，避免框架光标增长到第 50 行。
            for (int row = SHELL_BEGIN + 1; row < 50; ++row) { sys_move_cursor(0, row); printf("                                                                               "); } // [P3修改] 仅清命令区，不影响任务输出。
            command_row = SHELL_BEGIN + 1; // [P3修改] 从命令区顶部继续。
        } // [P3修改] 与本块的流程和接口配套。
        sys_move_cursor(0, command_row); // [P3修改] 前台子进程结束也回到 Shell 自己的输入行。
        printf("> root@UCAS_OS: "); // [P3修改] 每条完整命令后打印新提示符。





        /************************************************************/
        /* Do not touch this comment. Reserved for future projects. */
        /************************************************************/    
    }

    return 0;
}
