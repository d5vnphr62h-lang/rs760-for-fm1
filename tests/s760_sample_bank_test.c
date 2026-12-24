#include "../firmware/common/s760_sample_bank.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static uint32_t payload_make(uint8_t *p,int16_t sample){memset(p,0,46u);p[0]='S';p[1]='7';p[2]='P';p[3]='G';p[4]=1u;p[5]=0u;p[8]=0x44u;p[9]=0xacu;p[12]=1u;p[16]=60u;p[18]=3u;p[40]=2u;p[44]=(uint8_t)sample;p[45]=(uint8_t)((uint16_t)sample>>8);return 46u;}
int main(void){s760_sample_bank_manager_t m;uint8_t i,*p;uint32_t g,stale,cap;const s760_pcm_sample_t *active,*first;assert(sizeof m <= 33000u);s760_sample_bank_init(&m);
/* Initial load and publish: both quiescence predicates are mandatory. */
assert(s760_sample_bank_begin_load(&m,&i,&g,&p,&cap));assert(cap==S760_SAMPLE_BANK_PAYLOAD_CAPACITY);assert(payload_make(p,1234)==46u);assert(s760_sample_bank_finish_load(&m,i,g,46u));
assert(!s760_sample_bank_commit(&m,i,g,0,1));assert(!s760_sample_bank_commit(&m,i,g,1,0));assert(s760_sample_bank_commit(&m,i,g,1,1));first=s760_sample_bank_active_sample(&m);assert(first&&first->pcm[0]==1234&&first->frames==1u);
/* Second bank is staged while the first remains resident and active. */
assert(s760_sample_bank_begin_load(&m,&i,&g,&p,&cap));assert(payload_make(p,2345)==46u);assert(s760_sample_bank_finish_load(&m,i,g,46u));
assert(s760_sample_bank_active_sample(&m)==first&&first->pcm[0]==1234);
assert(!s760_sample_bank_commit(&m,i,g,1,0));assert(s760_sample_bank_commit(&m,i,g,1,1));active=s760_sample_bank_active_sample(&m);assert(active&&active!=first&&active->pcm[0]==2345);
/* Retired first bank is reusable only after the successful barrier swap. */
assert(s760_sample_bank_begin_load(&m,&i,&stale,&p,&cap));assert(i< S760_SAMPLE_BANK_COUNT);assert(i!=m.active_index);
/* Cancel invalidates this generation; a new attempt gets a new token. */
s760_sample_bank_cancel_load(&m,i,stale);assert(!s760_sample_bank_finish_load(&m,i,stale,46u));
assert(s760_sample_bank_begin_load(&m,&i,&g,&p,&cap));assert(g!=stale);assert(!s760_sample_bank_finish_load(&m,i,stale,46u));
/* Failed parse modifies only inactive staging; active sample is untouched. */
memset(p,0xa5,cap);assert(!s760_sample_bank_finish_load(&m,i,g,46u));assert(s760_sample_bank_active_sample(&m)==active);assert(active->pcm[0]==2345);
puts("S-760 sample bank ownership tests: PASS");return 0;}
