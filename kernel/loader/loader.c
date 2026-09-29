#include <os/task.h>
#include <os/string.h>
#include <os/kernel.h>
#include <type.h>

uint64_t load_task_img(char *taskname)
{
    /**
     * TODO:
     * 1. [p1-task3] load task from image via task id, and return its entrypoint
     * 2. [p1-task4] load task via task name, thus the arg should be 'char *taskname'
     */

    int tasknum = *(volatile int *)0x50400000;
    task_info_t *task = 0;

    for (int i = 0; i < tasknum; ++i) {
        if (strcmp(taskname, tasks[i].name) == 0) {
            task = &tasks[i];
            break;
        }
    }
    if (task == 0) return 0;
    uint32_t in_sector = task->offset % SECTOR_SIZE;
    uint32_t block_id = task->offset / SECTOR_SIZE;
    uint32_t blocks = NBYTES2SEC(in_sector + task->size);
    uint8_t *load_addr = (uint8_t *)(uintptr_t)task->entry;

    // 先按扇区读；应用未对齐时，再丢掉扇区前缀
    bios_sd_read((unsigned)(uintptr_t)load_addr, blocks, block_id);
    if (in_sector != 0) {
        memcpy(load_addr, load_addr + in_sector, task->size);
    }

    return task->entry;
}
