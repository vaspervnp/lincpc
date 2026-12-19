;=============================================================================
; LinCPC kernel bank 2 - private data (zeroed by k2_init)
;=============================================================================
k2_bss:
rtc_b:          ds 1
rtc_pm:         ds 1
pd_day:         ds 1
pd_mon:         ds 1
pd_year:        ds 2
pt_hour:        ds 1
pt_min:         ds 1
pt_sec:         ds 1
ds_new:         ds 1
sb_ptr:         ds 2
wo_desk:        ds 1
wo_uid:         ds 2
wo_slot:        ds 1
wo_z:           ds 1
wo_cnt:         ds 1
wo_op:          ds 1
wp_z:           ds 1
wr_a:           ds 4
wr_b:           ds 4
wc_z:           ds 1
wf_pos:         ds 2
wf_term:        ds 1
wf_attr:        ds 1
wf_title:       ds 20
wf_alt:         ds 2
wm_last:        ds 1
wm_req:         ds 1
wm_req_uid:     ds 2
wm_btn:         ds 1
wm_obtn:        ds 1
wm_fx:          ds 1
wm_fy:          ds 1
wm_drag:        ds 1
wm_dragx:       ds 1
mo_flags:       ds 1
mo_path:        ds 2
mo_stat:        ds 2
mo_fd:          ds 1
mr_cnt:         ds 2
mr_left:        ds 2
mr_n:           ds 1
m4d_busy:       ds 1
m4_alen:        ds 2            ; bytes of the board's answer m4_cmd copies
m4_sp:          ds 2            ; (m4_rom_copy: SP while the ROM is in)
m4_left:        ds M4_NFD*4     ; unread bytes of each open SD file
sr_buf:         ds 2            ; sock_read: where the next bytes go, the room left
sr_len:         ds 2
ns_sock:        ds 1
ns_port:        ds 2
ns_acc:         ds 8            ; per socket of the board: an accept is on (one that ran out of time stays on)
ni_dhcp:        ds 1
net_static:     ds 1
net_cfg:        ds 12           ; address set with ifconfig: ip, netmask, gw
pb_ptr:         ds 2
pf_len:         ds 1
pf_tmp:         ds 1
dt_pos:         ds 1
fd_timer:       ds 1            ; floppy: seconds until the motor stops
fd_track:       ds 1            ; where the head is (#FF unknown)
fd_want:        ds 1
fd_res:         ds 7            ; ST0 ST1 ST2 C H R N
fd_cur:         ds 2            ; logical sector in fd_buf (#FFFF none)
fd_dirty:       ds 1
fd_blocks:      ds 1            ; 1K blocks on the disc
fd_base:        ds 1            ; ID of the first sector of a track
fd_off:         ds 1            ; reserved tracks
fd_trk:         ds 1
fd_sid:         ds 1
fd_cmd:         ds 1
fd_tries:       ds 1
fd_frac:        ds 2            ; time not yet given to the clock
cpm_on:         ds 1            ; cpmfs: a disc's directory is loaded
cpm_mounted:    ds 1
cpm_dir:        ds 2            ; first of its eight pages
cpm_ddirty:     ds 1            ; directory sectors to write back (bits 0-3)
cpm_ds:         ds 1
cpm_dn:         ds 1            ; directory entry at hand
cpm_bn:         ds 1
cpm_map:        ds 23           ; one bit per block: in use
cpm_nm:         ds 11           ; a parsed name
cpm_np:         ds 2            ; the name being looked for
cpm_fx:         ds 1
cpm_found:      ds 1
cpm_maxe:       ds 1
cpm_rc:         ds 1
cpm_attr:       ds 1
cpm_sz:         ds 3
cpm_path:       ds 2
cpm_fl:         ds 1
cpm_hp:         ds 2
cpm_hn:         ds 1
cpm_grow:       ds 1
cpm_ubuf:       ds 2
cpm_ulen:       ds 2
cpm_ucnt:       ds 2
cw:             ds CF_SIZEOF    ; the open file being worked on
cpm_ft:         ds CPM_NF*CF_SIZEOF
sw_dir:         ds 1            ; sw_xfer: 0 read, 1 write
sv_kind:        ds 1            ; the store: 0 none, 1 SD card, 2 floppy disc
sv_dead:        ds 1            ; the disc could not be used: do not try again
sv_fd:          ds 1            ; open file, checksum, transfer
sv_sum:         ds 2
sv_ptr:         ds 2
sv_len:         ds 2
m4buf:          ds 260          ; command packet for the M4 board
pm_fd:          ds 1            ; PERM.SAV (perm.asm): its handle, records,
pm_cnt:         ds 2
pm_i:           ds 2            ;   the record read,
pm_at:          ds 2            ;   the path's own, the first free,
pm_free:        ds 2
pm_hit:         ds 6            ;   the path's: its mode, uid, gid
pm_path:        ds 2            ;   the path, its last name, its directory's length
pm_name:        ds 2
pm_dlen:        ds 1
pm_full:        ds 2            ; pm_get: the path and its length
pm_flen:        ds 2
pm_new:         ds 2            ; (rename: the new path)
pm_acc:         ds 1
pm_rec:         ds PMR_SIZE
k2_bss_end:
k2_keep:                        ; (what follows is boot.asm: freed after the boot)
