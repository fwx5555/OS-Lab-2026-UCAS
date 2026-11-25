#include <os/mm.h>

/* p4 begin: 可回收的 4 KiB 页框分配器（任务书 4.3） */
// 这里使用 BIOS 读写交换区，页表和测试镜像参数由下面的头文件提供。
#include <os/kernel.h>
#include <os/sched.h>
#include <os/string.h>
#include <os/task.h>

// 可分配内存从 FREEMEM_KERNEL 起，到这个内核虚拟地址之前。
#define P4_FREEMEM_END 0xffffffc060000000ul
// 用可用区长度除以一页大小，算出能管理的页框数。
#define P4_FRAME_COUNT ((P4_FREEMEM_END - FREEMEM_KERNEL) / PAGE_SIZE)

// NOTE: A/C-core
// 每个页框对应一个字节，0 空闲，1 已分配。
static unsigned char frame_used[P4_FRAME_COUNT];
// 记录最早可能空闲的下标，下次从这里扫描。
static unsigned frame_hint;

ptr_t allocPage(int numPage)
{
    // 页数必须为正，且不能超过分配器管理的总页数。
    if (numPage <= 0 || (unsigned)numPage > P4_FRAME_COUNT)
        return 0;
    // run 统计扫描到的这一段连续空闲页。
    unsigned run = 0;
    for (unsigned index = frame_hint; index < P4_FRAME_COUNT; ++index) {
        // 遇到占用页就把连续长度清零，遇到空闲页就加一。
        run = frame_used[index] ? 0 : run + 1;
        // 这一段还没凑够请求的页数，继续找。
        if (run != (unsigned)numPage)
            continue;
        // 当前下标是这一段的末尾，反推第一张页框的下标。
        unsigned first = index + 1 - run;
        // 把整段连续页一起占上。
        for (unsigned page = first; page <= index; ++page)
            frame_used[page] = 1;
        // 跳过前面已占用的页，让下次扫描从第一个空闲处开始。
        while (frame_hint < P4_FRAME_COUNT && frame_used[frame_hint])
            ++frame_hint;
        // 每个下标对应一页，换算成内核能直接访问的地址。
        return FREEMEM_KERNEL + (uintptr_t)first * PAGE_SIZE;
    }
    // 扫完仍凑不齐这么多连续页，分配失败。
    return 0;
}
/* p4 end */
// NOTE: Only need for S-core to alloc 2MB large page
#ifdef S_CORE
static ptr_t largePageMemCurr = LARGE_PAGE_FREEMEM;
ptr_t allocLargePage(int numPage)
{
    // align LARGE_PAGE_SIZE
    ptr_t ret = ROUND(largePageMemCurr, LARGE_PAGE_SIZE);
    largePageMemCurr = ret + numPage * LARGE_PAGE_SIZE;
    return ret;    
}
#endif

void freePage(ptr_t baseAddr)
{
    // TODO [P4-task1] (design you 'freePage' here if you need):
    /* p4 begin: 释放一个受分配器管理的页框 */
    // 只接受分配器管理范围内、按 4 KiB 对齐的页首地址。
    if (baseAddr < FREEMEM_KERNEL || baseAddr >= P4_FREEMEM_END ||
        baseAddr % PAGE_SIZE)
        return;
    // 用地址距可用区起点的页数反查占用表。
    unsigned index = (baseAddr - FREEMEM_KERNEL) / PAGE_SIZE;
    // 已空闲的页不用再释放一次。
    if (!frame_used[index])
        return;
    // 归还页框，必要时把扫描起点退回这一页。
    frame_used[index] = 0;
    if (index < frame_hint)
        frame_hint = index;
    /* p4 end */
}

void *kmalloc(size_t size)
{
    // TODO [P4-task1] (design you 'kmalloc' here if you need):
}


/* this is used for mapping kernel virtual address into user page table */
void share_pgtable(uintptr_t dest_pgdir, uintptr_t src_pgdir)
{
    // TODO [P4-task1] share_pgtable:
    /* p4 begin: 新根表只继承高半区内核分支 */
    // 两个根表地址都是内核能直接解引用的地址。
    PTE *dest = (PTE *)dest_pgdir;
    const PTE *src = (const PTE *)src_pgdir;
    // 复制高半区根表项，让用户根表继续指向同一套内核映射。
    for (unsigned index = NUM_PTE_ENTRY / 2; index < NUM_PTE_ENTRY; ++index)
        dest[index] = src[index];
    /* p4 end */
}

