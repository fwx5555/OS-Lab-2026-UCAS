#include <assert.h>
#include <elf.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
/* p4 begin: 镜像元数据与内核共用布局 */
// 使用固定宽度整数，并与 Boot Block 共用镜像布局定义。
#include <stdint.h>
#include "../include/os/image_layout.h"
/* p4 end */

#define IMAGE_FILE "./image"
#define ARGS "[--extended] [--vm] <bootblock> <executable-file> ..."

#define SECTOR_SIZE 512
#define BOOT_LOADER_SIG_OFFSET 0x1fe
#define OS_SIZE_LOC (BOOT_LOADER_SIG_OFFSET - 2)
#define BOOT_LOADER_SIG_1 0x55
#define BOOT_LOADER_SIG_2 0xaa

#define NBYTES2SEC(nbytes) (((nbytes) / SECTOR_SIZE) + ((nbytes) % SECTOR_SIZE != 0))

/* TODO: [p1-task4] design your own task_info_t */
typedef struct {
    char name[32];       
    uint32_t offset;    
    uint32_t size;
    uint64_t entry;
    /* p4 begin: 保存 ELF p_memsz 和 p_flags */
    // memsz 决定用户映射长度，flags 决定映射权限。
    uint32_t memsz;
    uint32_t flags;
    /* p4 end */
} task_info_t;

/* p4 begin: 核对 Boot Block 使用的记录步长 */
// 编译时核对结构体大小，防止读写双方用不同的目录步长。
_Static_assert(sizeof(task_info_t) == P4_TASK_RECORD_BYTES, "image task record layout");
/* p4 end */

#define TASK_MAXNUM 16
static task_info_t taskinfo[TASK_MAXNUM];

/* structure to store command line options */
static struct {
    int vm;
    int extended;
} options;

/* prototypes of local functions */
static void create_image(int nfiles, char *files[]);
static void error(char *fmt, ...);
static void read_ehdr(Elf64_Ehdr *ehdr, FILE *fp);
static void read_phdr(Elf64_Phdr *phdr, FILE *fp, int ph, Elf64_Ehdr ehdr);
static uint64_t get_entrypoint(Elf64_Ehdr ehdr);
static uint32_t get_filesz(Elf64_Phdr phdr);
static uint32_t get_memsz(Elf64_Phdr phdr);
static void write_segment(Elf64_Phdr phdr, FILE *fp, FILE *img, int *phyaddr);
static void write_padding(FILE *img, int *phyaddr, int new_phyaddr);
static void write_img_info(int nbytes_kernel, task_info_t *taskinfo,
                           short tasknum, FILE *img);

int main(int argc, char **argv)
{
    char *progname = argv[0];

    /* process command line options */
    options.vm = 0;
    options.extended = 0;
    while ((argc > 1) && (argv[1][0] == '-') && (argv[1][1] == '-')) {
        char *option = &argv[1][2];

        if (strcmp(option, "vm") == 0) {
            options.vm = 1;
        } else if (strcmp(option, "extended") == 0) {
            options.extended = 1;
        } else {
            error("%s: invalid option\nusage: %s %s\n", progname,
                  progname, ARGS);
        }
        argc--;
        argv++;
    }
    if (options.vm == 1) {
        error("%s: option --vm not implemented\n", progname);
    }
    if (argc < 3) {
        /* at least 3 args (createimage bootblock main) */
        error("usage: %s %s\n", progname, ARGS);
    }
    create_image(argc - 1, argv + 1);
    return 0;
}

