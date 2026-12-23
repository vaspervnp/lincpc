;=============================================================================
; LinCPC kernel bank 1 - private data (zeroed at boot)
;=============================================================================
k1_bss:
ino_n:          ds 2
itab_pgs:       ds NINODE/8       ; the pages of the inode table, 16 inodes each (0: not taken)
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
rp_tab:         ds RP_N*5       ; rf_page: inode, page, index of the page found last
rp_ent:         ds 2
rp_turn:        ds 1
rp_cur:         ds 1
ma_fs:          ds 1
ma_root:        ds 2
ma_src:         ds 2            ; mount: the source (user memory)
ma_flags:       ds 1
ird_page:       ds 2
ird_off:        ds 1
ird_src:        ds 1            ; record stream: 0 seed image, 1 store file
sw_n:           ds 2            ; swap: the inode looked at (sw_iget), where it
sw_iloc:        ds 2            ; is in the table (its copy: sw_i in LOW)
sw_ioff:        ds 1
sw_pred:        ds 2            ; sw_out: element before the page, the page,
sw_page:        ds 2            ; its slot
sw_id:          ds 2
sw_who:         ds 2            ; sw_in: the inode, the swap id, the element
sw_id2:         ds 2            ; before it, the page
sw_pred2:       ds 2
sw_page2:       ds 2
ld_mode:        ds 2            ; ld_load: the mode of the file asked for, the part from
ld_m4:          ds 1            ;   (its board handle + 1 when it is on the SD card),
ld_cut:         ds 1            ; which a second file goes on (0: none), the
ld_cont:        ds 15           ; name of that file,
ld_ino:         ds 2            ; the file being read, its version, parts and
ld_ver:         ds 1            ; the one being loaded,
ld_nseg:        ds 1
ld_seg:         ds 1
ld_tag:         ds 1            ; whose area it reckons with (0: a new one),
ld_area:        ds 1            ; where that will be, the address of the
ld_dbase:       ds 2            ; program's memory in it,
ld_entry:       ds 2            ; entry offset, far call records left and
ld_far:         ds 2            ; where the next one is,
ld_nfar:        ds 2
ld_size:        ds 2            ; the part as the file describes it: bytes
ld_bss:         ds 2            ; left to load, zeroes behind them, what is
ld_nrel:        ds 2            ; left of its two tables,
ld_nreld:       ds 2
ld_len:         ds 2            ; its whole length, and that of part 0 with
ld_len0:        ds 2            ; its first page,
ld_pg0:         ds 2
                                ; (ld_dst and ld_off, the page being filled and the place in it: in LOW)
ld_base:        ds 2            ; the load address, the bank's descriptor,
ld_bank:        ds 1
ld_add:         ds 2            ; what a table adds, and how far it has come
ld_p:           ds 2
rf_kern:        ds 1            ; 1: rf_read's buffer is kernel memory (the loader's dirbuf)
ld_segs:        ds LX_MAXSEG*2  ; every part: high byte of its address, bank
ld_prog:        ds PG_SIZE      ; its entry, like one of prog_table
fs_need:        ds 2            ; fs_load: pages the stored image will take
fs_dry:         ds 1            ; fs_unpack only checks the stream
fs_nostamp:     ds 1            ; istamp does nothing (unpacking)
fs_dmap:        ds NINODE/8     ; the inodes changed since the last save (fs_mark)
fs_gonebuf:     ds GONE_MAX+1   ; the paths removed since then, each with its 0, then an empty one
fs_glen:        ds 1            ; bytes of them
fs_full:        ds 1            ; the next save is the whole image: what changed is more than a batch says
fs_base:        ds 1            ; LINCPC.SAV is whole on the SD card: batches may follow it
fs_delta:       ds 1            ; this save is a batch
fs_nbatch:      ds 1            ; batches in LINCPC.LOG
fs_replay:      ds 1            ; fs_unpack replays a batch: paths that are there are changed
fs_seed:        ds 2            ; checksum of the seed image
fs_hseed:       ds 2            ; the same, as found in the stored image
fs_file:        ds 1
wk_depth:       ds 1
wk_k:           ds 1
wk_len:         ds 1
wk_off:         ds 1
wk_child:       ds 2
wk_left:        ds 2
wk_page:        ds 2
wk_idx:         ds WK_MAX
wk_plen:        ds WK_MAX
wk_dir:         ds WK_MAX*2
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
k1_keep:                        ; (what follows is boot.asm: freed after the boot)
