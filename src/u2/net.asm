;=============================================================================
; LinCPC user bank 2 - network tools: ifconfig ping nc wget
;
; The network is the M4 Board's: its firmware runs the TCP/IP stack and
; offers TCP sockets and DNS. It has no UDP, no raw sockets and no ICMP, so
; "ping" here measures TCP connects (see cmd_ping).
;=============================================================================
NT_IP           equ 0                   ; 4
NT_FD           equ 4
NT_PORT         equ 5                   ; 2
NT_CNT          equ 7
NT_OK           equ 8
NT_T0           equ 9                   ; 2
NT_HOST         equ 11                  ; 2
NT_PATH         equ 13                  ; 2
NT_OUT          equ 15                  ; 2
NT_OFD          equ 17
NT_TOT          equ 18                  ; 4
NT_FLAG         equ 22
NT_SEQ          equ 23
NT_BUF          equ 24                  ; 128
NT_RD           equ 152                 ; 68

; put_ip - HL -> 4 bytes: "a.b.c.d"
put_ip: ld b,4
.loop   push hl
        push bc
        ld l,(hl)
        ld h,0
        call put_dec
        pop bc
        pop hl
        inc hl
        dec b
        ret z
        ld a,'.'
        call putc
        jr .loop

; parse_ip - HL = "a.b.c.d", DE = 4 byte buffer. CF=1 if it is not one.
parse_ip:
        ld b,4
.loop   push de
        call atoi
        jr c,.bad
        ld a,d
        or a
        jr nz,.bad
        ld a,e
        pop de
        ld (de),a
        inc de
        dec b
        jr z,.end
        ld a,(hl)
        cp '.'
        scf
        ret nz
        inc hl
        jr .loop
.end    ld a,(hl)
        or a
        ret z
        scf
        ret
.bad    pop de
        scf
        ret

; host_addr - HL = host name or dotted address, DE = 4 byte buffer.
; CF=1 A=errno if it cannot be resolved.
host_addr:
        ld a,(hl)
        sub '0'
        cp 10
        jr nc,.name
        push hl
        push de
        call parse_ip
        pop de
        pop hl
        ret nc
.name   SYS NR_RESOLVE
        ret

; nt_getbuf - HL = the 128 byte buffer
nt_getbuf: ld hl,NT_BUF
        jp ivar

;-----------------------------------------------------------------------------
; ifconfig                        show the interface
; ifconfig [net0] up | down       (root)
; ifconfig [net0] address [netmask] [gateway]      (root)
;-----------------------------------------------------------------------------
cmd_ifconfig:
        call arg_next
        jp z,.show
        push hl
        ld hl,if_s_net0
        push de
        call strcmp
        pop de
        pop hl
        jr nz,.word
        call arg_next
        jp z,.show
.word   push hl                         ; cursor
        push de
        ld hl,if_s_up
        call strcmp
        pop de
        ld a,1
        jr z,.cfg
        push de
        ld hl,if_s_down
        call strcmp
        pop de
        ld a,0
        jr z,.cfg
        call nt_getbuf                     ; address, netmask, gateway
        push hl
        pop ix
        ex de,hl
        call parse_ip
        jr c,.bad
        ld a,255
        ld (ix+4),a
        ld (ix+5),a
        ld (ix+6),a
        ld (ix+7),0
        ld a,(ix+0)
        ld (ix+8),a
        ld a,(ix+1)
        ld (ix+9),a
        ld a,(ix+2)
        ld (ix+10),a
        ld (ix+11),1
        ld (iy+NT_CNT),4
        pop hl
.more   call arg_next
        jr z,.set
        ld a,(de)
        sub '0'
        cp 10
        jr nc,.more                     ; "netmask", "gw": just words
        push hl
        push ix
        pop hl
        ld c,(iy+NT_CNT)
        ld b,0
        add hl,bc
        ex de,hl
        call parse_ip
        jr c,.bad
        pop hl
        ld a,(iy+NT_CNT)
        add a,4
        ld (iy+NT_CNT),a
        cp 12
        jr c,.more
.set    push ix
        pop hl
        ld a,2
        jr .call
.cfg    pop hl
.call   SYS NR_NETCFG
        ld hl,if_s_ifconfig
        jp c,die
        xor a
        ret
.bad    ld hl,if_s_bad
        call eputs
        ld a,1
        SYS NR_EXIT