/* allocate physical page for `va`, mapping it into `pgdir`,
   return the kernel virtual address for the page
   */
uintptr_t alloc_page_helper(uintptr_t va, uintptr_t pgdir)
{
    // TODO [P4-task1] alloc_page_helper:
    /* p4 begin: 用户栈采用可读写、不可执行的 4 KiB 页 */
    // 返回栈页的内核地址，后面用它把参数写进栈。
    return p4_map_user_page(va, pgdir, _PAGE_READ | _PAGE_WRITE);
    /* p4 end */
}

/* p4 begin: Sv39 用户页表、按需页与 FIFO 交换（Task 1–3） */
// 这个掩码保留 PTE 的属性位，供换出时保存原权限。
#define P4_PTE_ATTR_MASK ((1ul << _PAGE_PFN_SHIFT) - 1)
// 把读、写、取指权限合在一起，用来识别叶项和恢复权限。
#define P4_PTE_RWX (_PAGE_READ | _PAGE_WRITE | _PAGE_EXEC)
// 新用户叶项统一设置有效、用户可访问和 A/D 位。
#define P4_USER_FLAGS (_PAGE_PRESENT | _PAGE_USER | _PAGE_ACCESSED | _PAGE_DIRTY)

// 一条驻留记录关联一个按需页、它的内存地址和进入时间。
typedef struct {
    // 保存末级 PTE 的位置，换出时要回写它。
    PTE *leaf;
    // va 用于刷新旧映射，kva 用于内核访问页框内容。
    uintptr_t va;
    uintptr_t kva;
    // 到达号越小，页面越早进内存。
    uint64_t arrival;
} p4_resident_page_t;

// resident 是按需页的驻留表，容量由驻留上限决定。
static p4_resident_page_t resident[P4_DEMAND_RESIDENT_LIMIT];
// 交换槽表记录磁盘上的各个槽是否已占用。
static unsigned char swap_used[P4_SWAP_PAGES];
// 每装好一个驻留页，递增一次计数器。
static uint64_t fifo_clock;

static unsigned vpn_index(uintptr_t va, unsigned shift)
{
    // 右移到当前层的 VPN，再取最低 9 位作为表内下标。
    return (va >> shift) & (NUM_PTE_ENTRY - 1);
}

static PTE *walk_user_page(uintptr_t pgdir, uintptr_t va, int create)
{
    // 根表为空、零页或超出用户低半区的地址都拒绝查找。
    if (!pgdir || va < PAGE_SIZE || va >= P4_USER_TOP)
        return 0;

    // 从根表开始，循环依次用 VPN[2]、VPN[1] 走两层目录。
    PTE *table = (PTE *)pgdir;
    for (unsigned shift = 30; shift > NORMAL_PAGE_SHIFT; shift -= PPN_BITS) {
        // 先找到当前层的表项，V 位决定能否沿它往下走。
        PTE *entry = &table[vpn_index(va, shift)];
        if (!(*entry & _PAGE_PRESENT)) {
            // 纯查找时遇到空目录项就结束，只有创建模式才补表。
            if (!create)
                return 0;
            // 缺的下级表占用独立的一页，分配失败就退出。
            uintptr_t child = allocPage(1);
            if (!child)
                return 0;
            // 先把新表清零，再把它的物理页号装进父项。
            clear_pgdir(child);
            set_pfn(entry, kva2pa(child) >> NORMAL_PAGE_SHIFT);
            // 目录项只置 V 位，硬件据此继续查下一级。
            set_attribute(entry, _PAGE_PRESENT);
        // 目录位置如果已经是大页叶项，就不能继续按 4 KiB 路径走。
        } else if (*entry & P4_PTE_RWX) {
            return 0;
        }
        // 从 PTE 取出下级表的物理地址，转成内核指针继续索引。
        table = (PTE *)pa2kva(get_pa(*entry));
    }
    // 进入末级表后，再用 VPN[0] 取到 PTE 的地址。
    return &table[vpn_index(va, NORMAL_PAGE_SHIFT)];
}

static void install_user_leaf(PTE *entry, uintptr_t frame, unsigned flags)
{
    // 清掉旧 PTE，避免把原来的地址或换出状态带进新映射。
    *entry = 0;
    // 写入页框物理页号，再附上应用权限和用户页通用属性。
    set_pfn(entry, kva2pa(frame) >> NORMAL_PAGE_SHIFT);
    set_attribute(entry, flags | P4_USER_FLAGS);
}

