;=============================================================================
; LinCPC kernel bank 2 - wall clock, SYMBiFACE II real-time clock,
; boot-time date/time prompt
;
; SYMBiFACE II RTC = Dallas DS12887/DS12885: register select at #FD15,
; data at #FD14.  0 sec, 2 min, 4 hour, 7 day, 8 month, 9 year (00-99),
; 10 = status A (bit 7 update in progress), 11 = status B (bit 7 SET,
; bit 2 binary/BCD, bit 1 24h/12h), 13 = status D (bit 7 valid RAM+time),
; 14-127 battery backed RAM.
;=============================================================================

MIN_YEAR        equ 2026        ; earliest date accepted: 11/12/2026
MIN_MONTH       equ 12
MIN_DAY         equ 11

RTC_SEL         equ #FD15
RTC_DATA        equ #FD14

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
        KMSG "sf2: SYMBiFACE II found (RTC at #FD14/#FD15, PS/2 mouse at #FD10)\n"
        jr .m4
.nosf2  KMSG "sf2: SYMBiFACE II not found\n"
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
.nom4   KMSG "m4: M4 Board not found (no SD storage, no network)\n"
        ret

; rtc_reg - A = register -> A = value
rtc_reg:
        ld bc,RTC_SEL
        out (c),a
        ld bc,RTC_DATA
        in a,(c)
        ret
; rtc_put - A = register, E = value
rtc_put:
        ld bc,RTC_SEL
        out (c),a
        ld bc,RTC_DATA
        out (c),e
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

; rtc_val - A = time register -> A = binary value (handles BCD mode)
rtc_val:
        call rtc_reg
        ld e,a
        ld a,(rtc_b)
        bit 2,a
        ld a,e
        ret nz                          ; binary mode
        and #F0
        rrca
        rrca
        rrca
        rrca
        ld d,a
        add a,a
        add a,a
        add a,d
        add a,a                         ; tens * 10
        ld d,a
        ld a,e
        and #0F
        add a,d
        ret

; rtc_read - read the RTC into pd_* (date) and pt_* (time)
rtc_read:
        ld b,0                          ; wait out an update cycle
.uip    push bc
        ld a,10
        call rtc_reg
        pop bc
        bit 7,a
        jr z,.go
        djnz .uip
.go     ld a,11
        call rtc_reg
        ld (rtc_b),a
        xor a
        call rtc_val
        ld (pt_sec),a
        ld a,2
        call rtc_val
        ld (pt_min),a
        ld a,4
        call rtc_reg                    ; hours: 12h mode keeps PM in bit 7
        ld e,a
        ld a,(rtc_b)
        bit 1,a
        jr nz,.h24
        ld a,e
        and #80
        ld (rtc_pm),a
        ld a,4
        call rtc_val12
        jr .hset
.h24    ld a,4
        call rtc_val
.hset   ld (pt_hour),a
        ld a,7
        call rtc_val
        ld (pd_day),a
        ld a,8
        call rtc_val
        ld (pd_mon),a
        ld a,9
        call rtc_val
        ld l,a
        ld h,0
        ld de,2000
        cp 80
        jr c,.y20
        ld de,1900
.y20    add hl,de
        ld (pd_year),hl
        ret
; 12 hour mode: 12 AM = 0, 12 PM = 12
rtc_val12:
        call rtc_reg
        and #7F
        ld e,a
        ld a,(rtc_b)
        bit 2,a
        ld a,e
        jr nz,.bin
        and #F0
        rrca
        rrca
        rrca
        rrca
        ld d,a
        add a,a
        add a,a
        add a,d
        add a,a
        ld d,a
        ld a,e
        and #0F
        add a,d
.bin    cp 12
        jr nz,.n12
        xor a
.n12    ld e,a
        ld a,(rtc_pm)
        or a
        ld a,e
        ret z
        add a,12
        ret

