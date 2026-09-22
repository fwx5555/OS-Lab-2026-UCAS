#ifndef __INCLUDE_TASK_H__
#define __INCLUDE_TASK_H__

#include <type.h>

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
} task_info_t;

extern task_info_t tasks[TASK_MAXNUM];

#endif
