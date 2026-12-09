#include <e1000.h>
#include <type.h>
#include <os/sched.h>
#include <os/string.h>
#include <os/list.h>
#include <os/smp.h>
/* p5 begin: 复用 P4 的用户页表拷贝和网络层的中断接口 */
// 复用 P4 的地址空间拷贝。
// 发送端从用户地址读，接收端向用户地址写。
// 两条路径都通过当前进程页表及 P4 拷贝接口。
#include <os/mm.h>
#include <os/net.h>
/* p5 end */

static LIST_HEAD(send_block_queue);
static LIST_HEAD(recv_block_queue);

/* p5 begin: 内核大锁保护这个缓冲区，阻塞后须重新复制发送数据 */
// 内核暂存单帧。
// 暂存区共享，当前系统调用被阻塞后，其他任务可能使用它。
// 发送进程从等待中回来时，需要重新从自己的用户缓冲区复制原帧。
static uint8_t packet_buffer[TX_PKT_SIZE > RX_PKT_SIZE ? TX_PKT_SIZE : RX_PKT_SIZE];
/* p5 end */

int do_net_send(void *txpacket, int length)
{
    /* p5 begin: 系统调用复制一帧，发送环满时等待 TXQE */
    // 检查参数并先尝试发送。
    // 正常情况直接提交。
    // 返回 0 才说明暂时没有发送槽位，下一小段会准备中断等待。
    if (!e1000 || length <= 0 || length > TX_PKT_SIZE)
        return -1;

    for (;;) {
        if (p4_copy_from_user(packet_buffer, current_running->pgdir,
                              (uintptr_t)txpacket, length))
            return -1;
        int sent = e1000_transmit(packet_buffer, length);
        if (sent)
            return sent;

        // 先开 TXQE、再检查一次，覆盖 DMA 在检查与入队之间完成的情况。
        // 启用 TXQE、复查，再进入等待。
        // 先打开 TXQE 后复查发送槽位，覆盖设备恰好在检查与准备入队之间发完的情况。
        // 只有第二次仍然发不了才进入阻塞。
        e1000_write_reg(e1000, E1000_IMS, E1000_IMS_TXQE);
        sent = e1000_transmit(packet_buffer, length);
        if (sent) {
            if (list_empty(&send_block_queue))
                e1000_write_reg(e1000, E1000_IMC, E1000_IMC_TXQE);
            return sent;
        }
        do_block(&current_running->list, &send_block_queue);
    }
    /* p5 end */
}

int do_net_recv(void *rxbuffer, int pkt_num, int *pkt_lens)
{
    /* p5 begin: 按帧拷贝数据和长度，累计到请求的数量后返回总字节数 */
    // 接收系统调用的边界检查。
    // 用户传入两块区域：一块连续放帧字节，一块按帧存长度。
    // 这里先检查起址和长度表容量，每次实际复制时再验证对应用户页。
    if (!e1000 || pkt_num < 0)
        return -1;
    uintptr_t data = (uintptr_t)rxbuffer;
    uintptr_t lengths = (uintptr_t)pkt_lens;
    if (pkt_num && (!data || data >= P4_USER_TOP || !lengths ||
                    lengths >= P4_USER_TOP ||
                    (unsigned long)pkt_num > (P4_USER_TOP - lengths) / sizeof(int)))
        return -1;

    // 按请求数量收满一批。
    // 每次循环只交付一帧，处理完的槽位可被网卡复用。
    // 收包环 64 项，所以 72 帧的请求可以跨一圈。
    int total = 0;
    for (int i = 0; i < pkt_num; ++i) {
        int length;
        // 当前一圈收完后照常等下一圈，描述符总数不限制系统调用的收包数。
        while (!(length = e1000_poll(packet_buffer)))
            do_block(&current_running->list, &recv_block_queue);

        uintptr_t pgdir = current_running->pgdir;
        if ((unsigned)total > 0x7fffffffu - (unsigned)length ||
            p4_copy_to_user(pgdir, data + total, packet_buffer, length) ||
            p4_copy_to_user(pgdir, lengths + (uintptr_t)i * sizeof(int),
                            &length, sizeof(length)))
            return -1;
        total += length;
    }
    return total;
    /* p5 end */
}

/* p5 begin: DMA 事件只将等待者转入就绪队列，实际收发仍在系统调用中 */
// TXQE 唤醒发送等待者。
// 硬件发送队列变空时，先关闭本次 TXQE 使能，再把等待发送的进程逐个转为可调度。
static void e1000_handle_txqe(void)
{
    // 本轮发送完后关掉 TXQE，下次环满有等待者时再使能。
    e1000_write_reg(e1000, E1000_IMC, E1000_IMC_TXQE);
    while (!list_empty(&send_block_queue))
        do_unblock(send_block_queue.next);
}

// RXDMT0 唤醒接收等待者。
// 只把接收等待者移到就绪队列，实际取包和写用户内存仍由系统调用完成。
static void e1000_handle_rxdmt0(void)
{
    while (!list_empty(&recv_block_queue))
        do_unblock(recv_block_queue.next);
}

// 时钟补查低流量。
// 少量帧和批次末尾可能达不到半环中断阈值。
// 补查只在有人等待且下一项 DD 已置位时唤醒。
void net_poll_rx_waiters(void)
{
    // 少量帧可能永远达不到半环阈值；到时钟中断再查一次下一项的 DD。
    if (!list_empty(&recv_block_queue) && e1000_rx_ready())
        e1000_handle_rxdmt0();
}
/* p5 end */

void net_handle_irq(void)
{
    /* p5 begin: ICR 读取时清除，同一快照内分别处理两种原因 */
    // 读取并分派网卡事件。
    // ICR 有读清除语义。
    // 一份快照可能同时包含多个事件，因此读取一次，再独立检查收发两个事件位。
    uint32_t cause = e1000_read_reg(e1000, E1000_ICR);
    if (cause & E1000_ICR_TXQE)
        e1000_handle_txqe();
    if (cause & E1000_ICR_RXDMT0)
        e1000_handle_rxdmt0();
    /* p5 end */
}
