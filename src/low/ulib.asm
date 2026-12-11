;=============================================================================
; LinCPC - user library, part 2 (LOW, always mapped; user mode only)
;
; Helpers shared by the programs of both user banks. Like the rest of the
; library they keep their state in registers, on the caller's stack or in a
; structure the caller owns, so they are safe under preemption.
;=============================================================================

; ivar - HL = offset -> HL = address inside the program's private data (IY+HL)
ivar:   push de
        push iy
        pop de
        add hl,de
        pop de
        ret

; ap_dec - append HL as decimal text at DE. DE -> the NUL behind it. Keeps BC.
ap_dec: push bc
        push de                         ; destination
        ex de,hl
        ld hl,-6
        add hl,sp
        ld sp,hl
        ex de,hl                        ; HL = value, DE = scratch
        call utoa                       ; HL = digits
        ex de,hl
        ld hl,6
        add hl,sp
        ld a,(hl)
        inc hl
        ld h,(hl)
        ld l,a                          ; HL = destination
        ex de,hl
        call strcpy
        ld hl,8
        add hl,sp
        ld sp,hl
        pop bc
        ret

; put_dec2 - A (0-99) -> two digits on stdout. Preserves BC, DE, HL.
put_dec2:
        push bc
        ld b,'0'-1
.tens   inc b
        sub 10
        jr nc,.tens
        add a,'0'+10
        ld c,a
        ld a,b
        call putc
        ld a,c
        call putc
        pop bc
        ret

; die - HL = prefix, A = errno: report on stderr and exit with status 1
die:    call perror
        ld a,1
        SYS NR_EXIT

;-----------------------------------------------------------------------------
; Buffered reader. IX -> 68 byte structure: +0 fd, +1 bytes left, +2 pointer,
; +4 64 byte buffer. Set +0 and clear +1 to start.
;-----------------------------------------------------------------------------
; rd_getc - A = next byte. CF=1 at end of file or on error. Keeps BC, DE, HL.
rd_getc:
        ld a,(ix+1)
        or a
        jr nz,.have
        push hl
        push de
        push bc
        push ix
        pop hl
        ld de,4
        add hl,de
        ld (ix+2),l
        ld (ix+3),h
        ld a,(ix+0)
        ld bc,64
        SYS NR_READ
        ld a,c
        pop bc
        pop de
        pop hl
        ret c
        or a
        scf
        ret z
        ld (ix+1),a
.have   dec (ix+1)
        push hl
        ld l,(ix+2)
        ld h,(ix+3)
        ld a,(hl)
        inc hl
        ld (ix+2),l
        ld (ix+3),h
        pop hl
        or a
        ret

; rd_line - HL = buffer, B = its size -> one line without the newline, NUL
; terminated; A = C = length. CF=1 at end of file (nothing was read).
rd_line:
        ld c,0
.loop   call rd_getc
        jr c,.eof
        cp 10
        jr z,.done
        cp 13
        jr z,.loop
        ld e,a
        ld a,c
        inc a
        cp b
        jr nc,.loop                     ; too long: the rest is dropped
        ld (hl),e
        inc hl
        inc c
        jr .loop
.eof    ld a,c
        or a
        scf
        ret z
.done   ld (hl),0
        ld a,c
        or a
        ret

;-----------------------------------------------------------------------------
; cat_file - copy file HL to stdout. CF=1 A=errno on an error.
; cat_fd   - copy descriptor A to stdout until end of file. E = the fd.
;-----------------------------------------------------------------------------
cat_file:
        ld b,O_RDONLY
        SYS NR_OPEN
        ret c
        call cat_fd
        push af
        ld a,e
        SYS NR_CLOSE
        pop af
        ret
cat_fd: ld e,a
        ld d,0
        ld hl,-64
        add hl,sp
        ld sp,hl                        ; HL = buffer
.loop   push hl
        push de
        ld a,e
        ld bc,64
        SYS NR_READ
        pop de
        pop hl
        jr c,.error
        ld a,b
        or c
        jr z,.done
        push hl
        push de
        ld a,1
        SYS NR_WRITE
        pop de
        pop hl
        jr nc,.loop
.error  ld d,a
.done   ld hl,64
        add hl,sp
        ld sp,hl
        ld a,d
        or a
        ret z
        scf
        ret

