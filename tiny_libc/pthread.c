#include <pthread.h>

/* p4 begin: 线程入口正常 return 时，只退出本线程 */
#include <unistd.h>

static void p4_thread_return(void)
{
    sys_thread_exit();
    for (;;)
        sys_yield();
}
/* p4 end */

/* TODO:[P4-task4] pthread_create/wait */
void pthread_create(pthread_t *thread,
                   void (*start_routine)(void*),
                   void *arg)
{
    /* TODO: [p4-task4] implement pthread_create */
    /* p4 begin: 返回 TID，失败时为 -1 */
    if (thread)
        *thread = sys_thread_create(start_routine, arg, p4_thread_return);
    /* p4 end */
}

int pthread_join(pthread_t thread)
{
    /* TODO: [p4-task4] implement pthread_join */
    /* p4 begin: 等待同进程指定线程退出 */
    return sys_thread_join(thread);
    /* p4 end */
}
