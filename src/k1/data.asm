;=============================================================================
; LinCPC kernel bank 1 - private data (zeroed at boot)
;=============================================================================
k1_bss:
ino_n:          ds 2
itab_page:      ds 2
ia_mode:        ds 2
dl_name:        ds 2
dl_left:        ds 2
dl_page:        ds 2
dl_last:        ds 2
dl_hole:        ds 2
dl_hoff:        ds 1
dl_off:         ds 1
dl_used:        ds 1
da_child:       ds 2
da_dir:         ds 2
da_name:        ds 2
n_fs:           ds 1
n_ino:          ds 2
n_rest:         ds 2
n_mnt:          ds 2
n_mroot:        ds 2
n_dir:          ds 2
n_name:         ds 2
n_last:         ds 1
n_found:        ds 1
nm_cur:         ds 2
nm_p:           ds 2
nm_next:        ds 2
pa_ovf:         ds 1
pc_uid:         ds 2
pc_gid:         ds 2
cn_gid:         ds 2
cn_pmode:       ds 1
rc_owner:       ds 2
rn_ino:         ds 2
rn_page:        ds 2
rn_off:         ds 1
co_uid:         ds 2
co_gid:         ds 2
rw_ino:         ds 2
rw_pos:         ds 2
rw_buf:         ds 2
rw_len:         ds 2
rw_cnt:         ds 2
ma_fs:          ds 1
ma_root:        ds 2
ma_flags:       ds 1
ird_page:       ds 2
ird_off:        ds 1
sp_prog:        ds 1
sp_pfds:        ds 2
wt_pid:         ds 1
wt_flags:       ds 1
kl_sig:         ds 2
op_flags:       ds 1
op_mode:        ds 2
fn_type:        ds 1
fn_id:          ds 2
fn_pos:         ds 2
fn_aux:         ds 1
pw_total:       ds 2
mounts:         ds NMOUNT*M_SIZE
filetab:        ds NFILE*F_SIZE
pipes:          ds NPIPE*PP_SIZE
k1_bss_end:
k1_end:
        print "K1 bytes: ",k1_end-WIN_BASE
        assert k1_end <= CODE_LIMIT, "kernel bank 1 overflow"
