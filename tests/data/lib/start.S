.section .text
.global _start
_start:
# Since GCC is old on the Hydra/Tesla machines, we have to turn of relaxation
# to avoid the global pointer being set to itself, and hence, not really being
# set to anything.
.option push
.option norelax
    # Any non-zero HART will go park, which is just a loop calling `stop_hart`. The
    # loop is just in case the call is not yet functional.
    csrr    t0, mhartid
    bnez    t0, park
    # First, we need a stack, which we get from the linker script (bottom of the memory)
    la      sp, _stack_end
    # Set the global pointer, again __global_pointer$ comes from the linker script.
    la      gp, __global_pointer$
    # Now, we need to clear the BSS section. Most languages will expect this to be 0, so if
    # we don't clear it, "undefined" behavior may result.
    la      t0, _bss_start
    la      t1, _bss_end
1:
    bge     t0, t1, 1f
    sw      zero, (t0)
    addi    t0, t0, 4
    j       1b
1:
# We are done clearing the BSS section, now initialize and go to main.
.option pop
    call    libtinyc_init
    call    main
    li      a7, 0
    ecall
    # We called the `exit` system call, so this shouldn't happen, but
    # -if it does, drop down to park it.
.type _start, function
.size _start, . - _start


park:
    call    stop_hart
    wfi
    j       park
.type park, function
.size park, . - park
