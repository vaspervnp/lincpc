;=============================================================================
; LinCPC kernel bank 2 - what only the boot runs: the probes of the hardware,
; the clock asked for or read, bank 1's boot messages. It is the end of the
; bank, behind its data: kmain gives its whole pages to the pool before init
; starts (K2_STAY, k1/init.asm). Nothing here may be called after that.
;=============================================================================

; k2_init - called once from kinit (interrupts off)
k2_init:
        ld hl,k2_bss
        ld de,k2_bss+1
        ld bc,k2_bss_end-k2_bss-1
        ld (hl),0
        ldir
        ld a,#FF
        ld (wm_drag),a
        ld a,40
        ld (ptr_x),a
        ld a,12
        ld (ptr_y),a
        call rtc_probe
        ld (hw_sf2),a
        or a
        jr z,.nosf2
        ld (mouse_on),a                 ; the board's PS/2 mouse
        KMSG "sf2: SYMBiFACE II found (RTC #FD14/#FD15, PS/2 mouse #FD10)\n"
        jr .m4
.nosf2  KMSG "sf2: no SYMBiFACE II\n"
.m4     call m4_probe
        ld a,(hw_m4)
        or a
        jr z,.nom4
        KMSG "m4: M4 Board ROM in slot "
        ld a,(hw_m4)
        dec a
        ld l,a
        ld h,0
        call kput_dec
        KMSG ", SD storage and TCP/IP sockets available\n"
        ld a,1
        ld (net_up),a
        ret
.nom4   KMSG "m4: no M4 Board\n"
        ret


; rtc_probe - A = 1 if a DS1288x answers: status D reads #80 and a battery
; RAM cell keeps two different test patterns (it is restored afterwards).
rtc_probe:
        ld a,13
        call rtc_reg
        cp #80
        jr nz,.no
        ld a,#3F
        call rtc_reg
        ld d,a                          ; original contents
        ld e,#A5
        ld a,#3F
        call rtc_put
        ld a,#3F
        call rtc_reg
        cp #A5
        jr nz,.no
        ld e,#5A
        ld a,#3F
        call rtc_put
        ld a,#3F
        call rtc_reg
        cp #5A
        jr nz,.no
        ld e,d
        ld a,#3F
        call rtc_put
        ld a,1
        ret
.no     xor a
        ret


; parse_date - HL = "dd/MM/yyyy" -> pd_*. CF=1 on a format error.
parse_date:
        call num2
        ret c
        ld (pd_day),a
        ld a,(hl)
        cp '/'
        jp nz,bad
        inc hl
        call num2
        ret c
        ld (pd_mon),a
        ld a,(hl)
        cp '/'
        jp nz,bad
        inc hl
        call atoi
        ret c
        ld (pd_year),de
        jr line_end
; parse_time - HL = "HH:MM" or "HH:MM:SS" -> pt_*. CF=1 on a format error.
parse_time:
        xor a
        ld (pt_sec),a
        call num2
        ret c
        ld (pt_hour),a
        ld a,(hl)
        cp ':'
        jp nz,bad
        inc hl
        call num2
        ret c
        ld (pt_min),a
        ld a,(hl)
        cp ':'
        jr nz,line_end
        inc hl
        call num2
        ret c
        ld (pt_sec),a
line_end:
        ld a,(hl)                       ; only blanks may follow
        cp ' '
        jr nz,.e
        inc hl
        jr line_end
.e      or a
        ret z
        cp 10
        ret z
        scf
        ret

; kgetline - read one line from the boot console into kpath2
kgetline:
        xor a
        call term_ix
        ld hl,kpath2
        ld bc,PATHMAX-2
        call tty_read
        ld hl,kpath2
        add hl,bc
        ld (hl),0
        ld hl,kpath2
        ret

