#include <e1000.h>
#include <type.h>
#include <os/string.h>
#include <os/time.h>
#include <assert.h>
#include <pgtable.h>

// E1000 Registers Base Pointer
volatile uint8_t *e1000;  // use virtual memory address

// E1000 Tx & Rx Descriptors
static struct e1000_tx_desc tx_desc_array[TXDESCS] __attribute__((aligned(16)));
static struct e1000_rx_desc rx_desc_array[RXDESCS] __attribute__((aligned(16)));

// E1000 Tx & Rx packet buffer
static char tx_pkt_buffer[TXDESCS][TX_PKT_SIZE];
static char rx_pkt_buffer[RXDESCS][RX_PKT_SIZE];

// Fixed Ethernet MAC Address of E1000
static const uint8_t enetaddr[6] = {0x00, 0x0a, 0x35, 0x00, 0x1e, 0x53};

/* p5 begin: 保留传统描述符布局，接收时剥离链路层的 4 字节 FCS */
// 传统描述符和接收状态。
// 传统描述符的编译期大小必须与网卡的 16 字节步长一致。
// rx_fragment 跨描述符保留状态，用于丢弃无法作为单缓冲帧交付的片段。
_Static_assert(sizeof(struct e1000_tx_desc) == 16, "E1000 TX descriptor size");
_Static_assert(sizeof(struct e1000_rx_desc) == 16, "E1000 RX descriptor size");
#define E1000_RCTL_SECRC (1u << 26)
static bool rx_fragment;
/* p5 end */

/**
 * e1000_reset - Reset Tx and Rx Units; mask and clear all interrupts.
 **/
static void e1000_reset(void)
{
	/* Turn off the ethernet interface */
    e1000_write_reg(e1000, E1000_RCTL, 0);
    e1000_write_reg(e1000, E1000_TCTL, 0);

	/* Clear the transmit ring */
    e1000_write_reg(e1000, E1000_TDH, 0);
    e1000_write_reg(e1000, E1000_TDT, 0);

	/* Clear the receive ring */
    e1000_write_reg(e1000, E1000_RDH, 0);
    e1000_write_reg(e1000, E1000_RDT, 0);

	/**
     * Delay to allow any outstanding PCI transactions to complete before
	 * resetting the device
	 */
    latency(1);

	/* Clear interrupt mask to stop board from generating interrupts */
    e1000_write_reg(e1000, E1000_IMC, 0xffffffff);

    /* Clear any pending interrupt events. */
    while (0 != e1000_read_reg(e1000, E1000_ICR)) ;
}

/**
 * e1000_configure_tx - Configure 8254x Transmit Unit after Reset
 **/
static void e1000_configure_tx(void)
{
    /* p5 begin: 初始化发送环，把 DMA 用到的地址全部转换成物理地址 */
    // 初始化发送槽位。
    // 发送环中的每个槽绑定一个专用缓冲区。
    // 上电时没有待发帧，所以软件把每项标为可用。
    for (unsigned i = 0; i < TXDESCS; ++i) {
        tx_desc_array[i] = (struct e1000_tx_desc){
            .addr = kva2pa((uintptr_t)tx_pkt_buffer[i]),
            .status = E1000_TXD_STAT_DD,
        };
    }
    local_flush_dcache();

    // 两个 32 位寄存器拼成 64 位的环基地址；TDLEN 的单位是字节。
    // 告诉网卡发送环的位置。
    // TDBAL 和 TDBAH 保存同一个基址的低、高 32 位，TDLEN 写数组字节数。
    // 头尾同为零表示没有已提交的发送项。
    uint64_t base = kva2pa((uintptr_t)tx_desc_array);
    e1000_write_reg(e1000, E1000_TDBAL, (uint32_t)base);
    e1000_write_reg(e1000, E1000_TDBAH, (uint32_t)(base >> 32));
    e1000_write_reg(e1000, E1000_TDLEN, sizeof(tx_desc_array));
    e1000_write_reg(e1000, E1000_TDH, 0);
    e1000_write_reg(e1000, E1000_TDT, 0);

    // 配置发送控制。
    // 先设置帧间隔，再启用发送。
    // 启动时的参数由 E1000 寄存器控制，发送函数随后才逐项提交帧。
    uint32_t gaps = DEFAULT_82543_TIPG_IPGT_COPPER |
                    (DEFAULT_82543_TIPG_IPGR1 << E1000_TIPG_IPGR1_SHIFT) |
                    (DEFAULT_82543_TIPG_IPGR2 << E1000_TIPG_IPGR2_SHIFT);
    e1000_write_reg(e1000, E1000_TIPG, gaps);
    // 按任务书开启发送和短帧自动补齐，CT=0x10，COLD=0x40。
    e1000_write_reg(e1000, E1000_TCTL,
                    E1000_TCTL_EN | E1000_TCTL_PSP | (0x10u << 4) | (0x40u << 12));
    /* p5 end */
}

