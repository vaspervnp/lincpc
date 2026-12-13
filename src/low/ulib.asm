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

;-----------------------------------------------------------------------------
; Drawing on the screen that the program holds (gfx, k2/gfx.asm). Programs
; call these through the table at GFX_BLIT (#0068), in user mode:
;       HL = source, DE = screen offset (0-#3FFF: what gfx_at(x, y) gives),
;       B = width in bytes, C = height in pixel lines
; Each line is the next pixel line of the screen (+#800, +80-#3800 at the end
; of a character row). They draw only for the process that holds the screen,
; and only while it is shown; otherwise they return at once. The screen may be
; base RAM page 1, which is mapped into the window here: the program's own
; code is there, so the window gets its bank back before RET. The program
; may be preempted halfway: the context switch keeps the window's bank.
; What is drawn from (or saved to) may be anywhere in the program's memory:
; a program in one part keeps its data with its code, in the window, and
; then each line goes through a buffer on its stack (ugx_lines).
; Keeps IX and IY.
;-----------------------------------------------------------------------------
ug_blit:                               ; copy HL to the screen
        push ix
        ld ix,ul_blit
        xor a
        jr ugx_lines
ug_blitm:                              ; HL = pairs of bytes: the mask (1: keep
        push ix                         ; the screen's bit) and the picture
        ld ix,ul_blitm
        ld a,1
        jr ugx_lines
ug_save:                               ; the other way: the screen to HL
        push ix
        ld ix,ul_save
        ld a,2
; ugx_lines - the lines of blit, blitm, save. A = 0, 1 (pairs), 2 (from the
; screen); IX = the routine for one line (HL = the program's side, DE = the
; screen, B = the width; it leaves HL at the next line's). IX is pushed.
ugx_lines:
        push af
        call ugx_ok
        jr nz,.none
        ld a,(scr_bank)                 ; the program's memory in the window,
        or a                            ; where the screen is mapped?
        jr z,.fast
        ld a,h
        and #C0
        cp #40
        jr z,.slow
.fast   pop af
        call ugx_map
        push af
.fl     push bc
        push de
        call .ix
        pop de
        call ugx_down
        pop bc
        dec c
        jr nz,.fl
        pop af
        call ugx_unmap
        pop ix
        ret
.none   pop af
        pop ix
        ret
.ix     jp (ix)
.slow   pop af                          ; a line at a time through 160 bytes
        push iy                         ; on the stack (HIGH): IY+0 the kind,
        ld iy,-162                      ; IY+1 the width, IY+2 the buffer
        add iy,sp
        ld sp,iy
        ld (iy+0),a
.sl     push bc
        push de
        ld (iy+1),b
        ld a,(iy+0)
        cp 2
        jr z,.ssave
        ld c,b                          ; the program's line to the buffer
        or a
        jr z,.n
        sla c
.n      ld b,0
        push de
        push iy
        pop de
        inc de
        inc de
        ldir
        pop de
        push hl
        push iy
        pop hl
        inc hl
        inc hl
        ld b,(iy+1)
        call ugx_map                    ; and to the screen
        push af
        call .ix
        pop af
        call ugx_unmap
        pop hl
        jr .next
.ssave  push hl                         ; the screen's line to the buffer
        push iy
        pop hl
        inc hl
        inc hl
        call ugx_map
        push af
        call .ix
        pop af
        call ugx_unmap
        pop de                          ; and to the program
        push iy
        pop hl
        inc hl
        inc hl
        ld c,(iy+1)
        ld b,0
        ldir
        ex de,hl
.next   pop de
        call ugx_down
        pop bc
        dec c
        jr nz,.sl
        ld sp,iy
        ld hl,162
        add hl,sp
        ld sp,hl
        pop iy
        pop ix
        ret

ul_blit:
        ld c,b
        ld b,0
        ldir
        ret
ul_blitm:
        ld a,(de)
        and (hl)
        inc hl
        or (hl)
        inc hl
        ld (de),a
        inc de
        djnz ul_blitm
        ret
ul_save:
        ex de,hl
        ld c,b
        ld b,0
        ldir
        ex de,hl
        ret

ug_fill:                               ; A = the byte
        ld l,a
        call ugx_ok
        ret nz
        call ugx_map
        push af
.line   push bc
        push de
        ld a,l
.byte   ld (de),a
        inc de
        djnz .byte
        pop de
        call ugx_down
        pop bc
        dec c
        jr nz,.line
        pop af
        jp ugx_unmap

ug_copy:                               ; screen to screen: HL = the source's offset
        call ugx_ok
        ret nz
        ld a,(scr_hi)
        add a,h
        ld h,a
        call ugx_map
        push af
.line   push bc
        push hl
        push de
        ld c,b
        ld b,0
        ldir
        pop de
        pop hl
        call ugx_down
        ex de,hl
        call ugx_down
        ex de,hl
        pop bc
        dec c
        jr nz,.line
        pop af
        jp ugx_unmap

; ugx_ok - Z: the caller holds the screen and it is shown; D then has the
; screen's base added. NZ: draw nothing. Keeps BC, E, HL.
ugx_ok: push hl
        push de
        ld hl,(cur_proc)
        ld de,-proctab
        add hl,de
        add hl,hl
        add hl,hl                       ; H = the slot (64 bytes each)
        inc h
        ld a,(gfx_owner)
        cp h
        pop de
        pop hl
        ret nz
        ld a,(gfx_shown)
        dec a
        ret nz
        ld a,(scr_hi)
        add a,d
        ld d,a
        xor a
        ret

; ugx_map - the screen into the window if it lives there. A = the bank that
; was there, for ugx_unmap. Keeps BC, DE, HL.
ugx_map:
        ld a,(scr_bank)
        or a
        ld a,(cur_bank)
        ret z
        push af
        ld a,(scr_bank)
        call bank_set
        pop af
        ret
; ugx_unmap - A = the bank to put back
ugx_unmap:
        ld b,a
        ld a,(scr_bank)
        or a
        ret z
        ld a,b
        jp bank_set

; ugx_down - DE = the address of the next pixel line
ugx_down:
        ld a,d
        add a,8
        ld d,a
        and #38
        ret nz
        ld a,e
        add a,80
        ld e,a
        ld a,d
        adc a,#C0
        ld d,a
        ret
