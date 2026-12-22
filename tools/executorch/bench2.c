#define _POSIX_C_SOURCE 200809L
/* bench2.c - bucketed model: picks the smallest forward_<B> with B >= T, pads with the
 * last point, and reports load, per-bucket first run, steady runs and peak memory. */
#include "et_c.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e3+t.tv_nsec/1e6;}
static long hwm_kb(void){FILE*f=fopen("/proc/self/status","r");char l[128];long v=-1;
	while(f&&fgets(l,sizeof l,f))if(!strncmp(l,"VmHWM:",6))v=atol(l+6);if(f)fclose(f);return v;}
static const int B[]={64,128,256,512};
int main(int argc,char**argv){
	if(argc<3){fprintf(stderr,"usage: bench2 model.pte T [T...]\n");return 2;}
	double t0=now(); EtModel*m=et_load(argv[1]); if(!m){fprintf(stderr,"load failed\n");return 1;}
	printf("open %.1f ms, VmHWM %ld kB\n",now()-t0,hwm_kb());
	static float in[512*4],out[1<<18]; int32_t od[8];int on;
	for(int a=2;a<argc;a++){
		int T=atoi(argv[a]),b=0; while(b<3&&B[b]<T)b++; int P=B[b]; char name[32]; snprintf(name,sizeof name,"forward_%d",P);
		for(int i=0;i<T*4;i++)in[i]=(float)rand()/RAND_MAX-.5f;
		for(int i=T;i<P;i++)memcpy(in+i*4,in+(T-1)*4,16);   /* pad by repeating the last point */
		int32_t d[3]={1,P,4};
		t0=now(); int lm=et_load_method(m,name); double tl=now()-t0;
		printf("T=%d -> %s: load_method %.1f ms (%s), VmHWM %ld kB\n",T,name,tl,lm?"FAIL":"ok",hwm_kb());
		for(int r=0;r<4;r++){t0=now();long n=et_run_method(m,name,in,d,3,out,1<<18,od,&on);
			printf("  run %d: %.1f ms, %ld outputs (%d x %d x %d)\n",r,now()-t0,n,od[0],od[1],on>2?od[2]:0);}
	}
	printf("peak VmHWM %ld kB\n",hwm_kb()); et_free(m); return 0;}
