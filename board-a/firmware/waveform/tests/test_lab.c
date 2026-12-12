#include "lab.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned checks;
#define CHECK(x) do { assert(x); ++checks; } while(0)
static void parse_test(void) {
    uint32_t v=0;CHECK(lab_u32("0",&v)&&v==0);CHECK(lab_u32("4294967295",&v)&&v==UINT32_MAX);
    CHECK(!lab_u32("4294967296",&v));CHECK(!lab_u32("-1",&v));CHECK(!lab_u32("+1",&v));CHECK(!lab_u32("",&v));CHECK(!lab_u32("0x20",&v));CHECK(!lab_u32("12x",&v));
    char line[]=" PWM\t1000 500 ";char *a[3];CHECK(lab_split(line,a,3)==3);CHECK(!strcmp(a[0],"PWM")&&!strcmp(a[1],"1000")&&!strcmp(a[2],"500"));
    char overflow[]="a b c d";CHECK(lab_split(overflow,a,3)==-1);
    for(int s=0;s<LAB_SHAPE_COUNT;s++)CHECK(lab_shape_parse(lab_shape_name((enum lab_shape)s))==s);
    CHECK(lab_shape_parse("NOPE")==-1);
}
static void pwm_test(void){
    struct lab_pwm p;CHECK(!lab_pwm_plan(1,500,&p));CHECK(!lab_pwm_plan(1001,500,&p));CHECK(!lab_pwm_plan(1000,99,&p));CHECK(!lab_pwm_plan(1000,901,&p));CHECK(!lab_pwm_plan(UINT32_MAX,500,&p));
    for(uint32_t hz=2;hz<=1000;hz++)for(uint32_t d=100;d<=900;d+=25){
        CHECK(lab_pwm_plan(hz,d,&p));CHECK(p.period_ticks<=65536u);CHECK(p.high_ticks>=10u&&p.period_ticks-p.high_ticks>=10u);
        uint32_t diff=p.period_ticks*hz;CHECK(diff>=LAB_PWM_TICK_HZ-hz/2u&&diff<=LAB_PWM_TICK_HZ+hz/2u);
    }
    CHECK(lab_pwm_plan(1000,500,&p)&&p.period_ticks==100&&p.high_ticks==50);
}
static void shapes_test(void){
    struct lab_table t={0};CHECK(!lab_table_ready(&t));CHECK(!lab_table_begin(&t,1));CHECK(!lab_table_begin(&t,65));CHECK(lab_table_begin(&t,4));
    CHECK(!lab_table_set(&t,4,0));CHECK(!lab_table_set(&t,0,4096));CHECK(lab_table_set(&t,0,0));CHECK(lab_table_set(&t,1,4095));CHECK(lab_table_set(&t,2,2048));CHECK(!lab_table_ready(&t));CHECK(lab_table_set(&t,3,1024));CHECK(lab_table_ready(&t));
    CHECK(lab_shape_value(LAB_TABLE,0,&t)==0);CHECK(lab_shape_value(LAB_TABLE,16384,&t)==65535);CHECK(lab_shape_value(LAB_TABLE,32768,&t)==2048u*65535u/4095u);
    CHECK(lab_shape_value(LAB_SINE,16384,&t)==65535);CHECK(lab_shape_value(LAB_SINE,49152,&t)==0);CHECK(lab_shape_value(LAB_TRIANGLE,32768,&t)==65535);CHECK(lab_shape_value(LAB_SQUARE,32768,&t)==0);CHECK(lab_shape_value(LAB_SAW,65535,&t)==65535);CHECK(lab_shape_value(LAB_REVERSE,65535,&t)==0);
    for(int sh=0;sh<LAB_SHAPE_COUNT;sh++){
        struct lab_dac p={(enum lab_shape)sh,20,128,3967,0};CHECK(lab_dac_valid(&p,&t));
        for(uint32_t ph=0;ph<65536;ph++)CHECK(lab_shape_value((enum lab_shape)sh,ph,&t)<=65535);
        for(uint32_t phase=0;phase<=65535;phase+=4095){p.phase=phase;for(uint32_t i=0;i<80;i++){uint16_t v=lab_dac_value(&p,i,&t);CHECK(v>=128&&v<=3967);CHECK(v==lab_dac_value(&p,i+20,&t));}}
    }
    struct lab_dac p={LAB_SINE,19,128,3967,0};CHECK(!lab_dac_valid(&p,&t));p.period_ms=20;p.low=127;CHECK(!lab_dac_valid(&p,&t));p.low=128;p.high=3968;CHECK(!lab_dac_valid(&p,&t));p.high=3967;p.phase=65536;CHECK(!lab_dac_valid(&p,&t));p.phase=0;p.low=3000;p.high=2000;CHECK(!lab_dac_valid(&p,&t));p.low=500;p.high=500;CHECK(lab_dac_value(&p,5,&t)==500);
    CHECK(lab_table_begin(&t,64));for(unsigned i=0;i<64;i++)CHECK(lab_table_set(&t,i,(i*123)%4096));CHECK(lab_table_ready(&t));
}
static void good(struct lab_gate *g,uint32_t now){for(unsigned i=0;i<LAB_MONITOR_BLOCK;i++)lab_gate_sample(g,2000,now);}
static void gate_test(void){
    struct lab_gate g;lab_gate_init(&g);CHECK(!g.armed&&g.mode==LAB_IDLE);CHECK(!lab_gate_arm(&g,100,0));CHECK(!lab_gate_start(&g,LAB_PWM,0));
    CHECK(!lab_gate_limits(&g,2000,2001));CHECK(!lab_gate_limits(&g,100,4096));CHECK(lab_gate_limits(&g,100,3900));CHECK(!lab_gate_arm(&g,100,0));good(&g,0);
    CHECK(!lab_gate_arm(&g,99,0));CHECK(!lab_gate_arm(&g,30001,0));CHECK(lab_gate_arm(&g,100,0));CHECK(!lab_gate_limits(&g,0,4095));CHECK(lab_gate_start(&g,LAB_PWM,0));CHECK(!lab_gate_start(&g,LAB_DAC,1));
    lab_gate_sample(&g,4000,2);CHECK(g.fault==LAB_VOLTAGE&&!g.armed&&g.mode==LAB_IDLE);CHECK(!lab_gate_clear(&g,2));good(&g,3);CHECK(lab_gate_clear(&g,3));CHECK(lab_gate_arm(&g,100,3));CHECK(lab_gate_start(&g,LAB_DAC,4));
    CHECK(lab_gate_tick(&g,40));CHECK(g.fault==LAB_MONITOR);good(&g,41);CHECK(lab_gate_clear(&g,41));CHECK(lab_gate_arm(&g,100,41));CHECK(lab_gate_start(&g,LAB_PWM,42));good(&g,140);CHECK(!lab_gate_tick(&g,140));CHECK(lab_gate_tick(&g,141));CHECK(!g.fault&&!g.armed);
    good(&g,UINT32_MAX-50);CHECK(lab_gate_arm(&g,100,UINT32_MAX-50));CHECK(lab_gate_start(&g,LAB_DAC,UINT32_MAX-49));good(&g,48);CHECK(!lab_gate_tick(&g,48));CHECK(lab_gate_tick(&g,49));CHECK(!g.armed);
    g.rate=10;good(&g,60);CHECK(!lab_gate_arm(&g,100,60));g.rate=1000;good(&g,60);CHECK(lab_gate_arm(&g,100,60));lab_gate_trip(&g,LAB_DMA);good(&g,61);CHECK(!lab_gate_clear(&g,61));lab_gate_trip(&g,LAB_VOLTAGE);CHECK(g.fault==LAB_DMA);CHECK(!lab_gate_arm(&g,100,61));
}
int main(void){parse_test();pwm_test();shapes_test();gate_test();printf("PASS: %u assertions in 4 suites (host ASan/UBSan; no physical hardware)\n",checks);return 0;}
