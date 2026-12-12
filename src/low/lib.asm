;=============================================================================
; LinCPC - shared library (LOW, always mapped)
;
; Part 1: pure string helpers, usable from kernel and user code.
; Part 2: user mode "libc": stdio on top of system calls, number output,
;         argument tokenizer, /etc/passwd style lookups.  These are entered
;         by plain CALLs from programs in any bank; they keep all state in
;         registers and on the caller's stack, so they are re-entrant under
;         preemption.
; Part 3: kernel console and log.
;=============================================================================

;-----------------------------------------------------------------------------
; Part 1 - strings
;-----------------------------------------------------------------------------
; strlen - HL = string -> BC = length. Preserves HL, DE.
strlen:
        push hl
        ld bc,0
.loop   ld a,(hl)
        or a
        jr z,.done
        inc hl
        inc bc
        jr .loop
.done   pop hl
        ret

; strcmp - HL, DE = strings -> Z if equal
strcmp:
.loop   ld a,(de)
        cp (hl)
        ret nz
        or a
        ret z
        inc hl
        inc de
        jr .loop

; strcpy - HL = source, DE = destination. DE -> the copied NUL.
strcpy:
.loop   ld a,(hl)
        ld (de),a
        or a
        ret z
        inc hl
        inc de
        jr .loop

; atoi - HL = text -> DE = value, HL after the digits. CF=1 if no digit.
atoi:
        ld de,0
        ld a,(hl)
        sub '0'
        cp 10
        ccf
        ret c
.loop   ld a,(hl)
        sub '0'
        cp 10
        jr nc,.done
        push hl
        ld h,d
        ld l,e
        add hl,hl
        add hl,hl
        add hl,de
        add hl,hl
        ld e,a
        ld d,0
        add hl,de
        ex de,hl
        pop hl
        inc hl
        jr .loop
.done   or a
        ret

; atoo - HL = octal text -> DE = value, HL after. CF=1 if no digit.
atoo:
        ld de,0
        ld a,(hl)
        sub '0'
        cp 8
        ccf
        ret c
.loop   ld a,(hl)
        sub '0'
        cp 8
        jr nc,.done
        ex de,hl
        add hl,hl
        add hl,hl
        add hl,hl
        or l
        ld l,a
        ex de,hl
        inc hl
        jr .loop
.done   or a
        ret

; utoa - HL = value, DE = 6 byte buffer -> HL = first significant digit of
; the NUL terminated decimal text (inside the buffer). B = length.
utoa:
        push de
        ld bc,-10000
        call .digit
        ld bc,-1000
        call .digit
        ld bc,-100
        call .digit
        ld bc,-10
        call .digit
        ld a,l
        add a,'0'
        ld (de),a
        inc de
        xor a
        ld (de),a
        pop hl
        ld b,5
.strip  ld a,b
        dec a
        ret z
        ld a,(hl)
        cp '0'
        ret nz
        inc hl
        dec b
        jr .strip
.digit  ld a,'0'-1
.sub    inc a
        add hl,bc
        jr c,.sub
        sbc hl,bc
        ld (de),a
        inc de
        ret

; arg_next - HL = cursor in an argument string.
; out: Z if no more words; else NZ, DE = word (NUL terminated in place),
;      HL = cursor behind it. Honours "double" and 'single' quotes.
arg_next:
        ld a,(hl)
        cp ' '
        jr nz,.start
        inc hl
        jr arg_next
.start  or a
        ret z
        cp '"'
        jr z,.quote
        cp 39
        jr z,.quote
        ld d,h
        ld e,l
.word   ld a,(hl)
        or a
        jr z,.end
        cp ' '
        jr z,.cut
        inc hl
        jr .word
.cut    ld (hl),0
        inc hl
.end    or 1
        ret
.quote  ld c,a
        inc hl
        ld d,h
        ld e,l
.qloop  ld a,(hl)
        or a
        jr z,.end
        cp c
        jr z,.cut
        inc hl
        jr .qloop

; field_n - HL = NUL separated fields, A = index -> HL = that field
field_n:
        or a
        ret z
        ld b,a
.skip   ld a,(hl)
        inc hl
        or a
        jr nz,.skip
        djnz .skip
        ret

;-----------------------------------------------------------------------------
; Part 2 - user mode stdio
;-----------------------------------------------------------------------------
; fputs - A = fd, HL = string. HL -> behind the NUL. Preserves BC, DE.
fputs:
        push bc
        push de
        push af
        call strlen
        pop af
        push hl
        push bc
        SYS NR_WRITE
        pop bc
        pop hl
        add hl,bc
        inc hl
        pop de
        pop bc
        ret
