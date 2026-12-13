.section .text.start
.global _start
_start:
    mov $0x400000, %esp
    cld
    mov $__bss_start, %edi
    mov $__bss_end, %ecx
    sub %edi, %ecx
    xor %eax, %eax
    rep stosb
    call kmain
1:  cli
    hlt
    jmp 1b

.text
.macro ENTRY name, fn
.global \name
\name:
    pushal
    push %esp
    call \fn            # returns the stack pointer to resume
    mov %eax, %esp
    popal
    iret
.endm
ENTRY irq_timer, on_timer
ENTRY irq_yield, on_yield
ENTRY irq_fault, on_fault
ENTRY irq_sys,   on_syscall
.section .note.GNU-stack,"",@progbits
