;=============================================================================
; LinCPC - kernel data in LOW (zeroed at boot, not stored in the images)
; Only data shared between banks lives here; each kernel bank keeps its
; private data inside itself.
;=============================================================================

low_code_end:
        print "LOW code+const bytes: ",low_code_end
        assert low_code_end <= LOW_SIZE, "LOW code area overflow"

        org LOW_SIZE
bss_start:

; ---- scheduler / interrupt ----------------------------------------------------
irq_stack:      ds 256
irq_stack_top:
in_kernel:      ds 1
softirq_pend:   ds 1
need_resched:   ds 1
int_div:        ds 1
hz_div:         ds 1
tick_pend:      ds 1
sec_pend:       ds 1
slice:          ds 1
rr_next:        ds 1
sys_no:         ds 1
jiffies:        ds 4
idle_ticks:     ds 2
cur_proc:       ds 2
last_proc:      ds 2
cur_bank:       ds 2            ; second byte is padding (16 bit loads)
panic_sp:       ds 2            ; the stack pointer when kpanic was entered
fc_hl:          ds 2
fc_tgt:         ds 2
fc_a:           ds 1
boot_dev:       ds 1
vt_request:     ds 1
status_dirty:   ds 1
wm_dirty:       ds 1
next_pid:       ds 1
nprocs:         ds 1

; ---- memory -------------------------------------------------------------------
pg_old:         ds 1
pg_want:        ds 1
pg_lc:          ds 1             ; pg_take_run: the free count and bank last tried,
pg_li:          ds 1
pg_bf:          ds 1             ; and the best one this round
pg_bc:          ds 1
pg_sb:          ds 1             ; pg_take: the bank of the last single page,
pg_sf:          ds 1             ; and its free pages after it
nbanks:         ds 1
ram_kb:         ds 2            ; total RAM in K
pages_free:     ds 2
pages_total:    ds 2
bank_tab:       ds MAXBANK      ; bank descriptors (window values)
bank_free:      ds MAXBANK      ; free pages per bank
bank_own:       ds MAXBANK      ; 0 pool, 1 kernel code, 2 user code, pid+16 = process
high_map:       ds HIGH_MAXPG   ; owner tag per HIGH page
high_npg:       ds 1            ; HIGH pages: 64, or 127 once the screen moved
seed_pg:        ds 2            ; first page of the seed root file system; bit 7: its pages are given back