/**
 * e1000_configure_rx - Configure 8254x Receive Unit after Reset
 **/
static void e1000_configure_rx(void)
{
    /* p5 begin: 配置固定 MAC、接收环和半环阈值中断 */
    // 配置接收地址。
    // RAL0 容纳 MAC 的前四个字节，RAH0 容纳后两个字节及地址有效位。
    // 网卡用这组寄存器匹配目的 MAC。
    uint32_t ral = 0;
    for (unsigned i = 0; i < 4; ++i)
        ral |= (uint32_t)enetaddr[i] << (8 * i);
    uint32_t rah = (uint32_t)enetaddr[4] | ((uint32_t)enetaddr[5] << 8) | E1000_RAH_AV;
    e1000_write_reg(e1000, E1000_RA, ral);
    e1000_write_reg(e1000, E1000_RA + 4, rah);

    // 把接收缓冲交给网卡。
    // 接收描述符只预填 DMA 缓冲的物理地址，长度和状态由网卡回写。
    // RDT 初值取最后一项，软件会从其后一项也就是第 0 项开始检查。
    for (unsigned i = 0; i < RXDESCS; ++i) {
        rx_desc_array[i] = (struct e1000_rx_desc){
            .addr = kva2pa((uintptr_t)rx_pkt_buffer[i]),
        };
    }
    rx_fragment = false;
    local_flush_dcache();
    uint64_t base = kva2pa((uintptr_t)rx_desc_array);
    e1000_write_reg(e1000, E1000_RDBAL, (uint32_t)base);
    e1000_write_reg(e1000, E1000_RDBAH, (uint32_t)(base >> 32));
    e1000_write_reg(e1000, E1000_RDLEN, sizeof(rx_desc_array));
    e1000_write_reg(e1000, E1000_RDH, 0);
    e1000_write_reg(e1000, E1000_RDT, RXDESCS - 1);

    // 启用接收与通知。
    // 广播接收和 2048 字节缓冲在 RCTL 配置。
    // 接收中断使用 RXDMT0，阈值看的是网卡手里还剩多少可用描述符。
    e1000_write_reg(e1000, E1000_RCTL,
                    E1000_RCTL_EN | E1000_RCTL_BAM | E1000_RCTL_RDMTS_HALF |
                    E1000_RCTL_SZ_2048 | E1000_RCTL_SECRC);
    e1000_write_reg(e1000, E1000_IMS, E1000_IMS_RXDMT0);
    /* p5 end */
}

/**
 * e1000_init - Initialize e1000 device and descriptors
 **/
void e1000_init(void)
{
    /* Reset E1000 Tx & Rx Units; mask & clear all interrupts */
    e1000_reset();

    /* Configure E1000 Tx Unit */
    e1000_configure_tx();

    /* Configure E1000 Rx Unit */
    e1000_configure_rx();
}

/**
 * e1000_transmit - Transmit packet through e1000 net device
 * @param txpacket - The buffer address of packet to be transmitted
 * @param length - Length of this packet
 * @return - Number of bytes that are transmitted successfully
 **/
