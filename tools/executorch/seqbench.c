#define _POSIX_C_SOURCE 200809L
#include "recog/seq.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e3+t.tv_nsec/1e6;}
int main(int argc,char**argv){ int n=atoi(argv[2]); double t0=now(); SeqModel*m=seq_load(argv[1]); if(!m)return 1; printf("load %.1f ms\n",now()-t0);
 float*f=malloc(sizeof(float)*n*4); for(int i=0;i<n*4;i++)f[i]=(float)(rand()%1000)/1000.f-.5f;
 for(int r=0;r<3;r++){int to;t0=now();float*lp=seq_run(m,f,n,&to);printf("run %d: %.1f ms, T=%d\n",r,now()-t0,to);free(lp);} return 0;}
