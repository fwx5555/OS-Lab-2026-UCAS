#include <os/task.h>
#include <os/string.h>
#include <os/kernel.h>
#include <type.h>

uint64_t load_task_img(int taskid)
{
    /**
     * TODO:
     * 1. [p1-task3] load task from image via task id, and return its entrypoint
     * 2. [p1-task4] load task via task name, thus the arg should be 'char *taskname'
     */
    unsigned int block_id = 1 + 15 * (taskid + 1); // boot 为扇区 0，kernel 为 1~15
    unsigned int load_addr = TASK_MEM_BASE + taskid * TASK_SIZE;
    bios_sd_read(load_addr, 15, block_id); // 内存地址、扇区数、起始扇区
    return load_addr;
}