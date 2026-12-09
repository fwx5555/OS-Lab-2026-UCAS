// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2017 SiFive
 * Copyright (C) 2018 Christoph Hellwig
 */

/*
 * This driver implements a version of the RISC-V PLIC with the actual layout
 * specified in chapter 8 of the SiFive U5 Coreplex Series Manual:
 *
 *     https://static.dev.sifive.com/U54-MC-RVCoreIP.pdf
 *
 * The largest number supported by devices marked as 'sifive,plic-1.0.0', is
 * 1024, of which device 0 is defined as non-existent by the RISC-V Privileged
 * Spec.
 */

#include <type.h>
#include <io.h>
#include <csr.h>
#include <os/irq.h>
#include <printk.h>

#include <plic.h>

static void *plic_regs;
/* p5 begin: 记录实际使能的网卡中断源，供 S 态处理函数匹配 */
// 保留一份控制器状态。
// 驱动内部状态只保留一份，对其他文件仅暴露分发所需的网卡编号。
static struct plic_handler plic_handlers;
uint32_t plic_e1000_irq;
/* p5 end */

static void plic_toggle(struct plic_handler *handler, int hwirq, int enable)
{
	uint32_t *reg = handler->enable_base + (hwirq / 32) * sizeof(uint32_t);
	/* p5 begin: 中断 ID 为 31 时按无符号位掩码移位 */
	// 无符号位掩码。
	// PLIC 每个使能寄存器覆盖 32 个 IRQ，掩码选择相应寄存器内的那一位。
	uint32_t hwirq_mask = 1u << (hwirq % 32);
	/* p5 end */

	if (enable)
		writel(readl(reg) | hwirq_mask, reg);
	else
		writel(readl(reg) & ~hwirq_mask, reg);
}

static void plic_irq_unmask(int hwirq)
{
	int enable = 1;
	writel(enable, plic_regs + PRIORITY_BASE + hwirq * PRIORITY_PER_ID);
    struct plic_handler *handler = &plic_handlers;

    if (handler->present) plic_toggle(handler, hwirq, enable);
}

/*
 * Handling an interrupt is a two-step process: first you claim the interrupt
 * by reading the claim register, then you complete the interrupt by writing
 * that source ID back to the same claim register.  This automatically enables
 * and disables the interrupt, so there's nothing else to do.
 */
uint32_t plic_claim(void)
{
	struct plic_handler *handler = &plic_handlers;
	void *claim = handler->hart_base + CONTEXT_CLAIM;

	return readl(claim);
}

void plic_complete(int hwirq)
{
	struct plic_handler *handler = &plic_handlers;

	writel(hwirq, handler->hart_base + CONTEXT_CLAIM);
}

int plic_init(uint64_t plic_regs_addr, uint32_t nr_irqs)
{
    plic_regs = (void *)plic_regs_addr;

    struct plic_handler *handler;
    int hwirq;
    uint32_t threshold = 0;

    handler = &plic_handlers;
    if (handler->present) {
        printk("handler already present.\n");
        threshold = 0xffffffff;
        goto done;
    }

    handler->present     = true;
    handler->hart_base   = plic_regs + CONTEXT_BASE;
    handler->enable_base = plic_regs + ENABLE_BASE;

done:
    /* priority must be > threshold to trigger an interrupt */
    writel(threshold, handler->hart_base + CONTEXT_THRESHOLD);
    for (hwirq = 1; hwirq <= nr_irqs; hwirq++) plic_toggle(handler, hwirq, 0);

    /* p5 begin: 沿用框架的设备树判定，初始化与分发使用同一中断号 */
    // 选择并使能网卡 IRQ。
    // 启动时按框架的平台条件选择 IRQ。
    // 真实板卡这一分支用 PYNQ 的网卡中断号。
    plic_e1000_irq = nr_irqs >= PLIC_E1000_QEMU_IRQ ?
                     PLIC_E1000_QEMU_IRQ : PLIC_E1000_PYNQ_IRQ;
    plic_irq_unmask(plic_e1000_irq);
    /* p5 end */

    return 0;
}
