; hello - a program in assembler that uses the C library
;   tools/mklx.py sdk/examples/hello.asm -o hello
        include "crt0.asm"

; int main(int argc, char **argv)
_main:  ld hl,msg
        push hl
        call _puts
        pop bc
        call _getpid
        push hl                         ; pid
        ld hl,4
        add hl,sp
        ld e,(hl)
        inc hl
        ld d,(hl)
        push de                         ; argc
        ld hl,fmt
        push hl
        call _printf
        pop bc
        pop bc
        pop bc
        ld hl,0
        ret
msg:    db "Hello from a program in a file!",0
fmt:    db "argc=%d pid=%d",10,0

        include "libc.asm"
