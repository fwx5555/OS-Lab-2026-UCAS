/* p6 begin: 仅在隔离测试镜像上检查进程态文件句柄。 */
#ifdef P6_STORAGE_TEST
#include <os/fs.h>
extern int p6_path_resolve(uint32_t, const char *, uint32_t *);
extern int p6_inode_load(uint32_t, p6_inode_t *);
int p6_service_test(void)
{
    char in[8] = {'a','b','c','d','e','f','g','h'}, out[8];
    uint32_t ino;
    p6_inode_t node;
    int a, b;
    /* 两个槽各自打开同一文件，偏移和权限不能串起来。 */
    if (p6_svc_create(0, "/svc", P6_FS_DIR) < 0) return -501;
    if (p6_svc_cd(0, "/svc") < 0 || p6_svc_cd(1, "/svc") < 0) return -502;
    if (p6_svc_create(0, "file", P6_FS_FILE) < 0) return -503;
    if (p6_path_resolve(P6_FS_ROOT_INO, "/svc/file", &ino) < 0) return -504;
    a = p6_svc_open(0, "file", 3);
    b = p6_svc_open(1, "file", 1);
    if (a < 0 || b < 0) return -505;
    if (p6_svc_write(1, b, in, 8) != -1) return -506;
    if (p6_svc_seek(0, a, 4093, 0) != 4093) return -507;
    if (p6_svc_write(0, a, in, 8) != 8) return -508;
    if (p6_svc_seek(1, b, 4093, 0) != 4093) return -509;
    if (p6_svc_read(1, b, out, 8) != 8) return -510;
    for (int i = 0; i < 8; ++i) if (out[i] != in[i]) return -511;
    /* 跨到 128 MiB 后写一个字节，空洞不应提前占空间。 */
    if (p6_svc_seek(0, a, 134217728L, 0) != 134217728L) return -512;
    if (p6_svc_write(0, a, in, 1) != 1) return -513;
    if (p6_svc_seek(0, a, -1, 0) != -1) return -514;
    if (p6_svc_seek(0, a, 0, 1) != 134217729L) return -515;
    /* 删掉名字后，已经打开的描述符仍应该能读到内容。 */
    if (p6_svc_remove(0, "file", P6_FS_FILE) < 0) return -516;
    if (p6_svc_open(1, "file", 1) >= 0) return -517;
    if (p6_svc_seek(1, b, 4093, 0) != 4093) return -518;
    if (p6_svc_read(1, b, out, 8) != 8) return -519;
    for (int i = 0; i < 8; ++i) if (out[i] != in[i]) return -520;
    if (p6_svc_close(0, a) < 0 || p6_svc_close(1, b) < 0) return -521;
    /* 工作目录被占用时不能删除；离开后就能收尾。 */
    if (p6_svc_remove(0, "/svc", P6_FS_DIR) >= 0) return -522;
    if (p6_svc_cd(0, "/") < 0 || p6_svc_cd(1, "/") < 0) return -523;
    if (p6_svc_remove(0, "/svc", P6_FS_DIR) < 0) return -524;
    p6_svc_cleanup(0);
    p6_svc_cleanup(1);
    (void)node;
    return 0;
}
#endif
/* p6 end */
