section .multiboot
align 8
mb2_start:
    dd 0xE85250D6       ; magic
    dd 0                ; architecture (i386)
    dd mb2_end - mb2_start  ; header length
    dd -(0xE85250D6 + 0 + (mb2_end - mb2_start))  ; checksum

    ; Information request tag: ask for framebuffer + mmap
    dw 1                ; type = information request
    dw 0                ; flags
    dd 16               ; size (header 8 + 2 requests * 4)
    dd 8                ; request framebuffer info tag
    dd 6                ; request memory map tag

    ; Framebuffer request tag: tell GRUB we want framebuffer mode
    dw 5                ; type = framebuffer
    dw 1                ; flags = optional (fall back to text if unavailable)
    dd 24               ; size (8-aligned: header 8 + 12 data + 4 pad)
    dd 0                ; width (don't care)
    dd 0                ; height (don't care)
    dd 0                ; depth (don't care)
    dd 0                ; padding to 8-byte alignment

    ; Terminator tag
    dw 0                ; type
    dw 0                ; flags
    dd 8                ; size
mb2_end:

section .text
global start
extern kernel_main

start:
    mov esp, stack_top
    push ebx             ; multiboot2 info pointer
    push eax             ; magic (0x36D76289)
    call kernel_main
    cli
.hang:
    hlt
    jmp .hang

section .bss
align 16
stack_bottom:
    resb 16384
stack_top:
