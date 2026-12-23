#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "../firmware/common/s760_s7_sysex.h"
static int not_silent_left; static const char *outdir; static int writes;
static int q(void*u,uint32_t t){(void)u;(void)t; if(not_silent_left>0){--not_silent_left;return 0;} return 1;}
static int r(void*u){(void)u;return 1;}
static int w(void*u,uint8_t slot,const uint8_t*img,size_t n,uint32_t crc){(void)u;(void)crc;char p[512];snprintf(p,sizeof p,"%s/slot%u.bin",outdir,slot);FILE*f=fopen(p,"wb");if(!f)return 0;fwrite(img,1,n,f);fclose(f);++writes;return 1;}
int main(int argc,char**argv){
  static uint8_t staging[S760_S7_SLOT_BYTES]; s760_s7_context_t c; s760_s7_ops_t ops={q,r,w,0};
  outdir=argc>1?argv[1]:"."; not_silent_left=argc>2?atoi(argv[2]):0;
  s760_s7_init(&c,staging,sizeof staging,&ops);
  char line[1024];
  while(fgets(line,sizeof line,stdin)){
    uint8_t m[400],rep[400]; size_t n=0,rb=0; char*p=line;
    while(p[0]&&p[1]&&p[0]!='\n'){unsigned v;sscanf(p,"%2x",&v);m[n++]=(uint8_t)v;p+=2;}
    int rc=s760_s7_handle(&c,m,n,rep,sizeof rep,&rb);
    if(rc==1&&rb){for(size_t i=0;i<rb;i++)printf("%02x",rep[i]);}else printf("-");
    printf("\n"); fflush(stdout);
  }
  return 0;}