puts:   ld a,1
        jr fputs
eputs:  ld a,2
        jr fputs

; print_inline - RST #18 followed by the text and a NUL. Keeps all registers.
print_inline:
        ex (sp),hl
        push af
        call puts
        pop af
        ex (sp),hl
        ret

; putc - A = character -> stdout. Preserves everything.
putc:
        push hl
        push de
        push bc
        push af
        ld hl,1
        add hl,sp                       ; -> the pushed A
        ld bc,1
        ld a,1
        SYS NR_WRITE
        pop af
        pop bc
        pop de
        pop hl
        ret
newline:
        ld a,10
        jr putc

; put_dec - HL = unsigned value -> stdout. Preserves BC, DE, HL.
put_dec:
        push hl
        push de
        push bc
        ld b,0
        jr put_dec_go
; put_dec_w - HL = value, A = field width (right aligned)
put_dec_w:
        push hl
        push de
        push bc
        ld b,a
put_dec_go:
        ex de,hl
        ld hl,-6
        add hl,sp
        ld sp,hl
        ex de,hl                        ; HL = value, DE = buffer
        push bc                         ; B = width (utoa uses BC)
        call utoa                       ; HL = text, B = length
        pop de
        ld a,d
        sub b
        jr c,.nopad
        jr z,.nopad
        ld b,a
.pad    ld a,' '
        call putc
        djnz .pad
.nopad  call puts
        ld hl,6
        add hl,sp
        ld sp,hl
        pop bc
        pop de
        pop hl
        ret

; put_hex8 - A -> two hex digits on stdout
put_hex8:
        push af
        rrca
        rrca
        rrca
        rrca
        call .nib
        pop af
.nib    and 15
        add a,'0'
        cp '9'+1
        jr c,.out
        add a,7
.out    jp putc

; perror - HL = prefix, A = errno: "prefix: message" on stderr. The program
; is marked as having failed (see proc_ret).
perror:
        ld (iy+UY_ERRNO),1
        push af
        call eputs
        ld hl,str_colon
        call eputs
        pop af
        ld c,a
        ld hl,-40
        add hl,sp
        ld sp,hl
        push hl
        ld a,SI_STRERR
        SYS NR_SYSINFO
        pop hl
        call eputs
        ld hl,40
        add hl,sp
        ld sp,hl
        ld hl,str_nl
        jp eputs
str_colon:
        db ": ",0
str_nl: db 10,0

;-----------------------------------------------------------------------------
; db_lookup - find a line in a colon separated text database.
;   HL = path, DE = 128 byte buffer, A = field number to match, BC = key
;   out: CF=0, HL = buffer holding the line, fields NUL separated
;        CF=1 not found (A = errno of the open, or 0)
;-----------------------------------------------------------------------------
db_lookup:
        push ix
        push bc                         ; +2,+3 key
        push de                         ; +0,+1 buffer   (then IX frame below)
        ld ix,0
        add ix,sp
        push af                         ; -1 field (A)
        ld bc,0
        push bc                         ; -4,-3 file position
        push bc                         ; -6 fd (low byte)
        ld b,O_RDONLY
        SYS NR_OPEN
        jr c,.fail
        ld (ix-6),a
.next   ld a,(ix-6)
        ld l,(ix-4)
        ld h,(ix-3)
        ld de,0
        SYS NR_SEEK
        ld a,(ix-6)
        ld l,(ix+0)
        ld h,(ix+1)
        ld bc,119
        SYS NR_READ
        jr c,.nf
        ld a,b
        or c
        jr z,.nf
        ld l,(ix+0)
        ld h,(ix+1)
        push hl
        add hl,bc
        ld (hl),0
        pop hl
        ld bc,0
.scan   ld a,(hl)
        or a
        jr z,.eol0
        inc bc
        cp 10
        jr z,.eol
        cp ':'
        jr nz,.nx
        ld (hl),0
.nx     inc hl
        jr .scan
.eol    ld (hl),0
.eol0   ld l,(ix-4)
        ld h,(ix-3)
        add hl,bc
        ld (ix-4),l
        ld (ix-3),h
        ld l,(ix+0)
        ld h,(ix+1)
        ld a,(ix-1)
        call field_n
        ld e,(ix+2)
        ld d,(ix+3)
        call strcmp
        jr nz,.next
        ld a,(ix-6)
        SYS NR_CLOSE
        ld l,(ix+0)
        ld h,(ix+1)
        or a
        jr .out
.nf     ld a,(ix-6)
        SYS NR_CLOSE
        xor a
.fail   scf
.out    pop bc                          ; drop the frame without touching CF
        pop bc
        pop bc
        pop de
        pop bc
        pop ix
        ret