.show   call nt_getbuf
        push hl
        SYS NR_NETINFO
        pop ix
        SAY "net0: flags=<"
        bit 0,(ix+0)
        jr nz,.board
        SAY "NO-M4-BOARD>\n"
        xor a
        ret
.board  bit 1,(ix+0)
        jr nz,.isup
        SAY "DOWN"
        jr .dhcp
.isup   SAY "UP,RUNNING"
.dhcp   bit 2,(ix+0)
        jr z,.static
        SAY ",DHCP"
        jr .fl
.static SAY ",STATIC"
.fl     SAY ">  M4 Board WiFi\n      inet "
        ld a,1
        call .ip
        SAY "  netmask "
        ld a,5
        call .ip
        SAY "  gateway "
        ld a,9
        call .ip
        SAY "\n      dns "
        ld a,13
        call .ip
        SAY "  ether "
        ld a,17
        call .at
        ld b,6
.mac    ld a,(hl)
        call put_hex8
        inc hl
        dec b
        jr z,.macend
        ld a,':'
        call putc
        jr .mac
.macend SAY "  host "
        ld a,35
        call .at
        call puts
        SAY "\n      RX packets "
        ld l,(ix+23)
        ld h,(ix+24)
        call put_dec
        SAY " bytes "
        ld a,27
        call .at
        xor a
        call put_u32
        SAY "   TX packets "
        ld l,(ix+25)
        ld h,(ix+26)
        call put_dec
        SAY " bytes "
        ld a,31
        call .at
        xor a
        call put_u32
        call newline
        xor a
        ret
.ip     call .at
        jp put_ip
.at     push ix                         ; HL = IX + A
        pop hl
        add a,l
        ld l,a
        ret nc
        inc h
        ret
if_s_net0:      db "net0",0
if_s_up:        db "up",0
if_s_down:      db "down",0
if_s_ifconfig:  db "ifconfig",0
if_s_bad:       db "ifconfig: bad address (a.b.c.d)",10,0

;-----------------------------------------------------------------------------
; ping [-c count] [-p port] host
; The M4 firmware offers no ICMP and no raw sockets, so this is a TCP ping:
; each probe opens a connection to the port (default 80) and times it. A
; connection that is accepted - or actively refused - proves the host is
; up; a timeout does not.
;-----------------------------------------------------------------------------
cmd_ping:
        ld (iy+NT_CNT),4
        ld (iy+NT_PORT),80
        ld (iy+NT_PORT+1),0
.opt    call u_skip
        cp '-'
        jr nz,.host
        inc hl
        ld a,(hl)
        inc hl
        push af
        call u_skip
        call atoi
        pop af
        cp 'c'
        jr nz,.port
        ld (iy+NT_CNT),e
        jr .opt
.port   ld (iy+NT_PORT),e
        ld (iy+NT_PORT+1),d
        jr .opt
.host   call arg_next
        jr nz,.have
        ld hl,pg_s_usage
        jp u_usage
.have   ld (iy+NT_HOST),e
        ld (iy+NT_HOST+1),d
        ex de,hl
        push hl
        push iy
        pop de
        call host_addr
        pop hl
        jp c,die
        SAY "PING "
        call puts
        SAY " ("
        call pg_ip
        SAY "): TCP connect to port "
        ld l,(iy+NT_PORT)
        ld h,(iy+NT_PORT+1)
        call put_dec
        SAY " (the M4 has no ICMP)\n"
        xor a
        ld (iy+NT_OK),a
        ld (iy+NT_SEQ),a
.probe  inc (iy+NT_SEQ)
        SYS NR_UPTIME
        ld (iy+NT_T0),l
        ld (iy+NT_T0+1),h
        ld a,1
        SYS NR_SOCKET
        ld hl,pg_s_ping
        jp c,die
        ld (iy+NT_FD),a
        push iy
        pop hl
        ld e,(iy+NT_PORT)
        ld d,(iy+NT_PORT+1)
        SYS NR_CONNECT
        push af
        SYS NR_UPTIME
        ld e,(iy+NT_T0)
        ld d,(iy+NT_T0+1)
        or a
        sbc hl,de
        ld (iy+NT_T0),l                 ; jiffies the connect took
        ld (iy+NT_T0+1),h
        ld a,(iy+NT_FD)
        SYS NR_CLOSE
        pop af
        ld hl,pg_s_open
        jr nc,.reply
        ld hl,pg_s_refused
        cp ECONNREFUSED
        jr z,.reply
        push af
        SAY "no reply from "
        call pg_ip
        call pg_seq
        SAY ": "
        pop af
        ld c,a
        call nt_getbuf
        push hl
        ld a,SI_STRERR
        SYS NR_SYSINFO
        pop hl
        call puts
        call newline
        jr .next
