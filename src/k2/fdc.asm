;=============================================================================
; LinCPC kernel bank 2 - floppy disc drive A: the uPD765 controller and a
; one sector cache
;
; Ports: #FA7E motor, #FB7E main status register, #FB7F data register.
; The controller has no DMA on the CPC: every byte of a sector is handed
; over by polling within 27 microseconds, so a transfer runs with interrupts
; off. The time that takes is measured by counting the passes of the loop
; that waits for the sector to come round, and the kernel's clock is
; advanced by it afterwards (tick_skip).
;
; Nothing here sleeps: the kernel is not preemptible, and its file system
; code keeps its state in static variables, so a disc operation holds the
; whole system for as long as it lasts - spin-up, seeks and all.
;
; Formats: DATA (sectors #C1-#C9, no reserved tracks) and SYSTEM / VENDOR
; (#41-#49, two reserved tracks); 40 tracks, 9 sectors of 512 bytes, one
; side. A logical sector number counts from the first sector after the
; reserved tracks.
;=============================================================================
FD_MOTOR        equ #FA7E
FD_MSR          equ #FB7E
FD_SPT          equ 9
FD_IDLE         equ 3                   ; seconds the motor runs on after use
FD_JIFFY        equ 1818                ; passes of a waiting loop in 20 ms
FD_SECT         equ 1545                ; and in the 17 ms a sector takes

; fd_wait - A = jiffies to wait (interrupts on, nothing else runs)
fd_wait:
        push hl
        ld l,a
.next   ld a,(jiffies)
        ld h,a
.same   ld a,(jiffies)
        cp h
        jr z,.same
        dec l
        jr nz,.next
        pop hl
        ret

; fd_spin - start the motor if it is off, and keep it on
fd_spin:
        ld hl,fd_timer
        ld a,(hl)
        ld (hl),FD_IDLE+1
        or a
        ret nz
        ld bc,FD_MOTOR
        ld a,1
        out (c),a
        ld a,HZ                         ; one second to reach speed
        jp fd_wait

; fd_second - once a second: stop the motor when the drive has been idle
fd_second:
        ld hl,fd_timer
        ld a,(hl)
        or a
        ret z
        dec (hl)
        ret nz
        ld bc,FD_MOTOR
        xor a
        out (c),a
        ret

; fd_out - send a command or parameter byte A. CF=1 if the controller does
; not take it. Keeps HL, DE.
fd_out: push bc
        push de
        ld d,a
        ld bc,FD_MSR
        ld e,0
.wait   in a,(c)
        add a,a                         ; RQM -> carry, DIO -> sign
        jr c,.ready
        dec e
        jr nz,.wait
.fail   pop de
        pop bc
        scf
        ret
.ready  jp m,.fail                      ; it wants to be read: out of step
        inc c
        out (c),d
        pop de
        pop bc
        or a
        ret

; fd_in - A = next result byte. CF=1 if there is none. Keeps HL, DE.
fd_in:  push bc
        push de
        ld bc,FD_MSR
        ld e,0
.wait   in a,(c)
        cp #C0                          ; RQM and DIO
        jr nc,.ready
        dec e
        jr nz,.wait
        pop de
        pop bc
        scf
        ret
.ready  inc c
        in a,(c)
        pop de
        pop bc
        or a
        ret

; fd_res7 - the seven result bytes of a read, write or read ID -> fd_res
fd_res7:
        ld hl,fd_res
        ld b,7
.next   call fd_in
        ret c
        ld (hl),a
        inc hl
        djnz .next
        or a
        ret

; fd_seekend - wait until a seek or recalibrate has finished.
; out: CF=1 if the drive did not get there
fd_seekend:
        ld b,150                        ; three seconds at most
.poll   ld a,1
        call fd_wait
        ld a,#08                        ; sense interrupt status
        call fd_out
        jr c,.fail
        call fd_in
        jr c,.fail
        ld c,a                          ; ST0, or #80: nothing to report
        cp #80
        jr z,.again
        call fd_in                      ; present cylinder
        bit 5,c
        jr nz,.done
        ld a,c
        and #C0                         ; given up (drive not ready)
        jr nz,.fail
.again  djnz .poll
.fail   scf
        ret
.done   ld a,c
        and #C0                         ; normal termination?
        ret z
        scf
        ret

; fd_recal - head to track 0
fd_recal:
        ld a,#FF
        ld (fd_track),a
        ld a,#07
        call fd_out
        ret c
        xor a
        call fd_out
        ret c
        call fd_seekend
        ret c
        xor a
        ld (fd_track),a
        ret

; fd_seek - head to track A. CF=1 on failure
fd_seek:
        ld (fd_want),a
        ld a,(fd_track)
        inc a
        jr nz,.known
        call fd_recal                   ; position unknown: find track 0 first
        ret c
.known  ld a,(fd_want)
        ld hl,fd_track
        cp (hl)
        ret z
        ld a,#0F
        call fd_out
        ret c
        xor a
        call fd_out
        ret c
        ld a,(fd_want)
        call fd_out
        ret c
        call fd_seekend
        ld a,#FF
        jr c,.set
        ld a,(fd_want)
.set    ld (fd_track),a
        ret

; fd_login - spin the disc up and find out what it is.
; out: fd_base, fd_off, fd_blocks. CF=1 A=errno: ENODEV no controller,
; ENXIO no disc in the drive, EINVAL a format that is not DATA or SYSTEM
fd_login:
        ld bc,FD_MSR
        in a,(c)
        and #F0
        cp #80                          ; idle and ready for a command?
        jr z,.there
        in a,(c)                        ; a result left unread: take it
        cp #C0
        jr c,.nodev
        ld b,8
.drain  call fd_in
        djnz .drain
        ld bc,FD_MSR
        in a,(c)
        and #F0
        cp #80
        jr z,.there
.nodev  ld a,ENODEV
        scf
        ret
.there  call fd_spin
        ld a,#03                        ; specify: step rate and head timing
        call fd_out                     ; as AMSDOS sets them, no DMA
        ld a,#A1
        call fd_out
        ld a,#03
        call fd_out
        call fd_recal
        jr c,.nodisc
        ld hl,#FFFF
        ld (fd_cur),hl
        xor a
        ld (fd_dirty),a
        ld a,#4A                        ; read ID: whichever sector comes by
        call fd_out
        xor a
        call fd_out
        ld bc,FD_MSR
        ld de,0
.wait   in a,(c)
        cp #C0
        jr nc,.result
        dec de
        ld a,d
        or e
        jr nz,.wait
        jr .nodisc
.result call fd_res7
        jr c,.nodisc
        ld a,(fd_res)
        and #C8                         ; abnormal end, or drive not ready
        jr nz,.nodisc
        ld a,(fd_res+5)                 ; the sector's ID tells the format
        and #C0
        cp #C0
        jr z,.data
        cp #40
        jr z,.system
        ld a,EINVAL
        scf
        ret
.data   ld hl,#00C1                     ; no reserved tracks, sectors from #C1
        ld a,180
        jr .set
.system ld hl,#0241                     ; two reserved tracks, sectors from #41
        ld a,171
.set    ld (fd_blocks),a
        ld a,l
        ld (fd_base),a
        ld a,h
        ld (fd_off),a
        or a
        ret
.nodisc ld a,ENXIO
        scf
        ret

; fd_locate - HL = logical sector -> fd_trk, fd_sid
fd_locate:
        ld a,(fd_off)
        ld c,a
        ld de,-FD_SPT
.div    ld a,h
        or a
        jr nz,.sub
        ld a,l
        cp FD_SPT
        jr c,.done
.sub    add hl,de
        inc c
        jr .div
.done   ld a,(fd_base)
        add a,l
        ld (fd_sid),a
        ld a,c
        ld (fd_trk),a
        ret

; fd_xfer - A = #46 read or #45 write: sector fd_trk / fd_sid <-> fd_buf.
; Tried three times, with a recalibrate in between.
; CF=1 A=errno (EROFS: the disc is write protected)
fd_xfer:
        ld (fd_cmd),a
        ld a,3
        ld (fd_tries),a
.try    call fd_spin
        ld a,(fd_trk)
        call fd_seek
        jp c,.bad
        di
        ld de,0                         ; passes of the wait for the sector
        ld a,(fd_cmd)
        call fd_out
        xor a                           ; drive A, head 0
        call fd_out
        ld a,(fd_trk)
        call fd_out
        xor a
        call fd_out
        ld a,(fd_sid)
        call fd_out
        ld a,2                          ; 512 bytes
        call fd_out
        ld a,(fd_sid)                   ; last sector: this one
        call fd_out
        ld a,#2A
        call fd_out
        ld a,#FF
        call fd_out
        jr c,.sent
        ld hl,fd_buf
        ld a,(fd_cmd)
        cp #45
        jr z,.write
        ld bc,2                         ; 2 x 256 bytes
.rfirst inc de                          ; 11 microseconds a pass
        ld a,FD_MSR >> 8
        in a,(FD_MSR & #FF)             ; (IN A,(n) leaves the flags alone)
        or a
        jp p,.rfirst
        jr .rgot
.rwait  ld a,FD_MSR >> 8
        in a,(FD_MSR & #FF)
        or a
        jp p,.rwait
.rgot   and #20                         ; still in the execution phase?
        jr z,.sent
        ld a,FD_MSR >> 8
        in a,((FD_MSR & #FF)+1)
        ld (hl),a
        inc hl
        djnz .rwait
        dec c
        jr nz,.rwait
.rdrain ld a,FD_MSR >> 8                ; more than a sector: let it pass
        in a,(FD_MSR & #FF)
        or a
        jp p,.rdrain
        and #20
        jr z,.sent
        ld a,FD_MSR >> 8
        in a,((FD_MSR & #FF)+1)
        jr .rdrain
.write  ld bc,FD_MSR
.wfirst inc de                          ; (as long a pass as .rfirst)
        nop
        nop
        in a,(c)
        jp p,.wfirst
        jr .wgot
.wwait  in a,(c)
        jp p,.wwait
.wgot   and #20
        jr z,.sent
        inc c
        ld a,(hl)
        out (c),a
        dec c
        inc hl
        jp .wwait
.sent   push de
        call fd_res7
        pop de
        ld hl,(fd_frac)                 ; time with interrupts off, in passes
        add hl,de                       ; of the waiting loop (11 us): the
        jr c,.long                      ; wait, the transfer itself (17 ms),
        ld de,FD_SECT                   ; and what was left over last time
        add hl,de
        jr nc,.time
.long   ld hl,#FFFF
.time   xor a
        ld bc,-FD_JIFFY
.div    add hl,bc
        jr nc,.rem
        inc a
        jr .div
.rem    ld bc,FD_JIFFY
        add hl,bc
        ld (fd_frac),hl
        call tick_skip
        ei
        ld a,(fd_res)
        and #08                         ; drive not ready
        jr nz,.bad
        ld a,(fd_res+1)                 ; ST1: missing mark, not writable, no
        and #37                         ; data, overrun, data error
        jr nz,.bad
        ld a,(fd_res+2)                 ; ST2: missing or bad data field
        and #21
        ret z
.bad    ei
        ld hl,fd_tries
        dec (hl)
        jr z,.fail
        call fd_recal
        jp .try
.fail   ld a,(fd_res+1)
        and 2
        ld a,EROFS
        scf
        ret nz
        ld a,EIO
        ret

; fd_flush - write the cached sector back if it was changed
fd_flush:
        ld a,(fd_dirty)
        or a
        ret z
        ld hl,(fd_cur)
        call fd_locate
        ld a,#45
        call fd_xfer
        ret c
        xor a
        ld (fd_dirty),a
        ret

; fd_get - HL = logical sector: bring it into fd_buf. CF=1 A=errno
fd_get: ld de,(fd_cur)
        ld a,h
        cp d
        jr nz,.load
        ld a,l
        cp e
        ret z
.load   push hl
        call fd_flush
        pop hl
        ret c
        push hl
        call fd_locate
        ld a,#46
        call fd_xfer
        pop hl
        jr c,.fail
        ld (fd_cur),hl
        ret
.fail   ld hl,#FFFF
        ld (fd_cur),hl
        ret

; fd_new - HL = logical sector that will be written from its start: fd_buf
; becomes that sector, filled with #1A (CP/M's end of file padding)
fd_new: push hl
        call fd_flush
        pop hl
        ret c
        ld (fd_cur),hl
        ld hl,fd_buf
        ld bc,512
.fill   ld (hl),#1A
        inc hl
        dec bc
        ld a,b
        or c
        jr nz,.fill
        inc a
        ld (fd_dirty),a
        or a
        ret
