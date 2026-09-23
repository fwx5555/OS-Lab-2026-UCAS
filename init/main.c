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
    const uintptr_t app_info_mem = 0x50400000;
    int tasknum = *(volatile int *)app_info_mem;
    task_info_t *src = (task_info_t *)(app_info_mem + 8);

    for (int i = 0; i < tasknum; ++i) {
        tasks[i] = src[i];      // 复制后不再依赖 boot 临时缓冲区
    }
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

    while (1) {
        char taskname[32] = {0};
        int len = 0, ch = -1;//taskname 是存输入名称的 32 字节数组，最多容纳 31 个字符，
        // 最后 1 字节留给字符串结束符 '\0'。len 记录已输入字符数；ch 保存本次读取到的字符

        bios_putstr("task name> ");
        while (1) {
            ch = bios_getchar();
            if (ch == -1) continue;          // 没有按键，不把 -1 当输入
            if (ch == '\r' || ch == '\n') break;//按回车就结束输入。
            if ((ch == 8 || ch == 127) && len > 0) {//退格键编码
                --len;
                bios_putstr("\b \b");
            } else if (len < sizeof(taskname) - 1) {//数组还有空间
                taskname[len++] = (char)ch;
                bios_putchar(ch);
            }
        }
        taskname[len] = '\0';
        bios_putstr("\n\r");//补上 C 字符串结束符，并换行

        uint64_t entry_addr = load_task_img(taskname);//load_task_img 在任务表中查找、从镜像读取对应程序，并返回它的入口地址
        if (entry_addr != 0) {
        void (*app_start)(void);                 // 声明函数指针
        app_start = (void (*)(void))entry_addr;  // 将入口地址赋给它
        app_start();                             // 跳到应用 crt0.S 的 _start
        bios_putstr("\n\rtask returned\n\r");
}
    }

    // Infinite while loop, where CPU stays in a low-power state (QAQQQQQQQQQQQ)
    while (1)
    {
        asm volatile("wfi");
    }

    return 0;
}