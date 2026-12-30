/* p6 begin: 任务书 P6-10，先在 shell 中 touch 1.txt。 */
#include <stdio.h>
#include <unistd.h>
int main(void)
{
    char buf[13];
    int fd = sys_open("1.txt", O_RDWR);
    /* 只清上方测试区，保留 Shell 命令和分隔线。 */
    for (int row = 1; row < 20; ++row) {
        sys_move_cursor(0, row);
        printf("                                                                               ");
    }
    sys_move_cursor(0, 1);
    if (fd < 0) { printf("touch 1.txt first\n"); return 1; }
    for (int i = 0; i < 10; ++i)
        if (sys_write(fd, "hello world\n", 12) != 12) goto failed;
    if (sys_lseek(fd, 0, SEEK_SET) != 0) goto failed;
    for (int i = 0; i < 10; ++i) {
        if (sys_read(fd, buf, 12) != 12) goto failed;
        buf[12] = 0;
        printf("%s", buf);
    }
    sys_close(fd);
    return 0;
failed:
    sys_close(fd);
    printf("rwfile failed\n");
    return 1;
}
/* p6 end */