; ---- screen / terminals ---------------------------------------------------------
scr_off:        ds 2
scr_hi:         ds 1            ; the screen: #C0 at #C000, #40 in the window
scr_bank:       ds 1            ; 0, or BANK_BASE: map it for a write
scr_old:        ds 1            ; what scr_map took out of the window
ga_mode:        ds 1            ; the gate array's mode and ROMs: #8C + the screen's mode
gfx_owner:      ds 1            ; the process that holds the screen (gfx): slot + 1, 0 none
gfx_shown:      ds 1            ; 1 while its picture is on the screen
gfx_lost:       ds 1            ; 1 once it was away and is back: GFX_WAIT tells it to redraw
gfx_term:       ds 1            ; the console it holds
gfx_mode:       ds 1            ; its mode (0, 1, 2)
gfx_off:        ds 2            ; its scroll offset
gfx_pal:       ds 17           ; its pens 0-15 and border, as hardware colours
snd_owner:     ds 1            ; slot + 1 of the program the sound is for, 0 none
snd_act:       ds 1            ; the tick has something to do
snd_qh:        ds 3            ; the head of each channel's queue (snd_qn follows)
snd_qn:        ds 3            ; notes waiting in each
snd_ch:        ds 24           ; what each channel plays (low/snd.asm)
snd_q:         ds 3*SQ_N*6     ; the queues
tmap_old:       ds 1
disp_cur:       ds 1            ; what the screen shows: 0-5 tty, 6-9 desktop
cur_vt:         ds 1            ; last active console 0-5
cur_desk:       ds 1            ; last active desktop 0-3
kbd_focus:      ds 1            ; terminal that receives keys (#FF none)
vt_wanted:      ds 1            ; bit n: console n was activated with no session
kcon_on:        ds 1
echo_buf:       ds 4
status_line:    ds 80
terms:          ds NTERM*T_SIZE
kbuf:           ds 132          ; bounce buffer for user <-> far data
knum:           ds 8

; ---- keyboard / mouse -------------------------------------------------------------
kbd_new:        ds 10
kbd_old:        ds 10
kbd_hit:        ds 10           ; keys that went down since the last GFX_KEYS (1 = yes)
kbd_mods:       ds 1
kbd_caps:       ds 1
kbd_rep:        ds 1
kbd_rcnt:       ds 1
kev_head:       ds 1
kev_tail:       ds 1
kev_buf:        ds 32
mouse_on:       ds 1
mouse_evt:      ds 1
in_wake:        ds 2            ; the channel the desktop sleeps on for its messages (src/desk/kmod.asm):
                                ; the mouse wakes it too (gx_macc, k1/proc.asm), 0 none
mouse_dx:       ds 1
mouse_dy:       ds 1
mouse_btn:      ds 1
ptr_on:         ds 1            ; pointer enabled (a desktop is shown)
ptr_drawn:      ds 1
ptr_x:          ds 1            ; pointer cell
ptr_y:          ds 1

; ---- shared kernel state --------------------------------------------------------------
klog_page:      ds 2
klog_len:       ds 2
kpath1:         ds PATHMAX
kpath2:         ds PATHMAX
kabs:           ds PATHMAX+2    ; normalised absolute path
clock:                          ; wall clock, kept by the 50 Hz tick
clk_year:       ds 2
clk_month:      ds 1
clk_day:        ds 1
clk_hour:       ds 1
clk_min:        ds 1
clk_sec:        ds 1
clk_src:        ds 1            ; 0 unset, 1 SYMBiFACE II RTC, 2 entered by hand
uptime_sec:     ds 2
hw_m4:          ds 1            ; M4 ROM slot + 1, 0 = no M4 board
hw_sf2:         ds 1            ; 1 = SYMBiFACE II RTC found
m4_resp:        ds 2            ; response buffer address inside the M4 ROM
m4_sock:        ds 2            ; socket status table inside the M4 ROM
m4_lock:        ds 1            ; mutex: 0 free, else owner pid
m4_cnt:         ds 2            ; (m4_rom_copy)
m4_ans:         ds 256          ; the board's last answer, out of its ROM
net_up:         ds 1
ns_left:        ds 2            ; the socket call that runs: jiffies it may still wait, plus 1 (0: no limit)
net_rxp:        ds 2            ; interface counters
net_txp:        ds 2
net_rxb:        ds 4
net_txb:        ds 4
hostname:       ds 16

; ---- buffers of kernel bank 1 that far copies and user copies touch --------
; (the window is switched during those copies, so they cannot live in a bank)
ino:            ds I_SIZEOF     ; the inode being worked on
dent:           ds 16           ; one directory entry
statbuf:        ds 16
ird_hdr:        ds 14           ; header of a file system record
sp_attr:        ds 4
pt_tracer:      ds NPROC        ; per slot: the slot + 1 of its tracer (k1/trace.asm)
si_buf:         ds 12
sw_on:          ds 1            ; swap: a file on the SD card takes file data
sw_fd:          ds 1            ; when memory is full. Its handle on the M4,
sw_map:         ds 2            ; the first page of its map (128 slots a page),
sw_pages:       ds 1            ; the pages of the map,
sw_used:        ds 2            ; slots in use,
sw_pin:         ds 2            ; a page that must stay in memory (0: none),
sw_hand:        ds 2            ; and the inode the search for a page starts at
sw_buf:         ds 256          ; a page on its way to or from the file
sw_i:           ds I_SIZEOF     ; an inode read without loading it (sw_iget)

; ---- areas that lie over each other (k2/area.asm) -----------------------------
as_tab:         ds NPROC*2      ; per slot: the pool page of its table, 0 none
as_cnt:         ds NPROC        ; per slot: how many of its pages are out
as_spare:       ds 2            ; the pool page a page leaving HIGH goes to
as_w:           ds 2            ; a word of a table on its way (far_rd, far_wr)
as_t:           ds 2            ; the table being worked through
as_p:           ds 1            ; a HIGH page: where an area starts
as_q:           ds 1            ; the page being worked on
as_n:           ds 1            ; pages, or the best start found
as_k:           ds 1            ; an owner tag, or the fewest pages found
as_cur:         ds 1            ; the tag of the running process (0: none)
as_bc:          ds 1            ; the fewest pages of others found
as_hold:        ds 1            ; the tag of the process that brought pages in last (AS_HOLD)
as_holdt:       ds 1            ; the jiffy (its low byte) until which it is not to lose them
as_occ:         ds HIGH_MAXPG   ; per HIGH page: 0 free, 1 another's area, #FF the running one's

fd_de:          ds 32           ; cpmfs: one directory entry of the disc
proctab:        ds NPROC*P_SIZE
        assert (proctab & 63)+P_TIMER+1 < 64 && ST_BLOCKED == ST_SLEEPING+1, "wakeup, timer_run (core.asm) count on it"
        align 256
dirbuf:         ds 256          ; one directory page (page aligned)
ld_fixn:        ds 58           ; the loader's relocation routine, copied here at the boot (u2/lowx.asm)
fx_lim:         ds 2            ;   and where a word of the part may not start
lx_rttake:      ds 100           ; rt_take, copied here at the boot (u1/lowx1.asm)
cur_pend:       ds 2            ; the terminal whose cursor is to be drawn by the bottom half, 0 none
lx_status:      ds 70           ; the status bar after a scroll, copied here at the boot (u2/lowx.asm)
fd_buf:         ds 512          ; the floppy's sector buffer
; (added at the end: what is above keeps its places, and the buffers their pages)
fs_dirty:       ds 1            ; the root file system changed since the last save (2: since
fs_defer:       ds 1            ;  init's last sync); init's saves put off while it kept changing
sv_work:        ds 1            ; the save of the whole image (k2/pace.asm): jiffies it works,
sv_idle:        ds 1            ;   then jiffies it sleeps (0: no pauses, and always without a RAM expansion)
ld_tab:         ds LD_NRUN*4    ; runs of pages of loaded programs (exec.asm)    ; (exec.asm; ptrace, in user bank 2, reads it here)
ld_off:         ds 1            ; the loader's (k1/exec.asm): the place in the page it fills, and
ld_dst:         ds 2            ;   behind it the page: one number that grows; m4_pgput reads them
m4_pm:          ds 1            ; the loader asks for a part's code from the SD card in that place
m4_ok:          ds 1            ; #FF: m4_pgput is there (a RAM expansion), 0: no such read
m4_psp:         ds 2            ; (m4_romcp: SP while the board's ROM is in)
m4_pgput:       ds 68           ; the copy that does it, and m4_romcp behind it: copied here at
                                ;   the boot with a RAM expansion (k2/m4put.asm)

bss_end:                        ; (the five bytes behind it are the loader's hook with a RAM expansion,
                                ;  a far call into k2/keep.asm: no label of their own, so that LOW's
                                ;  stamp and the modules built for it stay as they are)
        print "LOW bss end: ",bss_end
        assert bss_end <= FONT_BASE, "LOW bss overflow"
