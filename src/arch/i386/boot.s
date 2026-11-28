
/* Multiboot header */
.section .multiboot
.align 4

.set MB_MAGIC,    0x1BADB002
.set MB_FLAGS,    0x00000003
.set MB_CHECKSUM, -(MB_MAGIC + MB_FLAGS)

.long MB_MAGIC
.long MB_FLAGS
.long MB_CHECKSUM

/* Kernel entry point */
.section .text
.global _start
.type _start, @function

_start:
    /* Set up our own stack */
    mov $stack_top, %esp

    /* Clear the base pointer */
    mov $0, %ebp

    /* Call our C kernel */
    call kernel_main

    /* Stop if kernel_main returns */
halt:
    cli
    hlt
    jmp halt

/* Reserve 16 KB for the kernel stack */
.section .bss
.align 16

stack_bottom:
.skip 16384
stack_top:
.section .note.GNU-stack,"",@progbits
