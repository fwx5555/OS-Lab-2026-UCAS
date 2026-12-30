/* Project 6 A-core 互测，任务书表 P6-6 第 1～6 项。
 * exec fscheck 跑全部；exec fscheck 5 只跑第 5 项，其他编号同理。
 * 从空闲目录启动。只创建自己的 p6check；若已存在则停止，不删除旧内容。
 * 第 2、5、6 项还要对比 BEFORE 和 AFTER 中已用块数、inode 数，二者都应恢复。
 * 遵循 P6 统一接口。状态成功为 0，失败为 -1。允许短读和短写，单独检查 EOF。
 */
#include <stdio.h>
#include <unistd.h>

#define OK(rc)  ((rc) == 0)
#define ERR(rc) ((rc) == -1)
#define CHECK(expr) do { if (!(expr)) { \
    printf("[fscheck] FAIL test=%d line=%d\n", test_id, __LINE__); \
    return 1; \
} } while (0)

#define LEN 9001
#define FAR (128 * 1024 * 1024)
static char out[LEN], in[LEN];
static int test_id;

/* 一次调用可能只完成部分数据。按实际返回值移动缓冲区指针。
 * 还需要数据时遇到 EOF、写入无进展或返回值越界，立即报错，防止死循环。
 * 预期 EOF 和非法操作的测试直接检查系统调用的原始返回值。
 */
static int read_exact(int fd, char *buf, int count)
{
    int done = 0;
    while (done < count) {
        int n = sys_read(fd, buf + done, count - done);
        if (n <= 0 || n > count - done)
            return -1;
        done += n;
    }
    return 0;
}

static int write_all(int fd, const char *buf, int count)
{
    int done = 0;
    while (done < count) {
        int n = sys_write(fd, buf + done, count - done);
        if (n <= 0 || n > count - done)
            return -1;
        done += n;
    }
    return 0;
}

/* 1. 不对齐读写并跨块覆盖，检查修改区域及两边未修改的字节。 */
static int cross_block(void)
{
    CHECK(OK(sys_touch("cross")));
    int fd = sys_open("cross", O_RDWR);
    CHECK(fd >= 0);
    CHECK(sys_lseek(fd, 509, SEEK_SET) == 509);
    CHECK(write_all(fd, out, LEN) == 0);
    CHECK(sys_lseek(fd, 4093, SEEK_SET) == 4093);
    CHECK(write_all(fd, "01234567", 8) == 0);
    CHECK(sys_lseek(fd, 509, SEEK_SET) == 509);
    CHECK(read_exact(fd, in, LEN) == 0);
    for (int i = 0; i < LEN; ++i) {
        int j = i + 509 - 4093;
        CHECK(in[i] == (j >= 0 && j < 8 ? "01234567"[j] : out[i]));
    }
    CHECK(sys_read(fd, in, 1) == 0);
    sys_close(fd);
    CHECK(OK(sys_rm("cross")));
    return 0;
}

/* 2. 每轮都写入数据，避免只测试空文件的 inode 回收。 */
static int recycle(void)
{
    for (int i = 0; i < 10; ++i) {
        CHECK(OK(sys_mkdir("tmp")));
        CHECK(OK(sys_cd("tmp")));
        CHECK(OK(sys_touch("item")));
        int fd = sys_open("item", O_RDWR);
        CHECK(fd >= 0 && write_all(fd, out, LEN) == 0);
        sys_close(fd);
        CHECK(OK(sys_rm("item")));
        CHECK(ERR(sys_open("item", O_RDONLY)));
        CHECK(OK(sys_cd("..")));
        CHECK(OK(sys_rmdir("tmp")));
    }
    return 0;
}

/* 3. 失败应返回错误，且不能破坏已有文件或让内核停止。 */
static int errors(void)
{
    CHECK(ERR(sys_open("absent", O_RDONLY)));
    CHECK(ERR(sys_rmdir("absent")));
    CHECK(ERR(sys_rm("absent")));
    CHECK(OK(sys_mkdir("dir")) && ERR(sys_mkdir("dir")));
    CHECK(OK(sys_touch("file")) && ERR(sys_touch("file")));
    CHECK(ERR(sys_read(-1, in, 1)) && ERR(sys_write(-1, out, 1)));
    int fd = sys_open("file", O_RDONLY);
    CHECK(fd >= 0 && ERR(sys_write(fd, out, 1)));
    sys_close(fd);
    CHECK(ERR(sys_read(fd, in, 1)));
    CHECK(OK(sys_rm("file")) && OK(sys_rmdir("dir")));
    return 0;
}

/* 4. 通过唯一标记文件确认走到了正确目录，而不仅仅是 cd 返回了成功。 */
static int paths(void)
{
    CHECK(OK(sys_mkdir("a")) && OK(sys_cd("a")));
    CHECK(OK(sys_mkdir("b")) && OK(sys_cd("./b")));
    CHECK(OK(sys_touch("mark")));
    CHECK(OK(sys_cd("../..")));
    CHECK(ERR(sys_rmdir("a")));
    CHECK(OK(sys_cd("./a/b/../b")));
    CHECK(OK(sys_rm("mark")));
    CHECK(OK(sys_cd("..")) && OK(sys_rmdir("b")));
    CHECK(OK(sys_cd("..")) && OK(sys_rmdir("a")));
    return 0;
}

