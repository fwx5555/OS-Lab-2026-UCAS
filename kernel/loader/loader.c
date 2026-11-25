#include <os/task.h>
#include <os/string.h>
#include <os/kernel.h>
#include <type.h>

/* p4 begin: 按名称装载 ELF 数据，按物理页边界和 SD 扇区分段拷贝 */
#include <os/mm.h>

// 用扇区对齐的临时缓冲接收 BIOS 数据，再复制到目标页。
static uint8_t sector_buffer[SECTOR_SIZE] __attribute__((aligned(SECTOR_SIZE)));

// 装载时显式传入子进程根表，程序段直接映射进该地址空间。
uint64_t load_task_img(const char *taskname, uintptr_t pgdir)
{
    /**
     * TODO:
     * 1. [p1-task3] load task from image via task id, and return its entrypoint
     * 2. [p1-task4] load task via task name, thus the arg should be 'char *taskname'
     */

    // 先留空结果，找到同名的目录项时再记下它。
    const task_info_t *task = 0;

    for (unsigned index = 0; index < p4_task_count; ++index) {
        if (strcmp(taskname, tasks[index].name) == 0) {
            task = &tasks[index];
            break;
        }
    }
    // 要求内存尺寸容得下文件数据，段地址按页对齐且不得碰到用户栈。
    if (!task || !task->memsz || task->size > task->memsz ||
        task->entry < PAGE_SIZE || task->entry % PAGE_SIZE ||
        task->entry >= USER_STACK_ADDR ||
        task->memsz > USER_STACK_ADDR - task->entry)
        return 0;

    // 把 ELF 的三种权限位翻成 Sv39 叶项使用的读、写、取指位。
    const unsigned pf_read = 4, pf_write = 2, pf_exec = 1;
    unsigned flags = ((task->flags & pf_read) ? _PAGE_READ : 0) |
                     ((task->flags & pf_write) ? _PAGE_WRITE : 0) |
                     ((task->flags & pf_exec) ? _PAGE_EXEC : 0);
    // 入口必须能执行，Sv39 不允许只有写权限而没有读权限。
    if (!(flags & _PAGE_EXEC) ||
        ((flags & _PAGE_WRITE) && !(flags & _PAGE_READ)))
        return 0;

    // 按内存尺寸逐页建立映射，新分配的页已经清零。
    for (uint64_t mapped = 0; mapped < task->memsz; mapped += PAGE_SIZE) {
        uintptr_t frame = p4_map_user_page(task->entry + mapped, pgdir, flags);
        if (!frame)
            return 0;

        // 记录当前页已填多少字节，文件数据用完就停止拷贝。
        unsigned copied = 0;
        while (copied < PAGE_SIZE && mapped + copied < task->size) {
            // 用段在镜像中的起点和页内进度，找这批数据所在的扇区与偏移。
            unsigned image_pos = task->offset + mapped + copied;
            unsigned skip = image_pos % SECTOR_SIZE;
            unsigned count = SECTOR_SIZE - skip;
            // 把本次复制量压到页剩余空间和文件段剩余长度以内。
            if (count > PAGE_SIZE - copied)
                count = PAGE_SIZE - copied;
            if (count > task->size - mapped - copied)
                count = task->size - mapped - copied;
            // 读盘传扇区缓冲的物理地址，一次只读一个扇区。
            if (bios_sd_read(kva2pa((uintptr_t)sector_buffer), 1,
                            image_pos / SECTOR_SIZE) < 0)
                return 0;
            // 跳过扇区前缀，把实际需要的部分接到当前页尾。
            memcpy((uint8_t *)(frame + copied), sector_buffer + skip, count);
            copied += count;
        }
    }

    // 全部页映射成功并填好数据后，返回用户入口虚拟地址。
    return task->entry;
}
/* p4 end */
