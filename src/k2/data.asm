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
mo_fd:          ds 1
mr_cnt:         ds 2
mr_left:        ds 2
mr_n:           ds 1
m4d_busy:       ds 1
m4_left:        ds M4_NFD*4     ; unread bytes of each open SD file
ns_sock:        ds 1
ns_port:        ds 2
ni_dhcp:        ds 1
net_static:     ds 1
net_cfg:        ds 12           ; address set with ifconfig: ip, netmask, gw
pb_ptr:         ds 2
pf_len:         ds 1
pf_tmp:         ds 1
dt_pos:         ds 1
m4buf:          ds 260          ; command packet for the M4 board
k2_bss_end:
k2_end:
        print "K2 bytes: ",k2_end-WIN_BASE
        assert k2_end <= CODE_LIMIT, "kernel bank 2 overflow"
