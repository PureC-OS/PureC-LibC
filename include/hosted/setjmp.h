#pragma once
// PureC hosted libc: setjmp. Implemented in libc/setjmp.c with plain
// GPR save/restore (callee-saved + rsp/rip); no signal mask, no FPU.

#ifdef __cplusplus
extern "C" {
#endif
typedef unsigned long long jmp_buf[8];

int setjmp(jmp_buf env) __attribute__((returns_twice));
void longjmp(jmp_buf env, int value) __attribute__((noreturn));
typedef struct __sigjmp_state
{
    jmp_buf registers;
    unsigned long mask;
    int saved;
} sigjmp_buf[1];

int __purec_save_mask(sigjmp_buf environment, int save);
__attribute__((noreturn)) void siglongjmp(sigjmp_buf environment, int value);

#define sigsetjmp(environment, save) \
    (__purec_save_mask((environment), (save)), setjmp((environment)->registers))

#ifdef __cplusplus
}
#endif