; get_hostname - DE = 17 byte buffer <- first word of /etc/hostname
get_hostname:
        push de
        ld hl,path_hostname
        ld b,O_RDONLY
        SYS NR_OPEN
        pop hl
        jr c,.dflt
        ld e,a
        push hl
        push de
        ld bc,16
        SYS NR_READ
        pop de
        pop hl
        jr nc,.got
        ld bc,0
.got    push hl
        add hl,bc
        ld (hl),0
        ld a,e
        SYS NR_CLOSE
        pop hl
        push hl
.scan   ld a,(hl)
        cp 33
        jr c,.cut
        inc hl
        jr .scan
.cut    ld (hl),0
        pop hl
        ld a,(hl)
        or a
        ret nz
.dflt   ex de,hl
        ld hl,str_lincpc
        jp strcpy

; in_list - HL = comma separated list, DE = name -> Z if the name is in it
in_list:
.next   push de
.cmp    ld a,(de)
        or a
        jr z,.endname
        cp (hl)
        jr nz,.skip
        inc hl
        inc de
        jr .cmp
.endname
        ld a,(hl)
        pop de
        or a
        ret z
        cp ','
        ret z
        push de
.skip   pop de
.sk2    ld a,(hl)
        or a
        jr z,.no
        inc hl
        cp ','
        jr nz,.sk2
        jr .next
.no     inc a
        ret

path_hostname:
        db "/etc/hostname",0
str_lincpc:
        db "lincpc",0

;-----------------------------------------------------------------------------
; run_cmd - start a program from a command line.
;   HL = "name arguments...", BC = spawn attribute block or 0,
;   A = 0 to spawn a child, 1 to exec (replace the caller)
; A name without '/' is looked for in /bin, in /sbin, then in /usr/bin
; (programs in files, see k1/exec.asm).
; out: A = pid of the child; CF=1 A=errno
;-----------------------------------------------------------------------------
run_cmd:
        push ix
        ld ix,0
        add ix,sp
        push af                         ; (ix-1) = mode
        push bc                         ; (ix-4) = attribute block
        ex de,hl
        ld hl,-52
        add hl,sp
        ld sp,hl                        ; path buffer
        ex de,hl                        ; HL = command line, DE = buffer
.skip   ld a,(hl)
        cp ' '
        jr nz,.word
        inc hl
        jr .skip
.word   ld b,0                          ; B = 1: the name is a path
        push hl
.scan   ld a,(hl)
        or a
        jr z,.end
        cp ' '
        jr z,.end
        cp '/'
        jr nz,.nx
        ld b,1
.nx     inc hl
        jr .scan
.end    pop hl
        ld c,0                          ; C = 0 try /bin, 1 try /sbin
.try    push hl
        push bc
        push de
        ld a,b
        or a
        jr nz,.copy
        push hl
        ld hl,rc_bin
        ld a,c
        or a
        jr z,.dir
        ld hl,rc_sbin
        dec a
        jr z,.dir
        ld hl,rc_usr
.dir    call strcpy
        pop hl
.copy   ld b,40
.cl     ld a,(hl)
        or a
        jr z,.cend
        cp ' '
        jr z,.cend
        ld (de),a
        inc hl
        inc de
        djnz .cl
.cend   xor a
        ld (de),a
.args   ld a,(hl)
        cp ' '
        jr nz,.go
        inc hl
        jr .args
.go     ex de,hl                        ; DE = arguments
        pop hl                          ; HL = path
        push hl
        ld c,(ix-4)
        ld b,(ix-3)
        ld a,(ix-1)
        or a
        jr nz,.exec
        SYS NR_SPAWN
        jr .done
.exec   SYS NR_EXEC
.done   pop de
        pop bc
        pop hl
        jr nc,.out
        cp ENOENT
        jr nz,.err
        ld a,b
        or a
        jr nz,.enoent
        ld a,c
        cp 2
        jr nc,.enoent
        inc c
        jr .try
.enoent ld a,ENOENT
.err    scf
.out    ld sp,ix
        pop ix
        ret
rc_bin: db "/bin/",0
rc_sbin:
        db "/sbin/",0
rc_usr: db "/usr/bin/",0
