#include <os/ioremap.h>
#include <os/mm.h>
#include <pgtable.h>
#include <type.h>

// maybe you can map it to IO_ADDR_START ?
static uintptr_t io_base = IO_ADDR_START;

/* p5 begin: 在内核根表的独立高地址区安装 4 KiB MMIO 映射 */
// 预留窗口和首尾标记。
// 为 MMIO 保留 1 GiB 地址区间。
// 两个软件保留位标记每次映射的首页与末页，撤销时使用。
#define IO_ADDR_END (IO_ADDR_START + (1ul << 30))
// Sv39 保留给软件的两位分别标记映射起点和终点，供 iounmap 使用。
#define IO_MAP_FIRST (1ul << 8)
#define IO_MAP_LAST  (1ul << 9)

// 沿 Sv39 页表找叶项。
// 从内核根表按 VPN[2]、VPN[1] 向下走。
// 创建映射时允许分配缺少的下级表，查询或撤销时只走已存在的表。
static PTE *io_leaf(uintptr_t va, bool create)
{
    PTE *table = (PTE *)pa2kva(PGDIR_PA);
    for (int level = 2; level > 0; --level) {
        unsigned index = (va >> (NORMAL_PAGE_SHIFT + level * PPN_BITS)) &
                         (NUM_PTE_ENTRY - 1);
        PTE *entry = &table[index];
        if (!(*entry & _PAGE_PRESENT)) {
            if (!create)
                return NULL;
            uintptr_t child = allocPage(1);
            if (!child)
                return NULL;
            clear_pgdir(child);
            set_pfn(entry, kva2pa(child) >> NORMAL_PAGE_SHIFT);
            set_attribute(entry, _PAGE_PRESENT);
        }
        if (*entry & (_PAGE_READ | _PAGE_WRITE | _PAGE_EXEC))
            return NULL;
        table = (PTE *)pa2kva(get_pa(*entry));
    }
    return &table[(va >> NORMAL_PAGE_SHIFT) & (NUM_PTE_ENTRY - 1)];
}
/* p5 end */

void *ioremap(unsigned long phys_addr, unsigned long size)
{
    /* p5 begin: 保留设备地址的页内偏移，叶项仅供 S 态读写 */
    // 把物理范围换算成页范围。
    // 寄存器起址可能不对齐，所以页表记录对齐后的物理页，返回给驱动的虚拟指针再加回原页内偏移。
    const unsigned long pa_limit = 1ul << 56;
    if (!size || phys_addr >= pa_limit || size > pa_limit - phys_addr)
        return NULL;
    uintptr_t pa = ROUNDDOWN(phys_addr, NORMAL_PAGE_SIZE);
    unsigned long offset = phys_addr - pa;
    unsigned long span = ROUND(size + offset, NORMAL_PAGE_SIZE);
    if (span > IO_ADDR_END - io_base)
        return NULL;

    // 建立每一页的 MMIO 叶项。
    // 逐页安装仅内核可用的读写映射，并预置 A/D 位。
    // 进程页表不需要为每次寄存器访问创建用户映射。
    uintptr_t va = io_base;
    for (; va < io_base + span; va += NORMAL_PAGE_SIZE, pa += NORMAL_PAGE_SIZE) {
        PTE *entry = io_leaf(va, true);
        if (!entry || *entry)
            break;
        unsigned long flags = _PAGE_PRESENT | _PAGE_READ | _PAGE_WRITE |
                              _PAGE_ACCESSED | _PAGE_DIRTY;
        if (va == io_base)
            flags |= IO_MAP_FIRST;
        if (va + NORMAL_PAGE_SIZE == io_base + span)
            flags |= IO_MAP_LAST;
        set_pfn(entry, pa >> NORMAL_PAGE_SHIFT);
        set_attribute(entry, flags);
    }
    // 失败回滚或提交结果。
    // 只有整段建立成功才前移分配游标。
    // 失败时回撤本次已装的叶项，不把半段映射作为成功结果返回。
    if (va != io_base + span) {
        // 创建失败时撤销本次叶项。内核共用的中间表留给后续映射。
        while (va > io_base) {
            va -= NORMAL_PAGE_SIZE;
            *io_leaf(va, false) = 0;
        }
        local_flush_tlb_all();
        return NULL;
    }
    void *mapped = (void *)(io_base + offset);
    io_base += span;
    local_flush_tlb_all();
    return mapped;
    /* p5 end */
}

void iounmap(void *io_addr)
{
    /* p5 begin: 撤销叶项，设备物理地址和共享的页表保持原状 */
    // 按首尾标记撤销。
    // 撤销入口先找首页，再沿虚拟地址清掉本次映射直到末页。
    // 设备物理区和可共享的中间页表不由这里释放。
    uintptr_t va = ROUNDDOWN((uintptr_t)io_addr, NORMAL_PAGE_SIZE);
    if (va < IO_ADDR_START || va >= io_base)
        return;

    PTE *entry = io_leaf(va, false);
    if (!entry || !(*entry & IO_MAP_FIRST))
        return;
    for (;;) {
        bool last = *entry & IO_MAP_LAST;
        *entry = 0;
        if (last)
            break;
        va += NORMAL_PAGE_SIZE;
        entry = io_leaf(va, false);
    }
    local_flush_tlb_all();
    /* p5 end */
}
