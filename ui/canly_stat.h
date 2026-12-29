#pragma once
#include <sys/stat.h>
// The factory ARM libc predates the public fstat/lstat GLIBC_2.33 symbols.
// Its stat64 wrappers directly invoke the legacy ARM Linux stat64 syscalls.
#if defined(__arm__) && defined(SLDA_LEGACY_WAYLAND)
extern "C" int __fxstat64(int,int,struct stat64*);
extern "C" int __lxstat64(int,const char*,struct stat64*);
using CanlyStat=struct stat64;
static inline int canly_fstat(int fd,CanlyStat* st){return __fxstat64(3,fd,st);}
static inline int canly_lstat(const char* path,CanlyStat* st){return __lxstat64(3,path,st);}
#else
using CanlyStat=struct stat;
static inline int canly_fstat(int fd,CanlyStat* st){return fstat(fd,st);}
static inline int canly_lstat(const char* path,CanlyStat* st){return lstat(path,st);}
#endif

