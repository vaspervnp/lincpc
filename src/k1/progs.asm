;=============================================================================
; LinCPC kernel bank 1 - table of built-in programs (/bin and /sbin)
;   PROG name, entry, pages of private memory, mode, 0 = /bin | 1 = /sbin
; Modes: #1ED = 0755, #9ED = 4755 (setuid root). root may chmod them.
;=============================================================================
X               equ S_IFREG | #1ED
SUID            equ S_IFREG | #9ED

        align 16
prog_table:
        ; ---- user bank 1: session and accounts
        PROG "init",    cmd_init,    2, X, 1
        PROG "getty",   cmd_getty,   2, X, 1
        PROG "login",   cmd_login,   6, X, 0
        PROG "sh",      cmd_sh,      6, X, 0
        PROG "su",      cmd_su,      4, SUID, 0
        PROG "sudo",    cmd_sudo,    4, SUID, 0
        PROG "passwd",  cmd_passwd,  5, SUID, 0
        PROG "useradd", cmd_useradd, 5, X, 1
        PROG "userdel", cmd_userdel, 5, X, 1
        PROG "usermod", cmd_usermod, 5, X, 1
        PROG "groupadd",cmd_groupadd,5, X, 1
        PROG "groupdel",cmd_groupdel,5, X, 1
        PROG "id",      cmd_id,      3, X, 0
        PROG "groups",  cmd_groups,  3, X, 0
        PROG "whoami",  cmd_whoami,  3, X, 0
        PROG "who",     cmd_who,     3, X, 0
        PROG "edit",    cmd_edit,    5, X, 0
        ; ---- user bank 2: files
        PROG "ls",      cmd_ls,      3, X, 0
        PROG "cat",     cmd_cat,     2, X, 0
        PROG "echo",    cmd_echo,    2, X, 0
        PROG "pwd",     cmd_pwd,     2, X, 0
        PROG "cp",      cmd_cp,      3, X, 0
        PROG "mv",      cmd_mv,      3, X, 0
        PROG "rm",      cmd_rm,      3, X, 0
        PROG "mkdir",   cmd_mkdir,   2, X, 0
        PROG "rmdir",   cmd_rmdir,   2, X, 0
        PROG "touch",   cmd_touch,   2, X, 0
        PROG "head",    cmd_head,    3, X, 0
        PROG "tail",    cmd_tail,    4, X, 0
        PROG "grep",    cmd_grep,    3, X, 0
        PROG "wc",      cmd_wc,      2, X, 0
        PROG "chmod",   cmd_chmod,   3, X, 0
        PROG "chown",   cmd_chown,   3, X, 0
        PROG "chgrp",   cmd_chgrp,   3, X, 0
        ; ---- processes
        PROG "ps",      cmd_ps,      3, X, 0
        PROG "top",     cmd_top,     3, X, 0
        PROG "kill",    cmd_kill,    2, X, 0
        PROG "nice",    cmd_nice,    2, X, 0
        PROG "sleep",   cmd_sleep,   2, X, 0
        PROG "watch",   cmd_watch,   2, X, 0
        ; ---- system
        PROG "uname",   cmd_uname,   2, X, 0
        PROG "free",    cmd_free,    2, X, 0
        PROG "df",      cmd_df,      3, X, 0
        PROG "mount",   cmd_mount,   3, SUID, 0
        PROG "umount",  cmd_umount,  3, SUID, 0
        PROG "date",    cmd_date,    2, X, 0
        PROG "clear",   cmd_clear,   2, X, 0
        PROG "dmesg",   cmd_dmesg,   2, X, 0
        PROG "help",    cmd_help,    2, X, 0
        PROG "sync",    cmd_sync,    2, X, 0
        PROG "shutdown",cmd_shutdown,2, X, 1
        PROG "reboot",  cmd_reboot,  2, X, 1
        ; ---- consoles and desktops
        PROG "chvt",    cmd_chvt,    2, X, 0
        PROG "fgconsole",cmd_fgconsole,2, X, 0
        PROG "openvt",  cmd_openvt,  3, SUID, 0
        PROG "ws",      cmd_ws,      2, X, 0
        PROG "wmctrl",  cmd_wmctrl,  3, X, 0
        PROG "xterm",   cmd_xterm,   3, X, 0
        ; ---- network
        PROG "ifconfig",cmd_ifconfig,3, X, 1
        PROG "ping",    cmd_ping,    3, X, 0
        PROG "nc",      cmd_nc,      3, X, 0
        PROG "wget",    cmd_wget,    3, X, 0
        PROG "telnetd", cmd_telnetd, 3, X, 1
        PROG "swapon",  cmd_swapon,  2, X, 1
        PROG "swapoff", cmd_swapoff, 2, X, 1
        PROG "service", cmd_service, 3, X, 1
        db 0
