;=============================================================================
; LinCPC - user mode entry/exit glue (LOW)
;=============================================================================
; proc_ret - a program returned from its entry point with A = exit status.
; One that reported an error with perror and still returned 0 leaves with 1,
; so "a && b" and $? can be trusted.
proc_ret:
        or a
        jr nz,.go
        ld a,(iy+UY_ERRNO)
        or a
        jr z,.go
        ld a,1
.go     SYS NR_EXIT
