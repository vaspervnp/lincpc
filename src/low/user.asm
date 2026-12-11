;=============================================================================
; LinCPC - user mode entry/exit glue (LOW)
;=============================================================================
; proc_ret - a program returned from its entry point with A = exit status
proc_ret:
        SYS NR_EXIT
