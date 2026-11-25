/* p4 begin: 任务三与任务四的可重复验收程序 */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

// 测试页数超过内核的 16 个按需驻留槽，运行时会触发换出。
#define CHECK_PAGES 24
// 各进程使用相同起始 VA，每隔 4 KiB 选下一页。
#define CHECK_BASE 0x18000000UL
#define CHECK_PAGE_SIZE 4096UL

static volatile uint64_t *check_page(unsigned page)
{
    // 返回页首的 volatile 指针，保证测试真正进行访存。
    return (volatile uint64_t *)(CHECK_BASE + page * CHECK_PAGE_SIZE);
}

static uint64_t check_value(unsigned page)
{
    // 每页写不同的值，同时带上 PID 以检查进程间的数据隔离。
    return 0x548e00001000ULL + page * 17 + sys_getpid();
}

static int check_swap(int wait_for_peer)
{
    // 先写完所有测试页，让内核为尚未映射的地址处理写缺页。
    for (unsigned page = 0; page < CHECK_PAGES; ++page)
        *check_page(page) = check_value(page);

    // peer 模式先等待，让第二个进程有机会访问同一组虚拟地址。
    if (wait_for_peer)
        sys_sleep(2);

    // swap 按正序读，peer 按倒序读，两种顺序都逐页校验。
    for (unsigned index = 0; index < CHECK_PAGES; ++index) {
        unsigned page = wait_for_peer ? CHECK_PAGES - 1 - index : index;
        // 发现任意一页读回的值不对，就返回测试失败。
        if (*check_page(page) != check_value(page))
            return -1;
    }
    return 0;
}

// volatile 的启动标志和共享结果供主、子线程互相观察。
static volatile int worker_started;
static volatile int shared_value;
// 主、子线程用同一个互斥锁编号。
static int mutex;

static void worker(void *argument)
{
    // 主线程持锁时，子线程无权解锁。
    sys_mutex_release(mutex);
    // 标记越权解锁尝试已完成，随后按正常途径竞争互斥锁。
    worker_started = 1;
    sys_mutex_acquire(mutex);
    // 取得锁后才把参数写进共享变量，写完立即释放锁。
    shared_value = (int)(uintptr_t)argument;
    sys_mutex_release(mutex);
}

static int check_thread(void)
{
    // 保存新线程的 TID，主线程另留一个栈变量用于检查栈是否独立。
    pthread_t thread;
    volatile int parent_local = 19;
    // 用固定 key 取得锁编号，主线程先持锁再启动子线程。
    mutex = sys_mutex_init(907);
    sys_mutex_acquire(mutex);
    pthread_create(&thread, worker, (void *)42);
    // 线程没建起来时先退还主线程持有的锁。
    if (thread <= 0) {
        sys_mutex_release(mutex);
        return -1;
    }

    // 等待子线程跑到加锁前的位置，期间主动让出 CPU。
    while (!worker_started)
        sys_yield();
    // 留出调度时间，验证子线程在父线程持锁期间仍无法写共享变量。
    sys_sleep(1);
    // 解锁前记录共享变量有没有被修改，再让子线程有机会取得锁。
    int was_locked = shared_value == 0;
    sys_mutex_release(mutex);
    // 检查互斥、join、共享值和主栈变量，第二次 join 应该失败。
    return was_locked && pthread_join(thread) == 0 && shared_value == 42 &&
           parent_local == 19 && pthread_join(thread) == -1 ? 0 : -1;
}

int main(int argc, char **argv)
{
    // thread 模式执行线程测试，在应用输出区打印结果。
    if (argc == 2 && !strcmp(argv[1], "thread")) {
        int status = check_thread();
        // 把结果放在约定行，status 为 0 时打印 OK。
        sys_move_cursor(0, 15);
        printf("P4_THREAD_%s\n", status ? "FAIL" : "OK");
        return status;
    }

    // swap 和 peer 用同一换页用例，peer 启用等待与倒序校验。
    if (argc == 2 && (!strcmp(argv[1], "swap") || !strcmp(argv[1], "peer"))) {
        int peer = !strcmp(argv[1], "peer");
        int status = check_swap(peer);
        // 两种模式放在不同行，并带上进程号方便同时对照。
        sys_move_cursor(0, 13 + peer);
        printf("P4_%s_%s pid=%d\n", peer ? "PEER" : "SWAP",
               status ? "FAIL" : "OK", sys_getpid());
        return status;
    }

    // 参数没匹配用例时在上方给出使用方法。
    sys_move_cursor(0, 13);
    printf("Usage: exec p4check swap|peer|thread &\n");
    return 1;
}
/* p4 end */
