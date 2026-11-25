#ifndef __INCLUDE_LOADER_H__
#define __INCLUDE_LOADER_H__

#include <type.h>

/* p4 begin: 按名称把程序装载到指定用户页表 */
uint64_t load_task_img(const char *taskname, uintptr_t pgdir);
/* p4 end */

#endif