;=============================================================================
; LinCPC user bank 2 - telnetd: a login over the network
;
; telnetd [port]      (root) wait for a telnet client on the port (23) and
;                     give it a login, one session at a time.
;
; The first stage opens the port, so that what goes wrong is said at once,
; and starts the second, which has no terminal and stays when its user
; logs out. For each client the second stage asks the kernel for a remote
; terminal (WM operation 8), starts getty on it like init does for a window,
; and then carries bytes: what the client sends is typed into the terminal
; (ioctl TIOCSTI), what programs write there is taken off its output ring
; (TIOCRDOUT) and sent. When the session's first process is gone, or the
; client, the terminal is closed, which hangs up whatever is left on it.
;
; The terminal speaks the ANSI sequences of the consoles, so cursor keys,
; the shell's line editing and "edit" work in any telnet client. It counts
; as 80x24.
;=============================================================================
TD_SOCK         equ 0
TD_PTS          equ 1                   ; pts number of the session
TD_MFD          equ 2                   ; its terminal, for the ioctls
TD_PID          equ 3                   ; its first process
TD_ST           equ 4                   ; telnet protocol state
TD_ESC          equ 5                   ; where we are in ESC [ 3 ~
TD_BUSY         equ 6                   ; bytes moved in this pass
TD_PORT         equ 7                   ; 2
TD_ATTR         equ 9                   ; 4: attribute block for the daemon
TD_ARG          equ 16                  ; 16: "/dev/pts0", or "-: port"
TD_IN           equ 32                  ; 32: from the client
TD_OUT          equ 64                  ; 64: from the terminal
TD_TX           equ 128                 ; 130: the same with CR LF

cmd_telnetd:
        call u_skip
        cp '-'
        jr nz,.first
        inc hl
        inc hl                          ; "-: port": the second stage. Its
        call u_skip                     ; descriptor 0 is the open port.
        call atoi
        ld (iy+TD_PORT),e
        ld (iy+TD_PORT+1),d
        ld a,4
        SYS NR_VT                       ; no terminal of our own
        ld (iy+TD_SOCK),0
        jp .accept
.first  call atoi
        jr nc,.port
        ld de,23
.port   ld (iy+TD_PORT),e
        ld (iy+TD_PORT+1),d
        SYS NR_GETUID
        ld a,d
        or e
        jr z,.root
        ld a,EPERM
        jr .die
.root   call td_listen
        jr c,.die
        ld a,(iy+TD_SOCK)               ; the port goes to the daemon as its
        ld (iy+TD_ATTR),a               ; descriptor 0
        ld (iy+TD_ATTR+1),#FF
        ld (iy+TD_ATTR+2),#FF
        ld (iy+TD_ATTR+3),1
        ld hl,TD_ARG
        call ivar
        push hl
        ld (hl),'-'
        inc hl
        ld (hl),':'
        inc hl
        ld (hl),' '
        inc hl
        ex de,hl
        ld l,(iy+TD_PORT)
        ld h,(iy+TD_PORT+1)
        call ap_dec
        ld hl,TD_ATTR
        call ivar
        ld b,h
        ld c,l
        pop de
        ld hl,td_s_path
        SYS NR_SPAWN
        jr c,.die
        SAY "telnetd: waiting for logins on port "
        ld l,(iy+TD_PORT)
        ld h,(iy+TD_PORT+1)
        call put_dec
        ld a,10
        call putc
        xor a
        ret
.die    ld hl,td_s_telnetd
        jp die

; the daemon: one client after the other
.serve  ld c,10                         ; the port is free again a moment
.again  push bc                         ; after a client has gone
        call td_listen
        pop bc
        jr nc,.accept
        push bc
        ld hl,HZ
        SYS NR_SLEEP
        pop bc
        dec c
        jr nz,.again
        ld a,1                          ; the network is gone: so are we
        ret
.accept ld a,(iy+TD_SOCK)
        SYS NR_ACCEPT
        jr c,.drop
        call td_session
.drop   ld a,(iy+TD_SOCK)
        SYS NR_CLOSE
        jr .serve

; td_listen - open the port: TD_SOCK. CF=1 A=errno
td_listen:
        ld a,1
        SYS NR_SOCKET
        ret c
        ld (iy+TD_SOCK),a
        ld e,(iy+TD_PORT)
        ld d,(iy+TD_PORT+1)
        SYS NR_BIND
        jr c,.fail
        ld a,(iy+TD_SOCK)
        SYS NR_LISTEN
        ret nc
.fail   push af
        ld a,(iy+TD_SOCK)
        SYS NR_CLOSE
        pop af
        scf
        ret

; td_session - a client is on TD_SOCK: its login, until one side is gone
td_session:
        ld a,8
        SYS NR_WM                       ; a remote terminal -> its pts number
        jr nc,.term
        ld hl,td_s_full
        ld bc,td_s_path-td_s_full
        ld a,(iy+TD_SOCK)
        SYS NR_WRITE
        ret
.term   ld (iy+TD_PTS),a
        ld hl,TD_ARG
        call ivar
        push hl
        ex de,hl
        ld hl,td_s_dev
        call strcpy
        dec de
        ld a,(iy+TD_PTS)
        add a,'0'
        ld (de),a
        pop hl
        push hl
        ld b,O_RDWR
        SYS NR_OPEN
        pop hl
        ld (iy+TD_MFD),a
        ld (iy+TD_PID),0
        jp c,.close
        ld de,5
        add hl,de                       ; "pts<n>": the terminal, for getty
        ex de,hl
        ld hl,td_s_getty
        ld bc,td_noio
        SYS NR_SPAWN
        jp c,.end
        ld (iy+TD_PID),a
        ld hl,td_neg                    ; we echo, and want every key at once
        ld bc,6
        ld a,(iy+TD_SOCK)
        SYS NR_WRITE
        xor a
        ld (iy+TD_ST),a
        ld (iy+TD_ESC),a
.loop   ld (iy+TD_BUSY),0
        ld a,(iy+TD_SOCK)               ; from the client to the terminal
        ld b,0
        SYS NR_IOCTL                    ; A = state, HL = bytes waiting
        ld c,a
        ld a,h
        or l
        jr z,.nodata
        ld hl,TD_IN
        call ivar
        push hl
        ld bc,32
        ld a,(iy+TD_SOCK)
        SYS NR_READ
        pop hl
        jr c,.end
        ld a,c
        or a
        jr z,.end                       ; the client closed the connection
        ld b,a
.in     ld a,(hl)
        inc hl
        push hl
        push bc
        call td_key
        pop bc
        pop hl
        djnz .in
        ld (iy+TD_BUSY),1
        jr .out
.nodata ld a,c
        cp SK_CLOSED
        jr z,.end
        cp SK_ERROR
        jr nc,.end
.out    call td_flush                   ; from the terminal to the client
        jr c,.end
        ld a,(iy+TD_PID)                ; is the session over?
        ld b,WNOHANG
        SYS NR_WAIT
        jr c,.over
        or a
        jr nz,.over
        ld a,(iy+TD_BUSY)
        or a
        jr nz,.loop
        ld hl,2
        SYS NR_SLEEP
        jr .loop
.over   ld (iy+TD_PID),0
        call td_flush                   ; its last words
.end    ld a,(iy+TD_MFD)
        SYS NR_CLOSE
.close  ld b,(iy+TD_PTS)
        ld a,1
        SYS NR_WM                       ; hang up, and the terminal is free
        ld a,(iy+TD_PID)
        or a
        ret z
        ld c,100                        ; the session's first process: wait
.reap   push bc                         ; for it, and if it will not go, make it
        ld a,(iy+TD_PID)
        ld b,WNOHANG
        SYS NR_WAIT
        pop bc
        ret c
        or a
        ret nz
        push bc
        ld hl,2
        SYS NR_SLEEP
        pop bc
        dec c
        jr nz,.reap
        ld a,(iy+TD_PID)
        ld b,0
        ld c,SIGKILL
        SYS NR_KILL
        ld a,(iy+TD_PID)
        ld b,0
        SYS NR_WAIT
        ret

; td_flush - what was written to the terminal goes to the client, each LF
; as CR LF. CF=1 if the connection is gone.
td_flush:
        ld hl,TD_OUT
        call ivar
        push hl
        ld c,64
        ld b,TIOCRDOUT
        ld a,(iy+TD_MFD)
        SYS NR_IOCTL                    ; A = bytes
        pop de
        jr c,.none
        or a
        ret z
        ld b,a
        ld hl,TD_TX
        call ivar
        push hl
        ld c,0
.conv   ld a,(de)
        inc de
        cp 10
        jr nz,.put
        ld (hl),13
        inc hl
        inc c
.put    ld (hl),a
        inc hl
        inc c
        djnz .conv
        pop hl
        ld b,0
        ld a,(iy+TD_SOCK)
        SYS NR_WRITE
        ret c
        ld (iy+TD_BUSY),1
        jr td_flush
.none   or a
        ret

; td_key - A = a byte from the client. Telnet commands are taken out (we
; agree to nothing beyond what td_neg offered), CR LF and CR NUL become CR,
; the "~" that ends a client's Delete key is dropped (the consoles send
; ESC [ 3 for it), and the rest is typed into the terminal.
td_key: ld c,a
        ld a,(iy+TD_ST)
        or a
        jr nz,.state
        ld a,c
        cp 255                          ; IAC
        jr z,.iac
        cp 13
        jr nz,.type
        ld (iy+TD_ST),5
        jr .type
.iac    ld (iy+TD_ST),1
        ret
.state  ld (iy+TD_ST),0
        dec a
        jr z,.cmd                       ; 1: the command after IAC
        dec a
        ret z                           ; 2: the option of WILL WONT DO DONT
        dec a
        jr z,.sub                       ; 3: inside a subnegotiation
        dec a
        jr z,.subiac                    ; 4: IAC inside one
        ld a,c                          ; 5: after CR
        or a
        ret z
        cp 10
        ret z
        jr td_key
.cmd    ld a,c
        cp 250                          ; SB ... IAC SE
        jr z,.sub
        cp 251
        ret c
        cp 255
        ret z
        ld (iy+TD_ST),2
        ret
.sub    ld (iy+TD_ST),3
        ld a,c
        inc a
        ret nz
        ld (iy+TD_ST),4
        ret
.subiac ld a,c
        cp 240
        ret z
        ld (iy+TD_ST),3
        ret
.type   ld a,c
        ld b,(iy+TD_ESC)
        ld (iy+TD_ESC),0
        cp 27
        jr nz,.e1
        ld (iy+TD_ESC),1
        jr .send
.e1     dec b
        jr nz,.e2
        cp '['
        jr nz,.send
        ld (iy+TD_ESC),2
        jr .send
.e2     dec b
        jr nz,.e3
        cp '3'
        jr nz,.send
        ld (iy+TD_ESC),3
        jr .send
.e3     dec b
        jr nz,.send
        cp CH_TILDE
        ret z
.send   ld a,(iy+TD_MFD)
        ld b,TIOCSTI
        SYS NR_IOCTL
        ret

td_neg: db 255,251,1, 255,251,3         ; IAC WILL ECHO, IAC WILL SUPPRESS-GO-AHEAD
td_noio:
        db #FF,#FF,#FF,1
td_s_dev:
        db "/dev/pts0",0
td_s_getty:
        db "/sbin/getty",0
td_s_telnetd:
        db "telnetd",0
td_s_full:
        db "LinCPC: no terminal is free, try again later.",13,10
td_s_path:
        db "/sbin/telnetd",0
