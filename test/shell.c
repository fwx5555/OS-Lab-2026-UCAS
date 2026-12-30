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


        static char line[128]; 
        static int length = 0; 
        static int command_row = SHELL_BEGIN + 1; 
        static int last_was_cr = 0; //标记上一个收到的是不是回车
        int ch = sys_getchar(); 
        
        if (ch == -1) continue; // 无字符
        
        if (ch == '\n' && last_was_cr) { last_was_cr = 0; continue; } //跳过回车后的换行
        last_was_cr = ch == '\r'; 
        if (ch == 8 || ch == 127) { //两种退格码
            if (length > 0) { --length; printf("\b"); } 
            continue; 
        }

        if (ch != '\r' && ch != '\n') { 
            if (ch >= 32 && ch < 127 && length < sizeof(line) - 1) { //给最后的字符串结束标记留一个位置
                line[length++] = ch; 
                printf("%c", ch); 
            } 
            continue;
        } 
        line[length] = 0; //字符串以0结束
        printf("\n"); 



// TODO [P3-task1]: parse input
        // note: backspace maybe 8('\b') or 127(delete)

        char *words[18]; //command + 16参数 +&，指针。
        int count = 0; //实际单词数。
        char *p = line; //指向字符指针
        while (*p && count < 18) { 
            while (*p == ' ' || *p == '\t') ++p; //   跳过空白。
            if (!*p) break; // 0，结束,
            words[count++] = p; //   记录本词起点。
            while (*p && *p != ' ' && *p != '\t') ++p; //   找本词终点。
            if (*p) *p++ = 0; //   切断本词并准备扫描下一个。
        } //


        // TODO [P3-task1]: ps, exec, kill, clear


        if (count && !strcmp(words[0], "ps")) { 
            for (int row = SHELL_BEGIN + 1; row < 50; ++row) { // [P3修改] 只清理下方命令区，保留上方测试输出。
                sys_move_cursor(0, row); // [P3修改] 定位命令区的一行。
                printf("                                                                               "); // [P3修改] 擦除旧命令和旧进程表。
            } // [P3修改] 命令区清理完成。
            sys_move_cursor(0, SHELL_BEGIN + 1); // [P3修改] ps命令和结果从分隔线下方开始。
            printf("> root@UCAS_OS: ps\n"); // [P3修改] 保留命令回显，表头接在下一行。
            /* p4 begin: 下方命令区内，提示符紧接实际的 ps 表格 */
            command_row = sys_ps() - 3; // 抵消本轮末尾统一的 +3。
            /* p4 end */
        } 
        else if (count && !strcmp(words[0], "exec")) { 
            int background = count > 2 && !strcmp(words[count - 1], "&"); //是否&
            int argc = count - 1 - background; 
            if (argc < 1 || argc > 16) printf("usage: exec name [args] [&]\n"); 
            else {
                pid_t pid = sys_exec(words[1], argc, &words[1]); //最后一个是words[1] 这个数组元素的地址
                if (!pid) printf("exec failed\n");
                else { 
                    printf("Info: execute %s successfully, pid = %d\n", words[1], pid); 
                    if (!background) sys_waitpid(pid); 
                } //无&就等待
            } 
        } 
        else if (count && !strcmp(words[0], "kill")) { 
            int pid = 0; 
            int valid = count == 2 && *words[1]; //目前输入格式是否有效
            if (valid)
             for (char *digit = words[1]; *digit; ++digit) { //   解析数字。
                if (*digit < '0' || *digit > '9') { valid = 0; break; } //   拒绝非数字
                pid = pid * 10 + *digit - '0'; //把字符数字变成数值整数
            } 
            if (!valid || pid <= 0) printf("usage: kill pid\n"); 
            else printf("kill %d: %s\n", pid, sys_kill(pid) ? "done" : "not found"); 
        } 
        else if (count && !strcmp(words[0], "clear")) { 
            register long clear_no asm("a7") = 24;//系统调用编号
            register long clear_result asm("a0") = 0; //ecall 返回值槽，此处不需要额外参数。
            asm volatile("ecall" : "+r"(clear_result) : "r"(clear_no) : "memory");
            command_row = SHELL_BEGIN + 1; //   清屏后命令输入从分隔线下一行重新开始。
            sys_move_cursor(0, SHELL_BEGIN); //   重绘命令区分隔线。
            printf("------------------- COMMAND -------------------"); 
        } 
        /* p6 begin: 复用原来的分词，文件命令在下方命令区输出。 */
        else if (count) {
            char *op = words[0];
            int rc = -1, known = 1;
            /* 为长输出提前换屏，避免命令执行后立刻清掉验收结果。 */
            if (command_row >= 31 && (!strcmp(op, "ls") || !strcmp(op, "cat") ||
                !strcmp(op, "statfs") || !strcmp(op, "mkfs"))) {
                for (int row = SHELL_BEGIN + 1; row < 50; ++row) {
                    sys_move_cursor(0, row);
                    printf("                                                                               ");
                }
                command_row = SHELL_BEGIN + 1;
                sys_move_cursor(0, command_row);
                printf("> root@UCAS_OS:");
                for (int i = 0; i < count; ++i) printf(" %s", words[i]);
                printf("\n");
            }
            if (!strcmp(op, "ls")) {
                int detail = count > 1 && !strcmp(words[1], "-l");
                int i = 1 + detail;
                if (count <= i + 1)
                    rc = p6_ls_rows(count == i ? NULL : words[i], detail);
            } else if (count == 1 && !strcmp(op, "mkfs")) {
                rc = sys_mkfs();
            } else if (count == 1 && !strcmp(op, "statfs")) rc = sys_statfs();
            else if (count == 2 && !strcmp(op, "cd")) rc = sys_cd(words[1]);
            else if (count == 2 && !strcmp(op, "mkdir")) rc = sys_mkdir(words[1]);
            else if (count == 2 && !strcmp(op, "rmdir")) rc = sys_rmdir(words[1]);
            else if (count == 2 && !strcmp(op, "touch")) rc = sys_touch(words[1]);
            else if (count == 2 && !strcmp(op, "cat")) rc = p6_cat_rows(words[1]);
            else if (count == 2 && !strcmp(op, "rm")) rc = sys_rm(words[1]);
            else if (count == 3 && !strcmp(op, "ln")) rc = sys_ln(words[1], words[2]);
            else known = 0;
            if (known && rc < 0) printf("%s failed\n", op);
            if (rc > 2) command_row += rc - 2;
            /* p6 end */
            if (!known) printf("unknown command: %s\n", words[0]);
        } 
        length = 0; 
        if (!(count && !strcmp(words[0], "clear"))) command_row += 3; 
        //下移三行
        if (command_row >= 44) { //   到屏幕底部前清理下半屏
            for (int row = SHELL_BEGIN + 1; row < 50; ++row) { sys_move_cursor(0, row); printf("                                                                               "); } 
            //  清命令区
            command_row = SHELL_BEGIN + 1; //   从命令区顶部继续。
        } 
        sys_move_cursor(0, command_row); //把光标移动到下一条命令要输入的位置
        printf("> root@UCAS_OS: "); 





        /************************************************************/
        /* Do not touch this comment. Reserved for future projects. */
        /************************************************************/    
    }

    return 0;
}
