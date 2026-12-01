.686
.model flat, C

EXTERN PcD3dxVec3Normalize:PROC
EXTERN __security_cookie:DWORD
EXTERN SYSCALL @__security_check_cookie@4:PROC

.code

PcD3dxMatrixRotationX PROC
    push ebp
    mov ebp, esp
    sub esp, 10h
    lea eax, [ebp-4]
    mov dword ptr [ebp-0Ch], eax
    lea eax, [ebp-8]
    mov dword ptr [ebp-10h], eax
    mov eax, dword ptr [ebp-10h]
    mov edx, dword ptr [ebp-0Ch]
    fld dword ptr [ebp+0Ch]
    fsincos
    fstp dword ptr [edx]
    fstp dword ptr [eax]
    fld1
    mov eax, dword ptr [ebp+8]
    fst dword ptr [eax]
    fldz
    fst dword ptr [eax+4]
    fst dword ptr [eax+8]
    fst dword ptr [eax+0Ch]
    fst dword ptr [eax+10h]
    fld dword ptr [ebp-4]
    fst dword ptr [eax+14h]
    fld dword ptr [ebp-8]
    fst dword ptr [eax+18h]
    fxch st(2)
    fst dword ptr [eax+1Ch]
    fst dword ptr [eax+20h]
    fxch st(2)
    fchs
    fstp dword ptr [eax+24h]
    fstp dword ptr [eax+28h]
    fst dword ptr [eax+2Ch]
    fst dword ptr [eax+30h]
    fst dword ptr [eax+34h]
    fstp dword ptr [eax+38h]
    fstp dword ptr [eax+3Ch]
    leave
    ret
PcD3dxMatrixRotationX ENDP

PcD3dxMatrixRotationY PROC
    push ebp
    mov ebp, esp
    sub esp, 10h
    lea eax, [ebp-4]
    mov dword ptr [ebp-0Ch], eax
    lea eax, [ebp-8]
    mov dword ptr [ebp-10h], eax
    mov eax, dword ptr [ebp-10h]
    mov edx, dword ptr [ebp-0Ch]
    fld dword ptr [ebp+0Ch]
    fsincos
    fstp dword ptr [edx]
    fstp dword ptr [eax]
    fld dword ptr [ebp-4]
    mov eax, dword ptr [ebp+8]
    fst dword ptr [eax]
    fldz
    fst dword ptr [eax+4]
    fld dword ptr [ebp-8]
    fld st(0)
    fchs
    fstp dword ptr [eax+8]
    fxch st(1)
    fst dword ptr [eax+0Ch]
    fst dword ptr [eax+10h]
    fld1
    fst dword ptr [eax+14h]
    fstp dword ptr [eax+3Ch]
    fst dword ptr [eax+18h]
    fst dword ptr [eax+1Ch]
    fst dword ptr [eax+24h]
    fst dword ptr [eax+2Ch]
    fst dword ptr [eax+30h]
    fst dword ptr [eax+34h]
    fstp dword ptr [eax+38h]
    fstp dword ptr [eax+20h]
    fstp dword ptr [eax+28h]
    leave
    ret
PcD3dxMatrixRotationY ENDP

PcD3dxMatrixRotationZ PROC
    push ebp
    mov ebp, esp
    sub esp, 10h
    lea eax, [ebp-4]
    mov dword ptr [ebp-0Ch], eax
    lea eax, [ebp-8]
    mov dword ptr [ebp-10h], eax
    mov eax, dword ptr [ebp-10h]
    mov edx, dword ptr [ebp-0Ch]
    fld dword ptr [ebp+0Ch]
    fsincos
    fstp dword ptr [edx]
    fstp dword ptr [eax]
    fld dword ptr [ebp-4]
    mov eax, dword ptr [ebp+8]
    fst dword ptr [eax]
    fld dword ptr [ebp-8]
    fst dword ptr [eax+4]
    fldz
    fst dword ptr [eax+8]
    fst dword ptr [eax+0Ch]
    fxch st(1)
    fchs
    fstp dword ptr [eax+10h]
    fxch st(1)
    fstp dword ptr [eax+14h]
    fst dword ptr [eax+18h]
    fst dword ptr [eax+1Ch]
    fst dword ptr [eax+20h]
    fst dword ptr [eax+24h]
    fld1
    fst dword ptr [eax+28h]
    fstp dword ptr [eax+3Ch]
    fst dword ptr [eax+2Ch]
    fst dword ptr [eax+30h]
    fst dword ptr [eax+34h]
    fstp dword ptr [eax+38h]
    leave
    ret