.reply  inc (iy+NT_OK)
        push hl
        SAY "reply from "
        call pg_ip
        call pg_seq
        SAY " port "
        pop hl
        call puts
        SAY " time="
        ld l,(iy+NT_T0)
        ld h,(iy+NT_T0+1)
        add hl,hl
        add hl,hl
        ld d,h
        ld e,l
        add hl,hl
        add hl,hl
        add hl,de                       ; * 20 ms
        call put_dec
        SAY " ms\n"
.next   ld a,(iy+NT_SEQ)
        cp (iy+NT_CNT)
        jr nc,.done
        ld hl,HZ
        SYS NR_SLEEP
        jp .probe
.done   SAY "--- "
        ld l,(iy+NT_HOST)
        ld h,(iy+NT_HOST+1)
        call puts
        SAY ": "
        ld l,(iy+NT_SEQ)
        ld h,0
        call put_dec
        SAY " probes, "
        ld l,(iy+NT_OK)
        call put_dec
        SAY " replies ---\n"
        ld a,(iy+NT_OK)
        or a
        ld a,0
        ret nz
        inc a
        ret
pg_ip:  push iy
        pop hl
        jp put_ip
pg_seq: SAY ": seq="
        ld l,(iy+NT_SEQ)
        ld h,0
        jp put_dec
pg_s_open:      db "open",0
pg_s_refused:   db "closed (connection refused)",0
pg_s_ping:      db "ping",0
pg_s_usage:     db "usage: ping [-c count] [-p port] host",10,0

;-----------------------------------------------------------------------------
; nc host port        connect and relay the terminal (or stdin) to the peer
; nc -l port          wait for one connection on a port (below 1024: root)
;-----------------------------------------------------------------------------
cmd_nc: call arg_next
        jp z,.usage
        ld a,(de)
        cp '-'
        jr nz,.client
        call arg_next
        jp z,.usage
        ex de,hl
        call atoi
        push de
        ld a,1
        SYS NR_SOCKET
        pop de
        jp c,.fail
        ld (iy+NT_FD),a
        SYS NR_BIND
        jp c,.fail
        ld a,(iy+NT_FD)
        SYS NR_LISTEN
        jp c,.fail
        ld hl,nc_s_listen
        call eputs
        ld a,(iy+NT_FD)
        SYS NR_ACCEPT
        jp c,.fail
        jr .talk
.client push de
        call arg_next
        pop bc
        jp z,.usage
        ex de,hl
        call atoi
        ld (iy+NT_PORT),e
        ld (iy+NT_PORT+1),d
        ld h,b
        ld l,c
        push hl
        push iy
        pop de
        call host_addr
        pop hl
        jp c,die
        ld a,1
        SYS NR_SOCKET
        jp c,.fail
        ld (iy+NT_FD),a
        push iy
        pop hl
        ld e,(iy+NT_PORT)
        ld d,(iy+NT_PORT+1)
        SYS NR_CONNECT
        jp c,.fail
.talk   ld hl,nc_s_open
        call eputs
        xor a
        ld b,TIOCGFLAGS
        SYS NR_IOCTL
        jr c,.batch                     ; stdin is a file or a pipe
        xor a
        ld b,TIOCSFLAGS
        ld c,COOKED|(1<<TL_NDELAY)
        SYS NR_IOCTL
.loop   ld (iy+NT_FLAG),0
        ld a,(iy+NT_FD)
        ld b,0
        SYS NR_IOCTL                    ; A = state, HL = bytes waiting
        ld c,a
        ld a,h
        or l
        jr z,.nodata
        call nc_recv
        jr c,.closed
        ld (iy+NT_FLAG),1
        jr .kbd
.nodata ld a,c
        cp SK_CLOSED
        jr z,.closed
        cp SK_ERROR
        jr nc,.closed
.kbd    call nt_getbuf
        push hl
        ld bc,128
        xor a
        SYS NR_READ
        pop hl
        jr c,.idle
        ld a,b
        or c
        jr z,.idle
        ld a,(iy+NT_FD)
        SYS NR_WRITE
        jr c,.closed
        ld (iy+NT_FLAG),1
.idle   ld a,(iy+NT_FLAG)
        or a
        jr nz,.loop
        ld hl,2
        SYS NR_SLEEP
        jr .loop