uintptr_t p4_create_pgdir(void)
{
    // 给新进程分配独立根表。
    uintptr_t pgdir = allocPage(1);
    if (pgdir) {
        // 空根表的低半区留给本进程，高半区接到共享内核映射。
        clear_pgdir(pgdir);
        share_pgtable(pgdir, pa2kva(PGDIR_PA));
    }
    return pgdir;
}

uintptr_t p4_map_user_page(uintptr_t va, uintptr_t pgdir, unsigned flags)
{
    // 先准备好三级表路径，只有末级槽为空时才允许装新页。
    PTE *entry = walk_user_page(pgdir, va, 1);
    if (!entry || *entry)
        return 0;
    // 为这条映射单独申请实际存数据的物理页。
    uintptr_t frame = allocPage(1);
    if (!frame)
        return 0;
    // 清去原页内容，程序段未从镜像填充的部分也保持为 0。
    memset((void *)frame, 0, PAGE_SIZE);
    install_user_leaf(entry, frame, flags);
    // 刷新这个 VA 的缓存翻译，并返回内核可用的页框地址。
    local_flush_tlb_page(va);
    return frame;
}

static void release_user_leaf(PTE *entry)
{
    // 页还在内存里时，要同时解除驻留记录和归还物理页。
    if (*entry & _PAGE_PRESENT) {
        for (unsigned index = 0; index < P4_DEMAND_RESIDENT_LIMIT; ++index) {
            // 用叶项地址找到与这条映射对应的驻留槽。
            if (resident[index].leaf == entry) {
                resident[index].leaf = 0;
                break;
            }
        }
        // 从 PTE 取物理地址，转成分配器认得的 KVA 再释放。
        freePage(pa2kva(get_pa(*entry)));
    // 已换出的叶项把槽号藏在页号里，归还对应的交换槽。
    } else if (*entry & _PAGE_SOFT) {
        swap_used[get_pfn(*entry)] = 0;
    }
    // 把叶项清零，表示这个虚拟页已经没有记录。
    *entry = 0;
}

void p4_unmap_user_page(uintptr_t pgdir, uintptr_t va)
{
    // 解除单页映射只查已有页表，页存在才释放并刷新 TLB。
    PTE *entry = walk_user_page(pgdir, va, 0);
    if (entry && *entry) {
        release_user_leaf(entry);
        local_flush_tlb_page(va);
    }
}

void p4_destroy_pgdir(uintptr_t pgdir)
{
    // 销毁根表时只遍历低半区，避免释放共享内核页表。
    PTE *root = (PTE *)pgdir;
    for (unsigned upper = 0; upper < NUM_PTE_ENTRY / 2; ++upper) {
        // 跳过未建立的根表分支。
        if (!(root[upper] & _PAGE_PRESENT))
            continue;
        // 通过有效根表项进入中间表。
        PTE *middle = (PTE *)pa2kva(get_pa(root[upper]));
        for (unsigned lower = 0; lower < NUM_PTE_ENTRY; ++lower) {
            // 中间表的缺失分支也无需回收。
            if (!(middle[lower] & _PAGE_PRESENT))
                continue;
            // 到末级后先释放每个非空叶项关联的页框或交换槽。
            PTE *last = (PTE *)pa2kva(get_pa(middle[lower]));
            for (unsigned leaf = 0; leaf < NUM_PTE_ENTRY; ++leaf)
                if (last[leaf])
                    release_user_leaf(&last[leaf]);
            // 末级表的叶子清完，再依次释放末级表、中间表和根表。
            freePage((uintptr_t)last);
        }
        freePage((uintptr_t)middle);
    }
    freePage(pgdir);
}

int p4_user_access(uintptr_t pgdir, uintptr_t va, unsigned permission)
{
    // 用只查找模式读叶项，检查 V、U 和请求权限是否齐全。
    PTE *entry = walk_user_page(pgdir, va, 0);
    unsigned needed = _PAGE_PRESENT | _PAGE_USER | permission;
    return entry && (*entry & needed) == needed;
}

static unsigned swap_lba(unsigned slot)
{
    // 交换槽从交换区起点算，每槽占一页对应的扇区数。
    return p4_swap_sector + slot * P4_SECTORS_PER_PAGE;
}

