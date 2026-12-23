#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "../firmware/common/s760_s7_sysex.c"
int main(void){
  static uint8_t img[S760_S7_SLOT_BYTES];
  for(;;){
    size_t n=fread(img,1,sizeof img,stdin);
    if(n==0) break;
    if(n!=sizeof img) return 2;
    putchar(record_valid(img, s760_s7_crc32(img,sizeof img))?'1':'0');
  }
  putchar('\n'); return 0;
}
