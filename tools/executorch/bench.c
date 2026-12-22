#define _POSIX_C_SOURCE 200809L
/* bench.c - C11 caller: loads a .pte, runs it N times on random input of shape 1 x T x F. */
#include "et_c.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e3+t.tv_nsec/1e6;}
int main(int argc,char**argv){
	if(argc<4){fprintf(stderr,"usage: bench model.pte T F [runs]\n");return 2;}
	int T=atoi(argv[2]),F=atoi(argv[3]),runs=argc>4?atoi(argv[4]):5;
	double t0=now(); EtModel*m=et_load(argv[1]); if(!m){fprintf(stderr,"load failed\n");return 1;}
	printf("load %.1f ms\n",now()-t0);
	float*in=malloc(sizeof(float)*T*F); for(int i=0;i<T*F;i++)in[i]=(float)rand()/RAND_MAX-.5f;
	int32_t d[3]={1,T,F},od[8];int on; static float out[1<<20];
	for(int r=0;r<runs;r++){t0=now();long n=et_run(m,in,d,3,out,1<<20,od,&on);printf("run %d: %.1f ms, %ld outputs (%d x %d x %d)\n",r,now()-t0,n,od[0],od[1],on>2?od[2]:0);}
	et_free(m);return 0;}