static p4_resident_page_t *get_fault_frame(void)
{
    // 扫描时同时记录一个空槽和最早进入内存的候选页。
    p4_resident_page_t *available = 0;
    p4_resident_page_t *victim = 0;
    for (unsigned index = 0; index < P4_DEMAND_RESIDENT_LIMIT; ++index) {
        p4_resident_page_t *page = &resident[index];
        // 没有叶项绑定就是空槽，否则按到达号挑最早的页。
        if (!page->leaf)
            available = page;
        else if (!victim || page->arrival < victim->arrival)
            victim = page;
    }
    // 有驻留槽时优先申请新物理页，成功便直接返回该槽。
    if (available) {
        uintptr_t frame = allocPage(1);
        if (frame) {
            available->kva = frame;
            return available;
        }
    }
    // 没有可换出的页或镜像没登记交换区，就无法继续换出。
    if (!victim || !p4_swap_sector)
        return 0;

    // 从槽表找第一个空的交换槽，槽全部占满就失败。
    unsigned slot = 0;
    while (slot < P4_SWAP_PAGES && swap_used[slot])
        ++slot;
    if (slot == P4_SWAP_PAGES)
        return 0;

    // 写盘前先撤销旧映射并刷新 TLB，把旧 PTE 留作失败恢复。
    PTE old = *victim->leaf;
    *victim->leaf = 0;
    local_flush_tlb_page(victim->va);
    // BIOS 收物理地址，一次把整页写入这个槽的位置。
    if (bios_sd_write(kva2pa(victim->kva), P4_SECTORS_PER_PAGE, swap_lba(slot)) < 0) {
        // 写入失败时恢复原 PTE，再刷新旧页的缓存翻译。
        *victim->leaf = old;
        local_flush_tlb_page(victim->va);
        return 0;
    }
    // 写入成功才占用槽号，原 PTE 的页号字段改记这个槽。
    swap_used[slot] = 1;
    // 保留原权限、清 V 并置软件标记，访问旧地址时会再缺页。
    *victim->leaf = ((PTE)slot << _PAGE_PFN_SHIFT) |
                    (old & P4_PTE_ATTR_MASK & ~_PAGE_PRESENT) | _PAGE_SOFT;
    // 解除旧叶项和驻留槽的关联，把槽和页框留给当前缺页。
    victim->leaf = 0;
    return victim;
}

int p4_resolve_page_fault(uintptr_t pgdir, uintptr_t va, unsigned permission)
{
    // 先排除无根表、零页和越过用户地址空间的访问。
    if (!pgdir || va < PAGE_SIZE || va >= P4_USER_TOP)
        return -1;

    // 先查已有叶项，页表路径不存在时把旧项按 0 处理。
    PTE *entry = walk_user_page(pgdir, va, 0);
    PTE old = entry ? *entry : 0;
    if (old & _PAGE_PRESENT) {
        // 有效页的故障先检查 U 和操作权限，再判断缺了哪个 A/D 位。
        unsigned needed = _PAGE_USER | permission;
        // 访问都要求 A 位，只有写入还要求 D 位。
        unsigned ad = _PAGE_ACCESSED | (permission == _PAGE_WRITE ? _PAGE_DIRTY : 0);
        // 权限不全，或所需 A/D 位已经齐全，当前故障无法靠补位恢复。
        if ((old & needed) != needed || (old & ad) == ad)
            return -1;
        // 补齐 A/D 后清掉旧 TLB 项，让原指令重试。
        *entry = old | ad;
        local_flush_tlb_page(va);
        return 0;
    }

    // 软件位区分换出页和首次访问，建表和刷新统一使用页首地址。
    int swapped = (old & _PAGE_SOFT) != 0;
    uintptr_t page_va = ROUNDDOWN(va, PAGE_SIZE);
    // 为主线程和各工作线程的栈、保护间隔划出保留区。
    uintptr_t stack_low = USER_STACK_ADDR - (2 * NUM_MAX_TASK + 2) * PAGE_SIZE;
    // 换出页仍按原叶项的权限检查。
    if (swapped) {
        if ((old & (_PAGE_USER | permission)) != (_PAGE_USER | permission))
            return -1;
    // 首次访问只给普通数据区分配页，取指和栈保护间隔报错。
    } else if (permission == _PAGE_EXEC ||
               (page_va >= stack_low && page_va < USER_STACK_ADDR)) {
        return -1;
    }

    // 页表路径缺失才创建，仍找不到叶项就结束缺页处理。
    if (!entry)
        entry = walk_user_page(pgdir, page_va, 1);
    if (!entry)
        return -1;
    // 向驻留表申请一个页框，必要时由 FIFO 腾出。
    p4_resident_page_t *page = get_fault_frame();
    if (!page)
        return -1;
    // 新匿名页默认可读写，换入时会覆盖为原权限。
    unsigned flags = _PAGE_READ | _PAGE_WRITE;
    if (swapped) {
        // 换出项的页号字段就是槽号，读满一页才能恢复。
        unsigned slot = get_pfn(old);
        if (bios_sd_read(kva2pa(page->kva), P4_SECTORS_PER_PAGE, swap_lba(slot)) < 0) {
            // 换入失败只归还刚拿到的页框，旧槽留给后续处理。
            freePage(page->kva);
            return -1;
        }
        // 换入成功后归还交换槽，并取回原来的读写执行权限。
        swap_used[slot] = 0;
        flags = old & P4_PTE_RWX;
    } else {
        // 第一次分配的页从全零开始。
        memset((void *)page->kva, 0, PAGE_SIZE);
    }
    // 先装好有效叶项，再把页地址、到达号和叶项记进驻留表。
    install_user_leaf(entry, page->kva, flags);
    page->va = page_va;
    page->arrival = ++fifo_clock;
    page->leaf = entry;
    // 刷新此页的 TLB，让返回用户态后的原指令看到新映射。
    local_flush_tlb_page(page_va);
    return 0;
}