; getpwuid - HL = uid, DE = 128 byte buffer -> CF=0 HL = line fields
;            (name, x, uid, gid, gecos, home, shell)
; The last 8 bytes of the buffer hold the search key; lines use the rest.
getpwuid:
        ld a,2
        ld bc,path_passwd
        jr db_bynum
; getgrgid - HL = gid, DE = buffer -> fields (name, x, gid, members)
getgrgid:
        ld a,2
        ld bc,path_group
db_bynum:
        push bc                         ; path
        push af                         ; field
        push de                         ; buffer
        ex de,hl
        ld bc,120
        add hl,bc
        ex de,hl                        ; HL = number, DE = buffer+120
        call utoa
        ld b,h
        ld c,l                          ; BC = key text
        pop de
        pop af
        pop hl
        jp db_lookup
getpwnam:                               ; HL = name, DE = buffer
        ld b,h
        ld c,l
        ld hl,path_passwd
        xor a
        jp db_lookup
getgrnam:
        ld b,h
        ld c,l
        ld hl,path_group
        xor a
        jp db_lookup
path_passwd:
        db "/etc/passwd",0
path_group:
        db "/etc/group",0

; uid_name / gid_name - HL = id, DE = 128 byte buffer
; out: HL = the name, or the decimal number when the id is unknown
uid_name:
        push hl
        push de
        call getpwuid
        jr id_name
gid_name:
        push hl
        push de
        call getgrgid
id_name:
        jr c,.num
        pop de
        pop de
        ret
.num    pop hl                          ; buffer
        ld bc,120
        add hl,bc
        ex de,hl
        pop hl                          ; id
        jp utoa

; puts_pad - HL = string, A = field width (left aligned, space padded)
puts_pad:
        push af
        call strlen
        push bc
        call puts
        pop bc
        pop af
        sub c
        ret c
        ret z
        ld b,a
.sp     ld a,' '
        call putc
        djnz .sp
        ret

;-----------------------------------------------------------------------------
; Part 3 - kernel console and log (kernel mode only)
;-----------------------------------------------------------------------------
; kputs - HL = string in LOW/HIGH. Appends to the kernel log and, while the
; boot console is on, prints on tty1.
kputs:
        call strlen
        ld a,b
        or c
        ret z
        push hl
        push bc
        call klog_write
        pop bc
        pop hl
        ld a,(kcon_on)
        or a
        ret z
        push ix
        xor a
        call term_ix
        call term_out
        pop ix
        ret

; kputs_inline - text follows the CALL; it may live in a code bank, so it is
; copied to kernel memory before any other bank gets mapped.
kputs_inline:
        pop hl
        ld de,kbuf
.copy   ld a,(hl)
        ld (de),a
        inc hl
        inc de
        or a
        jr nz,.copy
        push hl
        ld hl,kbuf
        jr kputs

; kput_dec - HL = value
kput_dec:
        ld de,knum
        call utoa
        jr kputs

; kput_hex8 - A = value
kput_hex8:
        ld hl,knum
        push af
        rrca
        rrca
        rrca
        rrca
        call .nib
        pop af
        call .nib
        ld (hl),0
        ld hl,knum
        jr kputs
.nib    and 15
        add a,'0'
        cp '9'+1
        jr c,.st
        add a,7
.st     ld (hl),a
        inc hl
        ret

; klog_write - append BC bytes at HL to the kernel log (two pages, no wrap:
; once full the oldest half is dropped)
klog_write:
        ld a,(klog_page+1)
        or a
        jr nz,.have
        ld a,(klog_page)
        or a
        ret z                           ; no log yet (very early boot)
.have   push hl
        push bc
        ld hl,(klog_len)
        add hl,bc
        ld a,h
        cp 2
        jr c,.fits
        call klog_halve
.fits   ld hl,(klog_page)
        call pg_enter
        ld hl,(klog_page)
        ld a,l
        add a,WIN_BASE >> 8
        ld h,a
        ld l,0
        ld de,(klog_len)
        add hl,de
        ex de,hl                        ; DE = write address
        pop bc
        pop hl
        push bc
        ldir
        pop bc
        ld hl,(klog_len)
        add hl,bc
        ld (klog_len),hl
        jp pg_leave
klog_halve:
        ld hl,(klog_page)
        call pg_enter
        ld hl,(klog_page)
        ld a,l
        add a,WIN_BASE >> 8
        ld d,a
        ld e,0
        ld h,a
        inc h
        ld l,e
        ld bc,256
        ldir
        ld hl,(klog_len)
        dec h
        ld (klog_len),hl
        jp pg_leave
