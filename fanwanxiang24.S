
.global main
main:
    .equ result_addr, 0x502001fc

    li s0, 1                 
    li s1, 201
    la s2, result_addr        

check_loop:
    mv a0, s0                 
    jal ra, is_prime         
    sw a0, 0(s2)              
    addi s2, s2, 4            
    addi s0, s0, 1            
    bne s0, s1, check_loop

stop:
    j stop
    nop


is_prime:
    li t0, 2
    blt a0, t0, not_prime     

divide_loop:
    mul t1, t0, t0
    blt a0, t1, prime         

    rem t2, a0, t0
    beqz t2, not_prime        

    addi t0, t0, 1
    j divide_loop

prime:
    li a0, 1
    ret

not_prime:
    li a0, 0
    ret







    