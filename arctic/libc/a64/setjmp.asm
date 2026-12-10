;;
;; Copyright (c) 2026 Antti Tiihala
;;
;; Permission to use, copy, modify, and/or distribute this software for any
;; purpose with or without fee is hereby granted, provided that the above
;; copyright notice and this permission notice appear in all copies.
;;
;; THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
;; WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
;; MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
;; ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
;; WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
;; ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
;; OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
;;
;; libc/a64/setjmp.asm
;;      The C Standard Library
;;

        bits 64

section .text

        global setjmp
        global longjmp

align 16
        ; int setjmp(jmp_buf env)
setjmp:
        mov rax, [rsp+0]                ; rax = rip
        mov rdx, rcx                    ; edx = env

        mov [rdx+0], rax                ; env[0] = rip
        mov [rdx+8], rcx                ; env[1] = rcx (unnecessary)
        mov [rdx+16], rbx               ; env[2] = rbx

        mov qword [rdx+24], rsp
        add qword [rdx+24], 8           ; env[3] = rsp

        mov [rdx+32], rbp               ; env[4] = rbp
        mov [rdx+40], rsi               ; env[5] = rsi
        mov [rdx+48], rdi               ; env[6] = rdi

        mov [rdx+56], r8                ; env[7] = r8 (unnecessary)
        mov [rdx+64], r9                ; env[8] = r9 (unnecessary)
        mov [rdx+72], r10               ; env[9] = r10 (unnecessary)
        mov [rdx+80], r11               ; env[10] = r11 (unnecessary)

        mov [rdx+88], r12               ; env[11] = r12
        mov [rdx+96], r13               ; env[12] = r13
        mov [rdx+104], r14              ; env[13] = r14
        mov [rdx+112], r15              ; env[14] = r15

        xor eax, eax                    ; rax = 0
        xor edx, edx                    ; rdx = 0
        ret

align 16
        ; void longjmp(jmp_buf env, int val)
longjmp:
        xchg rcx, rdx                   ; rdx = env
        mov eax, ecx                    ; rax = val (dword)

        test eax, eax                   ; test zero
        jnz short .L1
        mov eax, 1                      ; rax = 1 (if val was zero)
.L1:    ; nop

        mov rcx, [rdx+8]                ; restore register rcx
        mov rbx, [rdx+16]               ; restore register rbx

        mov rsp, [rdx+24]               ; restore register rsp
        mov rbp, [rdx+32]               ; restore register rbp
        mov rsi, [rdx+40]               ; restore register rsi
        mov rdi, [rdx+48]               ; restore register rdi

        mov r8, [rdx+56]                ; restore register r8
        mov r9, [rdx+64]                ; restore register r9
        mov r10, [rdx+72]               ; restore register r10
        mov r11, [rdx+80]               ; restore register r11

        mov r12, [rdx+88]               ; restore register r12
        mov r13, [rdx+96]               ; restore register r13
        mov r14, [rdx+104]              ; restore register r14
        mov r15, [rdx+112]              ; restore register r15

        mov rdx, [rdx+0]                ; rdx = rip
        jmp rdx