.closed xor a
        ld b,TIOCSFLAGS
        ld c,COOKED
        SYS NR_IOCTL
        ld hl,nc_s_closed
        call eputs
        xor a
        ret
.batch  call nt_getbuf                     ; send all of stdin, then listen
        push hl
        ld bc,128
        xor a
        SYS NR_READ
        pop hl
        jr c,.drain
        ld a,b
        or c
        jr z,.drain
        ld a,(iy+NT_FD)
        SYS NR_WRITE
        jr nc,.batch
.drain  call nc_recv
        jr nc,.drain
        xor a
        ret
.fail   ld hl,nc_s_nc
        jp die
.usage  ld hl,nc_s_usage
        jp u_usage

; nc_recv - one read from the socket to stdout. CF=1: closed or failed.
nc_recv:
        call nt_getbuf
        push hl
        ld a,(iy+NT_FD)
        ld bc,128
        SYS NR_READ
        pop hl
        ret c
        ld a,b
        or c
        scf
        ret z
        ld a,1
        SYS NR_WRITE
        or a
        ret
nc_s_nc:        db "nc",0
nc_s_listen:    db "nc: listening",10,0
nc_s_open:      db "nc: connected",10,0
nc_s_closed:    db "nc: connection closed",10,0
nc_s_usage:     db "usage: nc host port     nc -l port",10,0

;-----------------------------------------------------------------------------
; wget [-O file] http://host[:port]/path
; HTTP/1.0 GET. The body goes to the file (default: the last part of the
; path, or index.html; "-O -" writes it to stdout).
;-----------------------------------------------------------------------------
cmd_wget:
        push hl
        xor a
        ld (iy+NT_OUT),a
        ld (iy+NT_OUT+1),a
        ld (iy+NT_FLAG),a
        ld hl,NT_TOT
        call ivar
        ld b,4
.zero   ld (hl),0
        inc hl
        djnz .zero
        pop hl
        call arg_next
        jp z,.usage
        ld a,(de)
        cp '-'
        jr nz,.url
        call arg_next
        jp z,.usage
        ld (iy+NT_OUT),e
        ld (iy+NT_OUT+1),d
        call arg_next
        jp z,.usage
.url    ex de,hl                        ; HL = the URL
        push hl
        ld de,wg_s_http
.scheme ld a,(de)
        or a
        jr z,.http
        cp (hl)
        jr nz,.other
        inc hl
        inc de
        jr .scheme
.http   pop de
        jr .host
.other  pop hl                          ; no "http://": a bare host is fine,
        push hl                         ; another scheme is not
.find   ld a,(hl)
        or a
        jr z,.bare
        inc hl
        cp ':'
        jr nz,.find
        ld a,(hl)
        cp '/'
        jr nz,.bare
        ld hl,wg_s_scheme
        call eputs
        ld a,1
        SYS NR_EXIT
.bare   pop hl
.host   ld (iy+NT_HOST),l
        ld (iy+NT_HOST+1),h
        ld (iy+NT_PORT),80
        ld (iy+NT_PORT+1),0
.h1     ld a,(hl)
        or a
        jr z,.nopath
        cp '/'
        jr z,.slash
        cp ':'
        jr z,.colon
        inc hl
        jr .h1
.colon  ld (hl),0
        inc hl
        call atoi
        ld (iy+NT_PORT),e
        ld (iy+NT_PORT+1),d
        ld a,(hl)
        or a
        jr z,.nopath
.slash  ld (hl),0
        inc hl
.nopath ld (iy+NT_PATH),l               ; the path without its first '/'
        ld (iy+NT_PATH+1),h
        ld l,(iy+NT_HOST)
        ld h,(iy+NT_HOST+1)
        push hl
        push iy
        pop de
        call host_addr
        pop hl
        jp c,die
        ld a,1
        SYS NR_SOCKET
        jp c,.fail
        ld (iy+NT_FD),a
        push iy
        pop hl
        ld e,(iy+NT_PORT)
        ld d,(iy+NT_PORT+1)
        SYS NR_CONNECT
        jp c,.fail
        ld hl,wg_s_get
        call wg_send
        ld l,(iy+NT_PATH)
        ld h,(iy+NT_PATH+1)
        call wg_send
        ld hl,wg_s_hosthdr
        call wg_send
        ld l,(iy+NT_HOST)
        ld h,(iy+NT_HOST+1)
        call wg_send
        ld hl,wg_s_tail
        call wg_send
        ld hl,NT_RD                     ; the answer: status line, headers
        call ivar
        push hl
        pop ix
        ld a,(iy+NT_FD)
        ld (ix+0),a
        ld (ix+1),0
        call nt_getbuf
        push hl
        ld b,128
        call rd_line
        pop hl
        jr nc,.status
        ld hl,wg_s_noanswer
        call eputs
        ld a,1
        ret
