/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * * * * * * * * * * * * Copyright (C) 2018 Institute of Computing
 * Technology, CAS Author : Han Shukai (email :
 * hanshukai@ict.ac.cn)
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * * * * * * * * * * * * Changelog: 2019-8 Reimplement queue.h.
 * Provide Linux-style doube-linked list instead of original
 * unextendable Queue implementation. Luming
 * Wang(wangluming@ict.ac.cn)
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * * * * * * * * * * * *
 *
 * Permission is hereby granted, free of charge, to any person
 * obtaining a copy of this software and associated documentation
 * files (the "Software"), to deal in the Software without
 * restriction, including without limitation the rights to use,
 * copy, modify, merge, publish, distribute, sublicense, and/or
 * sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following
 * conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES
 * OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT
 * HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY,
 * WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR
 * OTHER DEALINGS IN THE SOFTWARE.
 *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * * * * * * * * * * * */

#ifndef INCLUDE_LIST_H_
#define INCLUDE_LIST_H_

#include <type.h>

// double-linked list
typedef struct list_node
{
    struct list_node *next, *prev;
} list_node_t;

typedef list_node_t list_head;

// LIST_HEAD is used to define the head of a list.
#define LIST_HEAD(name) struct list_node name = {&(name), &(name)}

/* TODO: [p2-task1] implement your own list API */


//TODO：循环双向链表作为就绪队列和等待队列；队尾加入、队首取出。
static inline void list_init(list_head *head) //初始化队列头或尚未入队的节点。
{
    head->next = head; //空队列的后继指向自己。
    head->prev = head; //空队列的前驱也指向自己。
}

static inline int list_empty(const list_head *head) //判断队列中是否没有进程节点。
{
    return head->next == head; // 队首仍为队列头，说明队列为空。
}

static inline void list_add_tail(list_node_t *node, list_head *head) //将节点加入队尾
{
    node->prev = head->prev; //新节点的前驱是原队尾。
    node->next = head; //新节点的后继是队列头。
    head->prev->next = node; //原队尾连接到新节点。
    head->prev = node; //队列头记录新的队尾。
}

static inline void list_del(list_node_t *node) //从当前队列摘下一个节点。
{
    node->prev->next = node->next; //前驱越过当前节点，连接后继。
    node->next->prev = node->prev; //后继越过当前节点，连接前驱。
    list_init(node); //摘下后恢复自环，避免保留旧队列指针。
}

static inline list_node_t *list_pop(list_head *head) //取出队首节点；空队列返回空指针。
{
    if (list_empty(head)) { //空队列不能把队列头当成进程节点。
        return 0; //返回的是空指针，不是“返回 pid0”。调度器拿到空指针后，再决定运行 pid0
    }
    list_node_t *node = head->next; //保存最先入队的节点。
    list_del(node); //取出时同时从队列摘除。
    return node; //返回链表节点地址，供调用者恢复所属 PCB。
}


//由节点地址找回整个 PCB
#define list_entry(node, type, member) ((type *)((char *)(node) - (ptr_t)&((type *)0)->member)) // [修复] 节点地址减成员偏移，得到所属结构体地址。
//转换成按字节移动的指针
// 讲解示例（不执行）：char *node_addr = (char *)node;

//算出 list 距离 PCB 开头多少字节
// 讲解示例（不执行）：ptr_t member_offset = (ptr_t)&(((pcb_t *)0)->list);

//节点地址node减去list偏移，得到 PCB 开头地址
// 讲解示例（不执行）：char *pcb_addr = node_addr - member_offset;

//把起始地址转成 PCB 指针
// 讲解示例（不执行）：pcb_t *task = (pcb_t *)pcb_addr;





#endif