static int copy_user(uintptr_t pgdir, uintptr_t user, uintptr_t kernel,
                     size_t length, int to_user)
{
    // 用上限减起点检查长度，避免整个缓冲区越界。
    if (user < PAGE_SIZE || user >= P4_USER_TOP || length > P4_USER_TOP - user)
        return -1;
    // 往用户区复制要写权限，从用户区读数据要读权限。
    unsigned permission = to_user ? _PAGE_WRITE : _PAGE_READ;
    // 每一轮只操作当前虚拟页，跨页就重新查映射。
    while (length) {
        PTE *entry = walk_user_page(pgdir, user, 0);
        // 遇到已经换出的页先尝试换入，失败则停止复制。
        if (entry && !(*entry & _PAGE_PRESENT) && (*entry & _PAGE_SOFT) &&
            p4_resolve_page_fault(pgdir, user, permission))
            return -1;
        // 缺失叶项或缺少 V、U、所需操作权限都返回失败。
        if (!entry || (*entry & (_PAGE_PRESENT | _PAGE_USER | permission)) !=
                       (_PAGE_PRESENT | _PAGE_USER | permission))
            return -1;
        // 剩余段不能跨过本页右边界，也不能超过总待复制长度。
        unsigned offset = user % PAGE_SIZE;
        unsigned count = PAGE_SIZE - offset;
        if (count > length)
            count = length;
        // 物理页基址转成 KVA，再加页内偏移得到实际拷贝地址。
        uintptr_t frame = pa2kva(get_pa(*entry)) + offset;
        // 按方向选择内核缓冲和用户页框谁是源、谁是目标。
        if (to_user)
            memcpy((uint8_t *)frame, (const uint8_t *)kernel, count);
        else
            memcpy((uint8_t *)kernel, (const uint8_t *)frame, count);
        // 两个地址推进本轮复制量，并扣掉已经完成的长度。
        kernel += count;
        user += count;
        length -= count;
    }
    return 0;
}

int p4_copy_from_user(void *dst, uintptr_t pgdir, uintptr_t src, size_t length)
{
    // 方向为 0，从用户虚拟地址读到内核目标缓冲。
    return copy_user(pgdir, src, (uintptr_t)dst, length, 0);
}

int p4_copy_to_user(uintptr_t pgdir, uintptr_t dst, const void *src, size_t length)
{
    // 方向为 1，从内核源缓冲写到用户虚拟地址。
    return copy_user(pgdir, dst, (uintptr_t)src, length, 1);
}

int p4_read_user_string(char *dst, size_t capacity, uintptr_t pgdir, uintptr_t src)
{
    // 逐字节处理字符串，最多检查调用者给的容量。
    for (size_t pos = 0; pos < capacity; ++pos) {
        // 每个字节都通过用户页表读取，跨页和非法地址也能处理。
        if (p4_copy_from_user(dst + pos, pgdir, src + pos, 1))
            return -1;
        // 读到结尾的空字符即完成，返回包含结尾在内的长度。
        if (!dst[pos])
            return pos + 1;
    }
    // 容量内没读到空字符，按无效字符串处理。
    return -1;
}
/* p4 end */

uintptr_t shm_page_get(int key)
{
    // TODO [P4-task4] shm_page_get:
}

void shm_page_dt(uintptr_t addr)
{
    // TODO [P4-task4] shm_page_dt:
}