/* TODO: [p1-task4] assign your task_info_t somewhere in 'create_image' */
static void create_image(int nfiles, char *files[])
{
    int tasknum = nfiles - 2;
    /* p4 begin: 应用数量必须能装入任务信息表 */
    // 镜像里的程序数必须装得进预分配的任务目录。
    if (tasknum > TASK_MAXNUM)
        error("too many user programs");
    /* p4 end */
    int nbytes_kernel = 0;
    int phyaddr = 0;//当前镜像已写入的字节数。在写当前 ELF 前记录它，就得到当前文件的起点。
    FILE *fp = NULL, *img = NULL;
    Elf64_Ehdr ehdr;
    Elf64_Phdr phdr;

    /* open the image file */
    /* p6 begin: 重建引导区时保留镜像后半段的文件系统。 */
    img = fopen(IMAGE_FILE, "r+b");
    if (!img && errno == ENOENT) img = fopen(IMAGE_FILE, "w+b");
    /* p6 end */
    assert(img != NULL);

    /* for each input file */
    for (int fidx = 0; fidx < nfiles; ++fidx) {

        int taskidx = fidx - 2;
        int file_start = phyaddr;  // 当前 ELF 在 image 中的起点

        /* open input file */
        fp = fopen(*files, "r");
        assert(fp != NULL);

        /* read ELF header */
        read_ehdr(&ehdr, fp);
        printf("0x%04lx: %s\n", ehdr.e_entry, *files);

       


        if (taskidx >= 0) {
            strncpy(taskinfo[taskidx].name, *files,
                    sizeof(taskinfo[taskidx].name) - 1);//最多复制 31B，避免写出 name[32]
            taskinfo[taskidx].name[sizeof(taskinfo[taskidx].name) - 1] = '\0';//保证即使名字过长，也以零结束
            taskinfo[taskidx].offset = file_start;//保存该应用在 image 中的起点。
            taskinfo[taskidx].entry = get_entrypoint(ehdr);//保存 ELF 规定的入口
        }



        /* for each program header */
        for (int ph = 0; ph < ehdr.e_phnum; ph++) {

            /* read program header */
            read_phdr(&phdr, fp, ph, ehdr);

            if (phdr.p_type != PT_LOAD) continue;

            /* p4 begin: 按任务书支持课程链接脚本生成的单 LOAD 用户程序 */
            // taskidx 有效时才为用户程序填写目录的段信息。
            if (taskidx >= 0) {
                // 只接受一个从入口开始的加载段，并校验文件长度能装进内存段。
                if (taskinfo[taskidx].memsz || !phdr.p_memsz ||
                    phdr.p_memsz > UINT32_MAX || phdr.p_filesz > phdr.p_memsz ||
                    phdr.p_vaddr != taskinfo[taskidx].entry)
                    error("%s: expected one PT_LOAD starting at the entry address", *files);
                // 从 ELF 段头保存驻内存长度和权限，运行时由 loader 使用。
                taskinfo[taskidx].memsz = get_memsz(phdr);
                taskinfo[taskidx].flags = phdr.p_flags;
            }
            /* p4 end */

            /* write segment to the image */
            write_segment(phdr, fp, img, &phyaddr);

            /* update nbytes_kernel */
            if (strcmp(*files, "main") == 0) {
                nbytes_kernel += get_filesz(phdr);
            }
        }



        if (taskidx >= 0) {
            /* p4 begin: 检查用户程序确有加载段 */
            // 处理完所有段仍无驻内存长度，说明程序没有可加载段。
            if (!taskinfo[taskidx].memsz)
                error("%s: missing loadable user segment", *files);
            /* p4 end */
            taskinfo[taskidx].size = phyaddr - file_start;
        }//phyaddr 已推进到当前应用末尾，因此“末尾减开头”得到应用实际写入的字节数。



        /* write padding bytes */
        /**
         * TODO:
         * 1. [p1-task3] do padding so that the kernel and every app program
         *  occupies the same number of sectors
         * 2. [p1-task4] only padding bootblock is allowed!
         */
        // Task 4：仅补齐 bootblock；kernel 和应用按实际字节数紧接写入
        if (strcmp(*files, "bootblock") == 0) {
            write_padding(img, &phyaddr, SECTOR_SIZE);
        }

        fclose(fp);
        files++;
    }
    write_img_info(nbytes_kernel, taskinfo, tasknum, img);

    fclose(img);
}

static void read_ehdr(Elf64_Ehdr * ehdr, FILE * fp)
{
    int ret;

    ret = fread(ehdr, sizeof(*ehdr), 1, fp);
    assert(ret == 1);
    assert(ehdr->e_ident[EI_MAG1] == 'E');
    assert(ehdr->e_ident[EI_MAG2] == 'L');
    assert(ehdr->e_ident[EI_MAG3] == 'F');
}

static void read_phdr(Elf64_Phdr * phdr, FILE * fp, int ph,
                      Elf64_Ehdr ehdr)
{
    int ret;

    fseek(fp, ehdr.e_phoff + ph * ehdr.e_phentsize, SEEK_SET);
    ret = fread(phdr, sizeof(*phdr), 1, fp);
    assert(ret == 1);
    if (options.extended == 1) {
        printf("\tsegment %d\n", ph);
        printf("\t\toffset 0x%04lx", phdr->p_offset);
        printf("\t\tvaddr 0x%04lx\n", phdr->p_vaddr);
        printf("\t\tfilesz 0x%04lx", phdr->p_filesz);
        printf("\t\tmemsz 0x%04lx\n", phdr->p_memsz);
    }
}

static uint64_t get_entrypoint(Elf64_Ehdr ehdr)
{
    return ehdr.e_entry;
}

static uint32_t get_filesz(Elf64_Phdr phdr)
{
    return phdr.p_filesz;
}

static uint32_t get_memsz(Elf64_Phdr phdr)
{
    return phdr.p_memsz;
}