.status push hl
.sp     ld a,(hl)
        or a
        jr z,.code
        inc hl
        cp ' '
        jr nz,.sp
.code   call atoi
        pop hl
        ld a,d
        or a
        jr nz,.refused
        ld a,e
        cp 200
        jr z,.headers
.refused
        push hl
        ld hl,wg_s_server
        call eputs
        pop hl
        call eputs
        ld hl,str_nl
        call eputs
        ld a,1
        ret
.headers
        call nt_getbuf
        push hl
        ld b,128
        call rd_line
        pop hl
        jr c,.body
        or a
        jr nz,.headers
.body   ld l,(iy+NT_OUT)
        ld h,(iy+NT_OUT+1)
        ld a,h
        or l
        jr nz,.named
        ld l,(iy+NT_PATH)               ; default name: end of the path
        ld h,(iy+NT_PATH+1)
        ld d,h
        ld e,l
.b1     ld a,(hl)
        or a
        jr z,.b2
        inc hl
        cp '/'
        jr nz,.b1
        ld d,h
        ld e,l
        jr .b1
.b2     ex de,hl
        ld a,(hl)
        or a
        jr nz,.named
        ld hl,wg_s_index
.named  ld (iy+NT_OUT),l
        ld (iy+NT_OUT+1),h
        ld a,(hl)
        cp '-'
        jr nz,.file
        inc hl
        ld a,(hl)
        dec hl
        or a
        jr nz,.file
        ld (iy+NT_OFD),1                ; "-O -": stdout, and no chatter
        ld (iy+NT_FLAG),1
        jr .copy
.file   push hl
        ld b,O_WRONLY|O_CREAT|O_TRUNC
        ld de,#1B6
        SYS NR_OPEN
        pop hl
        jp c,die
        ld (iy+NT_OFD),a
.copy   ld a,(ix+1)                     ; body bytes the reader already holds
        or a
        jr z,.more
        ld c,a
        ld b,0
        ld l,(ix+2)
        ld h,(ix+3)
        call wg_out
        jr c,.fail
.more   call nt_getbuf
        push hl
        ld a,(iy+NT_FD)
        ld bc,128
        SYS NR_READ
        pop hl
        jr c,.end
        ld a,b
        or c
        jr z,.end
        call wg_out
        jr nc,.more
.fail   ld hl,wg_s_wget
        jp die
.end    bit 0,(iy+NT_FLAG)
        jr nz,.quiet
        SAY "wget: saved "
        ld hl,NT_TOT
        call ivar
        xor a
        call put_u32
        SAY " bytes to "
        ld l,(iy+NT_OUT)
        ld h,(iy+NT_OUT+1)
        call puts
        call newline
.quiet  xor a
        ret
.usage  ld hl,wg_s_usage
        jp u_usage

; wg_out - HL = data, BC = length: write to the output and count
wg_out: push bc
        ld a,(iy+NT_OFD)
        SYS NR_WRITE
        pop bc
        ret c
        ld l,(iy+NT_TOT)
        ld h,(iy+NT_TOT+1)
        add hl,bc
        ld (iy+NT_TOT),l
        ld (iy+NT_TOT+1),h
        jr nc,.ok
        inc (iy+NT_TOT+2)
        jr nz,.ok
        inc (iy+NT_TOT+3)
.ok     or a
        ret

; wg_send - HL = text for the server
wg_send:
        call strlen
        ld a,b
        or c
        ret z
        ld a,(iy+NT_FD)
        SYS NR_WRITE
        ret
wg_s_http:      db "http://",0
wg_s_get:       db "GET /",0
wg_s_hosthdr:   db " HTTP/1.0",13,10,"Host: ",0
wg_s_tail:      db 13,10,"User-Agent: LinCPC-wget",13,10,"Connection: close",13,10,13,10,0
wg_s_index:     db "index.html",0
wg_s_wget:      db "wget",0
wg_s_scheme:    db "wget: only http:// is supported",10,0
wg_s_noanswer:  db "wget: the server sent no answer",10,0
wg_s_server:    db "wget: server answered: ",0
wg_s_usage:     db "usage: wget [-O file] http://host[:port]/path",10,0
