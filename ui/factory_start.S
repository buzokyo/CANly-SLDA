.syntax unified
.arm
.text
.align 2
.global _start
.type _start, %function
// Standalone ARM EABI entry for glibc 2.18; avoids Debian 2.41 crt1.o.
// ARM dynamic loader supplies rtld_fini in r0; stack holds argc/argv.
_start:
  mov r9, r0
  mov r4, sp
  ldr r1, [r4]
  add r2, r4, #4
  ldr r0, =main
  mov r3, #0
  sub sp, sp, #16
  mov r5, #0
  str r5, [sp, #0]
  str r9, [sp, #4]
  str r4, [sp, #8]
  str r5, [sp, #12]
  bl __libc_start_main_compat
  bl abort
.size _start, .-_start
// Bind to the startup symbol exported by SLDA glibc 2.18.
.symver __libc_start_main_compat, __libc_start_main@GLIBC_2.4

