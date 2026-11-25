#ifndef __INCLUDE_TASK_H__
#define __INCLUDE_TASK_H__

#include <type.h>
/* p4 begin: 与镜像生成器、bootblock 共用记录大小 */
#include <os/image_layout.h>
/* p4 end */

#define TASK_MEM_BASE    0x52000000
#define TASK_MAXNUM      16
#define TASK_SIZE        0x10000


#define SECTOR_SIZE 512
#define NBYTES2SEC(nbytes) (((nbytes) / SECTOR_SIZE) + ((nbytes) % SECTOR_SIZE != 0))

/* TODO: [p1-task4] implement your own task_info_t! */
typedef struct {
    char name[32];       // image 里保存的程序名
    uint32_t offset;     // 相对 image 开头的字节偏移
    uint32_t size;       // ELF 中真正写入 image 的字节数
    uint64_t entry;      // 链接器给出的运行入口
    /* p4 begin: ELF 加载段内存长度和权限 */
    uint32_t memsz;
    uint32_t flags;
    /* p4 end */
} task_info_t;

extern task_info_t tasks[TASK_MAXNUM];
/* p4 begin: boot 传入的应用数量与 swap 起始扇区 */
_Static_assert(sizeof(task_info_t) == P4_TASK_RECORD_BYTES, "image task record layout");
extern unsigned p4_task_count;
extern unsigned p4_swap_sector;
/* p4 end */

#endif