int e1000_transmit(void *txpacket, int length)
{
    /* p5 begin: 填完数据与描述符，再移动 TDT 把这一项交给 DMA */
    // 判断发送环能不能接收新帧。
    // TDT 指软件下一次要写的槽位。
    // 环留一格区分空和满，同时检查槽位的 DD，确认网卡已经交还它。
    if (length <= 0 || length > TX_PKT_SIZE)
        return -1;

    unsigned tail = e1000_read_reg(e1000, E1000_TDT);
    unsigned next = (tail + 1) % TXDESCS;
    struct e1000_tx_desc *desc = &tx_desc_array[tail];
    local_flush_dcache();
    // 保留一个环槽区分空和满，DD 置位才允许重用缓冲区。
    if (next == e1000_read_reg(e1000, E1000_TDH) ||
        !(((volatile struct e1000_tx_desc *)desc)->status & E1000_TXD_STAT_DD))
        return 0;

    // 填完后再敲发送门铃。
    // 先准备帧数据、长度和命令，再清 DD 并同步。
    // 最后写 TDT，避免设备在软件写完之前读取这一项。
    memcpy((uint8_t *)tx_pkt_buffer[tail], (const uint8_t *)txpacket, length);
    desc->length = length;
    desc->cmd = E1000_TXD_CMD_EOP | E1000_TXD_CMD_IFCS | E1000_TXD_CMD_RS;
    desc->status = 0;
    local_flush_dcache();
    e1000_write_reg(e1000, E1000_TDT, next);
    return length;
    /* p5 end */
}

/* p5 begin: RDT 后一项是软件下一次要读取的描述符 */
// 只查询下一帧是否可读。
// 查询接口只观察 DD，接收函数才会复制数据并归还描述符，因此时钟补查不会消耗帧。
static unsigned rx_next(void)
{
    return (e1000_read_reg(e1000, E1000_RDT) + 1) % RXDESCS;
}

bool e1000_rx_ready(void)
{
    unsigned next = rx_next();
    local_flush_dcache();
    return ((volatile struct e1000_rx_desc *)&rx_desc_array[next])->status &
           E1000_RXD_STAT_DD;
}
/* p5 end */

/**
 * e1000_poll - Receive packet through e1000 net device
 * @param rxbuffer - The address of buffer to store received packet
 * @return - Length of received packet
 **/
int e1000_poll(void *rxbuffer)
{
    /* p5 begin: 只读取 DD 置位的项，复制完毕再归还描述符 */
    // 接收一帧并校验状态。
    // DD 表示写回完成，EOP 表示到了帧尾。
    // 错误帧与跨描述符帧会归还槽位并继续找下一项，只有有效的单描述符帧才交给调用者。
    for (;;) {
        unsigned next = rx_next();
        struct e1000_rx_desc *desc = &rx_desc_array[next];
        local_flush_dcache();
        uint8_t status = ((volatile struct e1000_rx_desc *)desc)->status;
        if (!(status & E1000_RXD_STAT_DD))
            return 0;
        // 先确认 DMA 回写完成，再读长度与数据。跳过坏帧和跨描述符帧。
        local_flush_dcache();
        int length = desc->length;
        bool complete = status & E1000_RXD_STAT_EOP;
        bool valid = complete && !rx_fragment && !desc->errors &&
                     length > 0 && length <= RX_PKT_SIZE;
        rx_fragment = !complete;
        if (valid)
            memcpy((uint8_t *)rxbuffer, (const uint8_t *)rx_pkt_buffer[next], length);

        // 清状态并把槽位还给 DMA。
        // 帧数据先复制出去，再清除本轮写回的字段。
        // 缓冲物理地址保留，最终通过 RDT 告诉网卡该槽可以复用。
        uint64_t addr = desc->addr;
        *desc = (struct e1000_rx_desc){.addr = addr};
        local_flush_dcache();
        e1000_write_reg(e1000, E1000_RDT, next);
        if (valid)
            return length;
    }
    /* p5 end */
}