; rtc_write - store the kernel clock in the RTC (binary, 24 hour mode)
rtc_write:
        ld e,#86                        ; SET + binary + 24h: freeze, then load
        ld a,11
        call rtc_put
        ld a,(clk_sec)
        ld e,a
        xor a
        call rtc_put
        ld a,(clk_min)
        ld e,a
        ld a,2
        call rtc_put
        ld a,(clk_hour)
        ld e,a
        ld a,4
        call rtc_put
        ld a,(clk_day)
        ld e,a
        ld a,7
        call rtc_put
        ld a,(clk_month)
        ld e,a
        ld a,8
        call rtc_put
        ld hl,(clk_year)
        ld de,-2000
        add hl,de
        ld e,l
        ld a,9
        call rtc_put
        ld e,#06                        ; release SET: the clock runs from it
        ld a,11
        jp rtc_put

; days_in - A = month, HL = year -> A = days in that month
days_in:
        cp 2
        jr nz,.tab
        ld a,l
        and 3
        ld a,29
        ret z                           ; 2000-2099: every 4th year is leap
        dec a
        ret
.tab    push hl
        ld e,a
        ld d,0
        ld hl,month_days-1
        add hl,de
        ld a,(hl)
        pop hl
        ret
month_days:
        db 31,28,31,30,31,30,31,31,30,31,30,31

; date_valid - pd_* is a real calendar date. CF=1 if not.
date_valid:
        ld a,(pd_mon)
        or a
        jr z,bad
        cp 13
        jr nc,bad
        ld hl,(pd_year)
        ld de,-1980
        add hl,de
        jr nc,bad                       ; before 1980
        ld hl,(pd_year)
        ld de,-2100
        add hl,de
        jr c,bad                        ; after 2099
        ld hl,(pd_year)
        ld a,(pd_mon)
        call days_in
        ld e,a
        ld a,(pd_day)
        or a
        jr z,bad
        dec a
        cp e
        ccf
        ret
bad:    scf
        ret

; date_min - CF=1 if pd_* is earlier than 11/12/2026
date_min:
        ld hl,(pd_year)
        ld de,-MIN_YEAR
        add hl,de
        jr nc,bad                       ; year < 2026
        ld a,h
        or l
        ret nz                          ; a later year (CF = 0)
        ld a,(pd_mon)
        cp MIN_MONTH
        ret c
        ret nz
        ld a,(pd_day)
        cp MIN_DAY
        ret

; time_valid - pt_* is a real time of day. CF=1 if not.
time_valid:
        ld a,(pt_hour)
        cp 24
        ccf
        ret c
        ld a,(pt_min)
        cp 60
        ccf
        ret c
        ld a,(pt_sec)
        cp 60
        ccf
        ret

; clock_load - copy pd_*/pt_* into the kernel clock
clock_load:
        di
        ld hl,(pd_year)
        ld (clk_year),hl
        ld a,(pd_mon)
        ld (clk_month),a
        ld a,(pd_day)
        ld (clk_day),a
        ld a,(pt_hour)
        ld (clk_hour),a
        ld a,(pt_min)
        ld (clk_min),a
        ld a,(pt_sec)
        ld (clk_sec),a
        ei
        ld a,1
        ld (status_dirty),a
        ret

; num2 - parse a number that fits a byte. HL = text -> A = value, HL after.
; CF=1 if there is no digit or the value is above 255.
num2:   call atoi
        ret c
        ld a,d
        or a
        scf
        ret nz
        ld a,e
        or a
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
        KMSG "rtc: date and time read from the SYMBiFACE II RTC: "
        jp clock_show
.rtcbad KMSG "rtc: the SYMBiFACE II RTC holds no usable date (before 11/12/2026)\n"
        jr .askd
.ask    KMSG "rtc: no real-time clock - please set the date and time\n"
.askd   KMSG "Enter the current date (dd/MM/yyyy): "
        call kgetline
        call parse_date
        jr c,.dfmt
        call date_valid
        jr c,.dfmt
        call date_min
        jp nc,.askt
        KMSG "Date rejected: the earliest date LinCPC accepts is 11/12/2026.\n"
        jp .askd
