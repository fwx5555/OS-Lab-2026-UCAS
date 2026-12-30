/* p6 begin: 按路径分量逐层查找，不在这里修改目录。 */
#include <os/fs.h>
extern int p6_inode_load(uint32_t ino, p6_inode_t *out);
extern int p6_dir_lookup(uint32_t dir, const char *name, uint32_t *ino);
#define P6_PATH_MAX 1024U
/* 调用方持有文件系统全局锁；底层目录缓冲区由大家共用。 */
static int p6_walk(uint32_t cwd, const char *path, int parent,
                   uint32_t *out, char *name, int *trailing)
{
    uint32_t len = 0, i = 0, n, j, cur, next;
    int slash_after;
    p6_inode_t node;
    char part[P6_FS_NAME_MAX + 1];
    if (!path || !out || (parent && !name)) return -1;
    /* 先限制总长度，别让没有结尾的路径跑出缓冲区。 */
    while (len < P6_PATH_MAX && path[len]) len++;
    if (!len || len == P6_PATH_MAX) return -1;
    /* 绝对路径从根出发，相对路径从当前目录出发。 */
    cur = path[0] == '/' ? P6_FS_ROOT_INO : cwd;
    if (p6_inode_load(cur, &node) < 0 || node.type != P6_FS_DIR)
        return -1;
    while (i < len && path[i] == '/') i++;
    if (i == len) {
        if (parent) return -1; /* 根目录本身没有可创建的末项 */
        *out = cur; return 0;
    }
    while (i < len) {
        n = 0;
        /* 每次只取一个分量，连续的斜杠等同于一个。 */
        while (i < len && path[i] != '/') {
            if (n == P6_FS_NAME_MAX) return -1;
            part[n++] = path[i++];
        }
        part[n] = 0;
        slash_after = i < len;
        while (i < len && path[i] == '/') i++;
        /* 创建或删除时，停在父目录，末项留给上层处理。 */
        if (parent && i == len) {
            if (part[0] == '.' && (n == 1 || (n == 2 && part[1] == '.')))
                return -1;
            for (j = 0; j <= n; j++) name[j] = part[j];
            if (trailing) *trailing = slash_after;
            *out = cur;
            return 0;
        }
        /* 点和点点也按目录项走；中间层或尾斜杠必须是目录。 */
        if (p6_dir_lookup(cur, part, &next) != 0 ||
            p6_inode_load(next, &node) < 0 ||
            (node.type != P6_FS_DIR && node.type != P6_FS_FILE))
            return -1;
        if ((i < len || slash_after) && node.type != P6_FS_DIR)
            return -1;
        cur = next;
    }
    *out = cur;
    return 0;
}
/* 查找完整路径；如果以斜杠结束，结果必须是目录。 */
int p6_path_resolve(uint32_t cwd, const char *path, uint32_t *ino)
{
    return p6_walk(cwd, path, 0, ino, 0, 0);
}
/* 返回父目录和末项，同时告诉调用者路径末尾是否有斜杠。 */
int p6_path_parent(uint32_t cwd, const char *path, uint32_t *dir,
                   char *name, int *trailing)
{
    return p6_walk(cwd, path, 1, dir, name, trailing);
}
/* p6 end */
