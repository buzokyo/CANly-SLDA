#include "canly_navit_session.h"
#include <cstdio>
int main(int argc,char**argv){
 if(argc!=4)return 2;
 CanlyStat s{};
 int fd=open(argv[1],O_RDONLY|O_NONBLOCK);
 if(fd<0||canly_fstat(fd,&s)||!S_ISFIFO(s.st_mode))return 3;
 close(fd);
 if(canly_lstat(argv[2],&s)||!S_ISLNK(s.st_mode))return 4;
 if(canly_lstat(argv[3],&s)||!S_ISDIR(s.st_mode))return 5;
 printf("PASS factory stat64 FIFO, symlink and directory types, struct size=%u\n",unsigned(sizeof(s)));
 return 0;
}

