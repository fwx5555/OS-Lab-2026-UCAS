/* p6 begin: 路径解析测试，只在隔离测试镜像中运行。 */
#ifdef P6_STORAGE_TEST
#include <os/fs.h>
#include <os/string.h>
extern uint32_t p6_inode_alloc(uint32_t type);
extern int p6_dir_insert(uint32_t dir, const char *name, uint32_t child);
extern int p6_path_resolve(uint32_t cwd, const char *path, uint32_t *ino);
extern int p6_path_parent(uint32_t cwd, const char *path, uint32_t *dir,
                          char *name, int *trailing);
extern int p6_file_test(void);
int p6_path_test(void)
{
    uint32_t a, b, file, got;
    char name[P6_FS_NAME_MAX + 1];
    int trailing;
    /* 准备两层目录和一个普通文件，测试不碰用户镜像。 */
    a = p6_inode_alloc(P6_FS_DIR);
    b = p6_inode_alloc(P6_FS_DIR);
    file = p6_inode_alloc(P6_FS_FILE);
    if (!a || !b || !file) return -201;
    if (p6_dir_insert(a, ".", a) || p6_dir_insert(a, "..", 1) ||
        p6_dir_insert(b, ".", b) || p6_dir_insert(b, "..", a))
        return -202;
    if (p6_dir_insert(1, "a", a) || p6_dir_insert(a, "b", b) ||
        p6_dir_insert(b, "f", file)) return -203;
    /* 绝对路径、相对路径、点和重复斜杠都走同一套解析。 */
    if (p6_path_resolve(b, "///", &got) || got != 1) return -204;
    if (p6_path_resolve(1, "/a//b/../b/./f", &got) || got != file)
        return -205;
    if (p6_path_resolve(b, "../b/f", &got) || got != file) return -206;
    if (p6_path_resolve(b, "..", &got) || got != a) return -207;
    if (p6_path_resolve(1, "/a/b/", &got) || got != b) return -208;
    if (!p6_path_resolve(1, "/a/b/f/", &got) ||
        !p6_path_resolve(1, "/a/b/f/x", &got)) return -209;
    /* 创建和删除只拿父目录，不提前假设末项存在。 */
    if (p6_path_parent(1, "/a/b/new/", &got, name, &trailing) ||
        got != b || strcmp(name, "new") || !trailing) return -210;
    if (p6_path_parent(b, "/a/../z", &got, name, &trailing) ||
        got != 1 || strcmp(name, "z") || trailing) return -211;
    if (!p6_path_parent(1, "/", &got, name, &trailing) ||
        !p6_path_parent(1, "/a/.", &got, name, &trailing) ||
        !p6_path_resolve(1, "", &got) ||
        !p6_path_resolve(1, "/missing/item", &got)) return -212;
    return p6_file_test();
}
#endif
/* p6 end */