PcD3dxMatrixRotationZ ENDP

PcD3dxMatrixRotationAxis PROC
    push ebp
    mov ebp, esp
    sub esp, 28h
    mov eax, dword ptr [__security_cookie]
    xor eax, ebp
    mov dword ptr [ebp-4], eax
    push ebx
    mov ebx, dword ptr [ebp+8]
    lea eax, [ebp-18h]
    push esi
    mov esi, dword ptr [ebp+0Ch]
    mov dword ptr [ebp-14h], eax
    lea eax, [ebp-20h]
    push edi
    mov dword ptr [ebp-1Ch], eax
    mov eax, dword ptr [ebp-1Ch]
    mov edx, dword ptr [ebp-14h]
    fld dword ptr [ebp+10h]
    fsincos
    fstp dword ptr [edx]
    fstp dword ptr [eax]
    fld dword ptr [ebp-18h]
    fld1
    lea edi, [ebp-10h]
    movsd
    fsubrp st(1), st
    lea eax, [ebp-10h]
    movsd
    fstp dword ptr [ebp-14h]
    push eax
    push eax
    movsd
    call PcD3dxVec3Normalize
    add esp, 8
    fld dword ptr [ebp-0Ch]
    fld st(0)
    fld dword ptr [ebp-10h]
    fld st(0)
    fmulp st(2), st
    fld dword ptr [ebp-14h]
    fld st(0)
    fmulp st(3), st
    fxch st(2)
    fstp dword ptr [ebp-1Ch]
    fld dword ptr [ebp-8]
    fld st(0)
    fld st(4)
    fmulp st(1), st
    fld st(3)
    fmulp st(1), st
    fstp dword ptr [ebp-24h]
    fld st(0)
    fld st(2)
    fmulp st(1), st
    fld st(3)
    fmulp st(1), st
    fstp dword ptr [ebp-28h]
    fxch st(1)
    fmul st(0), st
    fmulp st(2), st
    fld dword ptr [ebp-18h]
    faddp st(2), st
    fxch st(1)
    fstp dword ptr [ebx]
    fld dword ptr [ebp-20h]
    fld st(0)
    fmulp st(2), st
    fld dword ptr [ebp-1Ch]
    fld st(0)
    fadd st, st(3)
    fstp dword ptr [ebx+4]
    fld st(1)
    fmulp st(4), st
    fld dword ptr [ebp-28h]
    fld st(0)
    fsub st, st(5)
    fstp dword ptr [ebx+8]
    fldz
    fst dword ptr [ebx+0Ch]
    fxch st(2)
    fsubrp st(4), st
    fxch st(3)
    fstp dword ptr [ebx+10h]
    fld dword ptr [ebp-0Ch]
    fmul st(0), st
    fmul dword ptr [ebp-14h]
    fld dword ptr [ebp-18h]
    fld st(0)
    faddp st(2), st
    fxch st(1)
    fstp dword ptr [ebx+14h]
    fld dword ptr [ebp-10h]
    fmulp st(3), st
    fld dword ptr [ebp-24h]
    mov ecx, dword ptr [ebp-4]
    fld st(0)
    pop edi
    fadd st, st(4)
    pop esi
    mov eax, ebx
    xor ecx, ebp
    fstp dword ptr [ebx+18h]
    fxch st(2)
    fst dword ptr [ebx+1Ch]
    fxch st(4)
    faddp st(5), st
    fxch st(4)
    fstp dword ptr [ebx+20h]
    fsubrp st(1), st
    fstp dword ptr [ebx+24h]
    fld dword ptr [ebp-8]
    fmul st(0), st
    fmul dword ptr [ebp-14h]
    faddp st(2), st
    fxch st(1)
    fstp dword ptr [ebx+28h]
    fst dword ptr [ebx+2Ch]
    fst dword ptr [ebx+30h]
    fst dword ptr [ebx+34h]
    fstp dword ptr [ebx+38h]
    fld1
    fstp dword ptr [ebx+3Ch]
    pop ebx
    call @__security_check_cookie@4
    leave
    ret