/* 5. 删原名后经一个别名写，再从另一个读，排除复制内容冒充硬链接。 */
static int links(void)
{
    CHECK(OK(sys_touch("orig")));
    int fd = sys_open("orig", O_RDWR);
    CHECK(fd >= 0 && write_all(fd, "AB", 2) == 0);
    sys_close(fd);
    CHECK(OK(sys_ln("orig", "one")) && OK(sys_ln("orig", "two")));
    CHECK(OK(sys_rm("orig")) && ERR(sys_open("orig", O_RDONLY)));
    fd = sys_open("one", O_RDWR);
    in[0] = in[1] = 0;
    CHECK(fd >= 0 && read_exact(fd, in, 2) == 0);
    CHECK(in[0] == 'A' && in[1] == 'B');
    CHECK(sys_lseek(fd, 1, SEEK_SET) == 1 && write_all(fd, "Z", 1) == 0);
    sys_close(fd);
    CHECK(OK(sys_rm("one")));
    fd = sys_open("two", O_RDONLY);
    in[0] = in[1] = 0;
    CHECK(fd >= 0 && read_exact(fd, in, 2) == 0);
    CHECK(in[0] == 'A' && in[1] == 'Z');
    sys_close(fd);
    CHECK(OK(sys_rm("two")) && ERR(sys_open("two", O_RDONLY)));
    return 0;
}

/* 6. 同时覆盖常见的 8/12 个直接块布局；不要求对方使用特定数量的直接块。 */
static int sparse(void)
{
    static const int pos[] = {0, 8 * 4096 - 2, 12 * 4096 - 2,
                              (8 + 1024) * 4096 - 2, (12 + 1024) * 4096 - 2, FAR};
    int count = sizeof(pos) / sizeof(pos[0]);
    CHECK(OK(sys_touch("big")));
    int fd = sys_open("big", O_RDWR);
    CHECK(fd >= 0);
    for (int i = 0; i < count; ++i) {
        CHECK(sys_lseek(fd, pos[i], SEEK_SET) == pos[i]);
        CHECK(write_all(fd, out + 4 * i, 4) == 0);
    }
    sys_close(fd);
    fd = sys_open("big", O_RDONLY);
    CHECK(fd >= 0 && sys_lseek(fd, -4, SEEK_END) == FAR);
    CHECK(sys_lseek(fd, -16, SEEK_CUR) == FAR - 16);
    for (int i = 0; i < 16; ++i)
        in[i] = 1;
    CHECK(read_exact(fd, in, 16) == 0);
    for (int i = 0; i < 16; ++i)
        CHECK(in[i] == 0);
    CHECK(sys_lseek(fd, FAR / 2, SEEK_SET) == FAR / 2);
    for (int i = 0; i < LEN; ++i)
        in[i] = 1;
    CHECK(read_exact(fd, in, LEN) == 0);
    for (int i = 0; i < LEN; ++i)
        CHECK(in[i] == 0);
    for (int i = 0; i < count; ++i) {
        CHECK(sys_lseek(fd, pos[i], SEEK_SET) == pos[i]);
        CHECK(read_exact(fd, in, 4) == 0);
        for (int j = 0; j < 4; ++j)
            CHECK(in[j] == out[4 * i + j]);
    }
    CHECK(sys_read(fd, in, 1) == 0);
    sys_close(fd);
    CHECK(OK(sys_rm("big")) && ERR(sys_open("big", O_RDONLY)));
    return 0;
}

int main(int argc, char **argv)
{
    static int (*const cases[])(void) = {cross_block, recycle, errors, paths, links, sparse};
    static const char *const names[] = {"unaligned I/O", "recycle x10", "errors",
                                        "nested paths", "hard links", "sparse 128 MiB"};
    int only = 0;
    if (argc > 1) {
        if (argc != 2 || argv[1][0] < '1' || argv[1][0] > '6' || argv[1][1]) {
            printf("Usage: exec fscheck [1-6]\n");
            return 1;
        }
        only = argv[1][0] - '0';
    }
    for (int i = 0; i < LEN; ++i) {
        out[i] = 'A' + (i * 7 + i / 251) % 26;
        in[i] = 0;
    }
    printf("[fscheck] BEFORE\n");
    CHECK(OK(sys_statfs()));
    if (!OK(sys_mkdir("p6check"))) {
        printf("[fscheck] STOP: cannot create p6check; use a fresh directory\n");
        return 1;
    }
    CHECK(OK(sys_cd("p6check")));
    for (int i = 0; i < 6; ++i) {
        if (only && only != i + 1)
            continue;
        test_id = i + 1;
        if (cases[i]())
            return 1;
        printf("%d OK: %s\n", test_id, names[i]);
    }
    test_id = 0;
    CHECK(OK(sys_cd("..")) && OK(sys_rmdir("p6check")));
    printf("[fscheck] AFTER\n");
    CHECK(OK(sys_statfs()));
    printf("[fscheck] %d/%d I/O PASS; compare used blocks and inodes above\n",
           only ? 1 : 6, only ? 1 : 6);
    return 0;
}
