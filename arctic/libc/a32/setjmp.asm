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
;; libc/a32/setjmp.asm
;;      The C Standard Library
;;

        bits 32

section .text

        global _setjmp
        global _longjmp

align 16
        ; int setjmp(jmp_buf env)
_setjmp:
        mov eax, [esp+0]                ; eax = eip
        mov edx, [esp+4]                ; edx = env

        mov [edx+0], eax                ; env[0] = eip
        mov [edx+4], ecx                ; env[1] = ecx (unnecessary)
        mov [edx+8], ebx                ; env[2] = ebx

        mov dword [edx+12], esp
        add dword [edx+12], 4           ; env[3] = esp

        mov [edx+16], ebp               ; env[4] = ebp
        mov [edx+20], esi               ; env[5] = esi
        mov [edx+24], edi               ; env[6] = edi

        xor eax, eax                    ; eax = 0
        xor edx, edx                    ; edx = 0
        ret

align 16
        ; void longjmp(jmp_buf env, int val)
_longjmp:
        mov eax, [esp+8]                ; eax = val
        mov edx, [esp+4]                ; edx = env

        test eax, eax                   ; test zero
        jnz short .L1
        mov eax, 1                      ; eax = 1 (if val was zero)
.L1:    ; nop

        mov ecx, [edx+4]                ; restore register ecx
        mov ebx, [edx+8]                ; restore register ebx

        mov esp, [edx+12]               ; restore register esp
        mov ebp, [edx+16]               ; restore register ebp
        mov esi, [edx+20]               ; restore register esi
        mov edi, [edx+24]               ; restore register edi

        mov edx, [edx+0]                ; edx = eip
        jmp edx