PcD3dxMatrixRotationAxis ENDP

PcD3dxMatrixRotationQuaternion PROC
    push ebp
    mov ebp, esp
    sub esp, 24h
    mov eax, dword ptr [ebp+0Ch]
    fld dword ptr [eax]
    fadd st(0), st
    fstp dword ptr [ebp+0Ch]
    fld dword ptr [eax+4]
    fadd st(0), st
    fstp dword ptr [ebp-4]
    fld dword ptr [eax+8]
    fadd st(0), st
    fstp dword ptr [ebp-8]
    fld dword ptr [eax+0Ch]
    fld dword ptr [ebp+0Ch]
    fld st(0)
    fmulp st(2), st
    fxch st(1)
    fstp dword ptr [ebp-24h]
    fld dword ptr [eax+0Ch]
    fld dword ptr [ebp-4]
    fld st(0)
    fmulp st(2), st
    fxch st(1)
    fstp dword ptr [ebp-14h]
    fld dword ptr [eax+0Ch]
    fld dword ptr [ebp-8]
    fld st(0)
    fmulp st(2), st
    fxch st(1)
    fstp dword ptr [ebp-0Ch]
    fld dword ptr [eax]
    fmulp st(3), st
    fxch st(2)
    fstp dword ptr [ebp-18h]
    fld dword ptr [eax]
    fld st(1)
    fmulp st(1), st
    fstp dword ptr [ebp-4]
    fld dword ptr [eax]
    fld st(2)
    fmulp st(1), st
    fstp dword ptr [ebp-10h]
    fmul dword ptr [eax+4]
    fstp dword ptr [ebp+0Ch]
    fld dword ptr [eax+4]
    fld st(1)
    fmulp st(1), st
    fstp dword ptr [ebp-20h]
    fmul dword ptr [eax+8]
    mov eax, dword ptr [ebp+8]
    fstp dword ptr [ebp-8]
    fld dword ptr [ebp+0Ch]
    fld1
    fsubrp st(1), st
    fld dword ptr [ebp-8]
    fld st(0)
    fsubp st(2), st
    fxch st(1)
    fstp dword ptr [eax]
    fld dword ptr [ebp-4]
    fld st(0)
    fld dword ptr [ebp-0Ch]
    fld st(0)
    faddp st(2), st
    fxch st(1)
    fstp dword ptr [eax+4]
    fld dword ptr [ebp-10h]
    fld st(0)
    fld dword ptr [ebp-14h]
    fld st(0)
    fsubp st(2), st
    fxch st(1)
    fstp dword ptr [eax+8]
    fldz
    fst dword ptr [eax+0Ch]
    fxch st(4)
    fsubrp st(3), st
    fxch st(2)
    fstp dword ptr [eax+10h]
    fld dword ptr [ebp-18h]
    fld1
    fsubrp st(1), st
    fstp qword ptr [ebp-1Ch]
    fld qword ptr [ebp-1Ch]
    fld st(0)
    fsubrp st(5), st
    fxch st(4)
    fstp dword ptr [eax+14h]
    fld dword ptr [ebp-20h]
    fld st(0)
    fld dword ptr [ebp-24h]
    fld st(0)
    faddp st(2), st
    fxch st(1)
    fstp dword ptr [eax+18h]
    fxch st(4)
    fst dword ptr [eax+1Ch]
    fxch st(2)
    faddp st(3), st
    fxch st(2)
    fstp dword ptr [eax+20h]
    fxch st(1)
    fsubrp st(2), st
    fxch st(1)
    fstp dword ptr [eax+24h]
    fld dword ptr [ebp+0Ch]
    fsubp st(2), st
    fxch st(1)
    fstp dword ptr [eax+28h]
    fst dword ptr [eax+2Ch]
    fst dword ptr [eax+30h]
    fst dword ptr [eax+34h]
    fstp dword ptr [eax+38h]
    fld1
    fstp dword ptr [eax+3Ch]
    leave
    ret
PcD3dxMatrixRotationQuaternion ENDP

END
