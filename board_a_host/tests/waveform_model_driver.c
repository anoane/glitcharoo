/* Native-only differential harness for Python profile predictions vs firmware. */
#include <stdio.h>
#include "playback.h"
int main(void) {
 struct playback_program program;struct playback_state state={0};
 unsigned length,period,low,high,interpolation,value;
 if(scanf("%u %u %u %u %u",&length,&period,&low,&high,&interpolation)!=5)return 2;
 playback_init(&program);
 if(!playback_table_begin(&program,0,length))return 3;
 for(unsigned i=0;i<length;i++){
  if(scanf("%u",&value)!=1||!playback_table_set(&program,0,i,value))return 4;
 }
 if(!playback_table_commit(&program,0,playback_table_crc(&program.banks[0].table)))return 5;
 if(!playback_program_begin(&program,1))return 6;
 struct playback_segment segment={.bank=0,.period_ms=period,.low=low,.high=high,.phase=0,
  .interpolation=interpolation,.repetitions=1,.duration_ms=period};
 if(!playback_segment_set(&program,0,&segment)||!playback_program_commit(&program))return 7;
 if(!playback_start(&program,&state,0,period))return 8;
 for(unsigned i=0;i<period;i++){
  uint16_t code=0;if(!playback_step(&program,&state,i,&code))return 9;
  printf("%u\n",(unsigned)code);
 }
 return 0;
}
