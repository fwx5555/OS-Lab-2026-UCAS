.global main
main:
    .equ result_addr, 0x502001fc

    li t0, 1              # i = 1
    li t1, 0              # sum = 0
    li t2, 51             # stop when i reaches 51

sum_loop:
    add t1, t1, t0        # sum += i
    addi t0, t0, 1        # i++
    bne t0, t2, sum_loop  # continue while i != 51

    la t3, result_addr    # load destination address
    sw t1, 0(t3)          # store 1275 (0x4fb)

stop:
    j stop
    nop
