;=============================================================================
; LinCPC - seed image of the root file system.
; Record:  db type ('D' directory, 'F' file, 0 end)
;          dw mode, uid, gid, length ; dw time, date (0 = this boot)
;          db n ; n bytes of path with its NUL ; data
; (the format fs_unpack reads, in k1/vfs.asm; a saved file system uses it too)
; The files under rootfs/ are pulled in with INCBIN, so editing them (for
; example rootfs/etc/passwd) and rebuilding changes the installed system.
; Modes are written in hex; the octal value is in the comment.
;=============================================================================
macro RDIR path,mode,uid,gid
        db 'D'
        dw S_IFDIR | {mode},{uid},{gid},0,0,0
        db @e-@s
@s      db {path},0
@e
mend
macro RFILE path,mode,uid,gid,len
        db 'F'
        dw S_IFREG | {mode},{uid},{gid},{len},0,0
        db @e-@s
@s      db {path},0
@e
mend

initrd_start:
        RDIR "/bin",       #1ED,0,0             ; 0755  (binfs mount point)
        RDIR "/sbin",      #1ED,0,0
        RDIR "/etc",       #1ED,0,0
        RDIR "/dev",       #1ED,0,0
        RDIR "/proc",      #16D,0,0             ; 0555
        RDIR "/mnt",       #1ED,0,0
        RDIR "/media",     #1ED,0,0
        RDIR "/media/fd0", #1ED,0,0
        RDIR "/tmp",       #3FF,0,0             ; 1777
        RDIR "/var",       #1ED,0,0
        RDIR "/var/log",   #1ED,0,0
        RDIR "/var/lib",   #1ED,0,0
        RDIR "/home",      #1ED,0,0
        RDIR "/usr",       #1ED,0,0
        RDIR "/usr/bin",   #1ED,0,0             ; programs in files
        RDIR "/root",      #1C0,0,0             ; 0700
        RDIR "/home/cpc",  #1C0,1000,1000       ; 0700
        RDIR "/home/guest",#1C0,1001,1001
        RDIR "/etc/skel",  #1C0,0,0             ; 0700: what a new home is made after
        RFILE "/etc/passwd",#1A4,0,0,rf0_e-rf0_s     ; 0644
rf0_s: incbin "../rootfs/etc/passwd"
rf0_e:
        RFILE "/etc/group",#1A4,0,0,rf1_e-rf1_s     ; 0644
rf1_s: incbin "../rootfs/etc/group"
rf1_e:
        RFILE "/etc/shadow",#180,0,0,rf2_e-rf2_s     ; 0600 - root only
rf2_s: incbin "../rootfs/etc/shadow"
rf2_e:
        RFILE "/etc/sudoers",#120,0,0,rf3_e-rf3_s     ; 0440
rf3_s: incbin "../rootfs/etc/sudoers"
rf3_e:
        RFILE "/etc/hostname",#1A4,0,0,rf4_e-rf4_s     ; 0644
rf4_s: incbin "../rootfs/etc/hostname"
rf4_e:
        RFILE "/etc/issue",#1A4,0,0,rf5_e-rf5_s     ; 0644
rf5_s: incbin "../rootfs/etc/issue"
rf5_e:
        RFILE "/etc/motd",#1A4,0,0,rf6_e-rf6_s     ; 0644
rf6_s: incbin "../rootfs/etc/motd"
rf6_e:
        RFILE "/etc/fstab",#1A4,0,0,rf7_e-rf7_s     ; 0644
rf7_s: incbin "../rootfs/etc/fstab"
rf7_e:
        RFILE "/etc/network",#1A4,0,0,rf8_e-rf8_s     ; 0644
rf8_s: incbin "../rootfs/etc/network"
rf8_e:
        RFILE "/etc/inittab",#1A4,0,0,rf9_e-rf9_s     ; 0644
rf9_s: incbin "../rootfs/etc/inittab"
rf9_e:
        RFILE "/etc/profile",#1A4,0,0,rf10_e-rf10_s     ; 0644
rf10_s: incbin "../rootfs/etc/profile"
rf10_e:
        RFILE "/var/log/auth.log",#1A0,0,0,rf11_e-rf11_s     ; 0640
rf11_s: incbin "../rootfs/var/log/auth.log"
rf11_e:
        RFILE "/home/cpc/readme.txt",#1A4,1000,1000,rf12_e-rf12_s     ; 0644
rf12_s: incbin "../rootfs/home/cpc/readme.txt"
rf12_e:
        RFILE "/etc/rc",#1A4,0,0,rf15_e-rf15_s     ; 0644
rf15_s: incbin "../rootfs/etc/rc"
rf15_e:
        RFILE "/etc/svctab",#1A4,0,0,rf16_e-rf16_s     ; 0644
rf16_s: incbin "../rootfs/etc/svctab"
rf16_e:
        RFILE "/etc/login.defs",#1A4,0,0,rf14_e-rf14_s     ; 0644
rf14_s: incbin "../rootfs/etc/login.defs"
rf14_e:
        RFILE "/etc/cpkrom",#1ED,0,0,rf17_e-rf17_s     ; 0755: cpk out of the ROMs
rf17_s: incbin "../build/CPKROM"
rf17_e:
        RFILE "/etc/skel/.profile",#1A4,0,0,rf13_e-rf13_s     ; 0644
rf13_s: incbin "../rootfs/etc/skel/.profile"
rf13_e:
        db 0
initrd_end:
        print "initrd bytes: ",initrd_end-initrd_start
        assert initrd_end-initrd_start <= INITRD_PAGES*256, "seed image too big"
