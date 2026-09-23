#include <common.h>
#include <asm.h>
#include <os/kernel.h>
#include <os/task.h>
#include <os/string.h>
#include <os/loader.h>
#include <type.h>

#define VERSION_BUF 50

int version = 2; // version must between 0 and 9
char buf[VERSION_BUF];

// Task info array
task_info_t tasks[TASK_MAXNUM];

static int bss_check(void)
{
    for (int i = 0; i < VERSION_BUF; ++i)
    {
        if (buf[i] != 0)
        {
            return 0;
        }
    }
    return 1;
}

static void init_jmptab(void)
{
    volatile long (*(*jmptab))() = (volatile long (*(*))())KERNEL_JMPTAB_BASE;

    jmptab[CONSOLE_PUTSTR]  = (long (*)())port_write;
    jmptab[CONSOLE_PUTCHAR] = (long (*)())port_write_ch;
    jmptab[CONSOLE_GETCHAR] = (long (*)())port_read_ch;
    jmptab[SD_READ]         = (long (*)())sd_read;
}

static void init_task_info(void)
{
    // TODO: [p1-task4] Init 'tasks' array via reading app-info sector
    // NOTE: You need to get some related arguments from bootblock first

}

/************************************************************/
/* Do not touch this comment. Reserved for future projects. */
/************************************************************/

int main(void)
{
    // Check whether .bss section is set to zero
    int check = bss_check();

    // Init jump table provided by kernel and bios(ΦωΦ)
    init_jmptab();

    // Init task information (〃'▽'〃)
    init_task_info();

    // Output 'Hello OS!', bss check result and OS version
    char output_str[] = "bss check: _ version: _\n\r";
    char output_val[2] = {0};
    int i, output_val_pos = 0;

    output_val[0] = check ? 't' : 'f';
    output_val[1] = version + '0';
    for (i = 0; i < sizeof(output_str); ++i)
    {
        buf[i] = output_str[i];
        if (buf[i] == '_')
        {
            buf[i] = output_val[output_val_pos++];
        }
    }

    bios_putstr("Hello OS!\n\r");
    bios_putstr(buf);

    // TODO: Load tasks by either task id [p1-task3] or task name [p1-task4],
    //   and then execute them.
    int tasknum = *(volatile int *)0x502001f8; // boot 扇区尾写入的任务总数
    while (1) {
        int taskid = 0, has_digit = 0, valid = 1;//重置累计编号、是否出现数字、输入是否合法
        bios_putstr("task id> ");
        while (1) {
            int ch = bios_getchar();
            if (ch == -1) continue;//暂时没有字符
            if (ch == '\r' || ch == '\n') break;//遇到回车或换行结束本次编号输入
            if (ch >= '0' && ch <= '9') {
                has_digit = 1;
                taskid = taskid * 10 + ch - '0';//逐位转成十进制编号
                bios_putchar(ch);
            } else {
                valid = 0;
            }
        }
        bios_putstr("\n\r");
        if (!has_digit || !valid || taskid >= tasknum) {//空输入、含非法字符、或越过实际任务数
            bios_putstr("invalid task id\n\r");
            continue;
        }
        uint64_t entry_addr = load_task_img(taskid);  // 先把应用读进内存，拿到入口地址
        void (*app_start)(void);                       // 声明一个指向函数的变量
        app_start = (void (*)(void))entry_addr;         // 把地址交给它
        app_start();                                    // 从应用入口开始运行 //跳入应用 crt0 的 _start
        bios_putstr("\n\rtask returned\n\r");
    }

    // Infinite while loop, where CPU stays in a low-power state (QAQQQQQQQQQQQ)
    while (1)
    {
        asm volatile("wfi");
    }

    return 0;
}