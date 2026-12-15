; SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
; Win64. Pass the server status, result pointer and game clock through.
; R9 holds the checked function on entry. The game receives zero elapsed
; milliseconds. Give the observer one precise caller to match, even with LTCG.
.code
PUBLIC bsx_lua_damage_resume
bsx_lua_damage_pass PROC FRAME
    sub rsp, 28h
    .allocstack 28h
    .endprolog
    mov rax, r9
    xor r9d, r9d
    call rax
bsx_lua_damage_resume LABEL BYTE
    add rsp, 28h
    ret
bsx_lua_damage_pass ENDP
END