static void write_segment(Elf64_Phdr phdr, FILE *fp, FILE *img, int *phyaddr)
{
    if (phdr.p_memsz != 0 && phdr.p_type == PT_LOAD) {
        /* write the segment itself */
        /* NOTE: expansion of .bss should be done by kernel or runtime env! */
        if (options.extended == 1) {
            printf("\t\twriting 0x%04lx bytes\n", phdr.p_filesz);
        }
        fseek(fp, phdr.p_offset, SEEK_SET);
        while (phdr.p_filesz-- > 0) {
            fputc(fgetc(fp), img);
            (*phyaddr)++;
        }
    }
}

static void write_padding(FILE *img, int *phyaddr, int new_phyaddr)
{
    if (options.extended == 1 && *phyaddr < new_phyaddr) {
        printf("\t\twrite 0x%04x bytes for padding\n", new_phyaddr - *phyaddr);
    }

    while (*phyaddr < new_phyaddr) {
        fputc(0, img);
        (*phyaddr)++;
    }
}

static void write_img_info(int nbytes_kernel, task_info_t *taskinfo,
                           short tasknum, FILE * img)
{
    // TODO: [p1-task3] & [p1-task4] write image info to some certain places
    // NOTE: os size, infomation about app-info sector(s) ...
    int app_info_offset = ftell(img);//当前位置就是接下来 App Info 的起始字节偏移
    /* p4 begin: swap 紧跟应用目录并按扇区对齐，避免覆盖程序与元数据 */
    // p6: 首扇区的 16 位字段改存扇区数，超出上限先报错。
    if (NBYTES2SEC(nbytes_kernel) > UINT16_MAX)
        error("kernel too large for bootblock sector count");
    // 把目录尾部向上对齐到扇区边界，得到 swap 起始 LBA。
    unsigned swap_sector = NBYTES2SEC(app_info_offset + 8 +
                                      tasknum * P4_TASK_RECORD_BYTES);
    // 两个 32 位头字段依次提供应用总数和 swap 起点。
    uint32_t header[2] = {(uint32_t)tasknum, swap_sector};
    /* p4 end */
    unsigned short kernel_bytes = (unsigned short)NBYTES2SEC(nbytes_kernel); // p6: 这里的旧变量名实际保存扇区数。

    unsigned short task_count = (unsigned short)tasknum;//另存一份 2B 应用数，供 Boot Block 计算要读多少目录数据
    unsigned char signature[2] = {BOOT_LOADER_SIG_1, BOOT_LOADER_SIG_2};
    //原框架定义的 0x55, 0xaa 启动签名，仍须位于首扇区最后两字节


    /* p4 begin: 应用目录写在所有程序之后，带 8 字节头与定长记录 */
    fwrite(header, sizeof(header), 1, img);
    fwrite(taskinfo, sizeof(task_info_t), tasknum, img);
    /* p4 end */

    // 首扇区最后 10 字节,从0x1fc-6=0x1f6，从那里连续写2,4,2,2B
    fseek(img, OS_SIZE_LOC - 6, SEEK_SET);
    fwrite(&task_count, sizeof(task_count), 1, img);       // 0x1f6
    fwrite(&app_info_offset, sizeof(app_info_offset), 1, img); // 0x1f8
    fwrite(&kernel_bytes, sizeof(kernel_bytes), 1, img);   // 0x1fc
    fwrite(signature, sizeof(signature), 1, img);          // 0x1fe

    /* p4 begin: 在 QEMU 镜像末尾预留 swap 区 */
    // 按交换槽数算镜像应到达的末尾，把交换区一并留出来。
    /* p6 begin: 只扩展短镜像，不能修改已有文件系统的最后一字节。 */
    if (fseek(img, 0, SEEK_END)) error("cannot seek image");
    long old_size = ftell(img);
    if (old_size < 0 || (old_size < (1L << 30) &&
        (fseek(img, (1L << 30) - 1, SEEK_SET) || fputc(0, img) == EOF)))
        error("cannot extend P6 image");
    /* p6 end */
    long image_end = ((long)swap_sector + P4_SWAP_PAGES * P4_SECTORS_PER_PAGE) * SECTOR_SIZE;
    // 在最后一个字节写 0，使虚拟磁盘长度覆盖全部交换槽。
    if (fseek(img, image_end - 1, SEEK_SET) || fputc(0, img) == EOF)
        error("cannot extend image for swap");
    /* p4 end */

    if (options.extended) {
        printf("kernel: %u bytes, app-info: offset 0x%x, tasks: %d\n",
               nbytes_kernel, app_info_offset, tasknum);
    }
}

/* print an error message and exit */
static void error(char *fmt, ...)
{
    va_list args;

    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    if (errno != 0) {
        perror(NULL);
    }
    exit(EXIT_FAILURE);
}