.dfmt   KMSG "Invalid date. Use dd/MM/yyyy, for example 11/12/2026.\n"
        jp .askd
.askt   KMSG "Enter the current time (HH:MM or HH:MM:SS): "
        call kgetline
        call parse_time
        jr c,.tfmt
        call time_valid
        jr nc,.set
.tfmt   KMSG "Invalid time. Use HH:MM or HH:MM:SS (24 hour clock).\n"
        jr .askt
.set    call clock_load
        ld a,2
        ld (clk_src),a
        ld a,(hw_sf2)
        or a
        call nz,rtc_write
        KMSG "clock: set to "
; clock_show - log the kernel clock as dd/MM/yyyy HH:MM:SS
clock_show:
        ld hl,kbuf
        call fmt_date
        ld (hl),' '
        inc hl
        call fmt_time
        ld (hl),10
        inc hl
        ld (hl),0
        ld hl,kbuf
        jp kputs

; fmt_date - write "dd/MM/yyyy" at HL from the kernel clock. HL -> after.
fmt_date:
        ld a,(clk_day)
        call fmt2
        ld (hl),'/'
        inc hl
        ld a,(clk_month)
        call fmt2
        ld (hl),'/'
        inc hl
        push hl
        ld hl,(clk_year)
        ld de,knum
        call utoa
        pop de
        call strcpy
        ex de,hl
        ret
; fmt_time - write "HH:MM:SS" at HL. HL -> after.
fmt_time:
        call fmt_hm
        ld (hl),':'
        inc hl
        ld a,(clk_sec)
        jr fmt2
; fmt_hm - write "HH:MM" at HL. HL -> after.
fmt_hm: ld a,(clk_hour)
        call fmt2
        ld (hl),':'
        inc hl
        ld a,(clk_min)
; fmt2 - write A as two decimal digits at HL
fmt2:   ld (hl),'0'-1
.tens   inc (hl)
        sub 10
        jr nc,.tens
        add a,10+'0'
        inc hl
        ld (hl),a
        inc hl
        ret

;-----------------------------------------------------------------------------
; clock_second - bottom half, once per second: advance the wall clock
;-----------------------------------------------------------------------------
clock_second:
        call fd_second                  ; the floppy motor's idle timer
        ld hl,(uptime_sec)
        inc hl
        ld (uptime_sec),hl
        ld hl,clk_sec
        inc (hl)
        ld a,(hl)
        cp 60
        ret c
        ld (hl),0
        ld hl,clk_min
        inc (hl)
        ld a,(hl)
        cp 60
        ret c
        ld (hl),0
        ld hl,clk_hour
        inc (hl)
        ld a,(hl)
        cp 24
        ret c
        ld (hl),0
        ld hl,(clk_year)
        ld a,(clk_month)
        call days_in
        ld e,a
        ld hl,clk_day
        ld a,(hl)
        cp e
        jr nc,.month
        inc (hl)
        ret
.month  ld (hl),1
        ld hl,clk_month
        inc (hl)
        ld a,(hl)
        cp 13
        ret c
        ld (hl),1
        ld hl,(clk_year)
        inc hl
        ld (clk_year),hl
        ret

; clock_set - stime(): kpath2 = year(2) month day hour min sec.
; The same rule as at boot applies: nothing before 11/12/2026.
clock_set:
        ld hl,(kpath2)
        ld (pd_year),hl
        ld a,(kpath2+2)
        ld (pd_mon),a
        ld a,(kpath2+3)
        ld (pd_day),a
        ld a,(kpath2+4)
        ld (pt_hour),a
        ld a,(kpath2+5)
        ld (pt_min),a
        ld a,(kpath2+6)
        ld (pt_sec),a
        call date_valid
        jr c,.inval
        call date_min
        jr c,.inval
        call time_valid
        jr c,.inval
        call clock_load
        ld a,(hw_sf2)
        or a
        call nz,rtc_write
        xor a
        ret
.inval  ld a,EINVAL
        scf
        ret