;-----------------------------------------------------------------------------
; boot_clock - runs in PID 1 before init starts.
; With a SYMBiFACE II the RTC supplies date and time. Without one (or if
; its date is unusable) the operator must enter them; a date before
; 11/12/2026 is refused and asked again.
;-----------------------------------------------------------------------------
boot_clock:
        ld a,(hw_sf2)
        or a
        jp z,.ask
        call rtc_read
        call date_valid
        jr c,.rtcbad
        call date_min
        jr c,.rtcbad
        call time_valid
        jr c,.rtcbad
        call clock_load
        ld a,1
        ld (clk_src),a
        KMSG "rtc: date and time from the SYMBiFACE II RTC: "
        jp clock_show
.rtcbad KMSG "rtc: the SYMBiFACE II RTC has no date (before 11/12/2026)\n"
        jr .askd
.ask    KMSG "rtc: no clock - set the date and time\n"
.askd   KMSG "Enter the current date (dd/MM/yyyy): "
        call kgetline
        call parse_date
        jr c,.dfmt
        call date_valid
        jr c,.dfmt
        call date_min
        jp nc,.askt
        KMSG "Date rejected: the earliest is 11/12/2026.\n"
        jp .askd
.dfmt   KMSG "Invalid date: dd/MM/yyyy, as 11/12/2026.\n"
        jp .askd
.askt   KMSG "Enter the current time (HH:MM or HH:MM:SS): "
        call kgetline
        call parse_time
        jr c,.tfmt
        call time_valid
        jr nc,.set
.tfmt   KMSG "Invalid time: HH:MM or HH:MM:SS (24 hours).\n"
        jr .askt
.set    call clock_load
        ld a,2
        ld (clk_src),a
        ld a,(hw_sf2)
        or a
        call nz,rtc_write
        KMSG "clock: set to "
        jp clock_show


;-----------------------------------------------------------------------------
; m4_probe - look for the M4 ROM ("M4 BOARD") in upper ROM slots 1-31.
; Sets hw_m4 (slot + 1), m4_resp and m4_sock, and leaves the slot selected.
;-----------------------------------------------------------------------------
m4_probe:
        xor a
        ld (hw_m4),a
        ld d,1
.rom    ld bc,#DF00
        out (c),d
        ld bc,#7F00+GA_M2_UROM
        out (c),c
        ld hl,(#C004)                   ; name table of this ROM
        ld a,h
        cp #C0
        jr c,.next
        push de
        ld de,m4_name
        ld b,8
.cmp    ld a,(de)
        cp (hl)
        jr nz,.diff
        inc hl
        inc de
        djnz .cmp
.diff   pop de
        jr nz,.next
        ld hl,(#FF02)
        ld (m4_resp),hl
        ld hl,(#FF06)
        ld (m4_sock),hl
        ld a,d
        inc a
        ld (hw_m4),a
        jr .done
.next   inc d
        ld a,d
        cp 32
        jr c,.rom
.done   ld bc,#7F00+GA_M2_ROMOFF
        out (c),c
        ld a,(hw_m4)
        or a
        ret z
        dec a
        ld bc,#DF00
        out (c),a
        ret
m4_name:
        db "M4 BOAR",'D'+#80


;-----------------------------------------------------------------------------
; k2_msg - A = number: that line of the kernel log. Bank 1's longer boot
; messages are kept here, where there is room.
;-----------------------------------------------------------------------------
k2_msg: ld hl,k2_msgs
        or a
        jr z,.put
        ld b,a
.skip   ld a,(hl)
        inc hl
        or a
        jr nz,.skip
        djnz .skip
.put    ld de,kbuf                      ; (kputs wants it below the window)
        push de
        call strcpy
        pop hl
        jp kputs
k2_msgs:
        db "LinCPC 0.9 (Z80) - preemptive multi-user kernel for the Amstrad CPC\nconsole: Mode 2, 80x25, tty1-tty6, 4 desktops\n",0
        db "init: starting /sbin/init\n",0
        db "vfs: root ramfs ready; devfs, procfs, binfs and tmpfs mounted\n",0
        db "vfs: root file system restored from LINCPC.SAV\n",0
        db "vfs: the saved system is larger than memory: swap file started\n",0
        db "vfs: a damaged LINCPC.SAV or LINCPC.NEW was ignored\n",0
