/* Link actual B production objects + hardware-only stubs supplied by test build.
 * Initialize B using its real init path before calling D_DataCases.
 * Never provide fake V17_* functions.  Return nonzero on contract failure. */
#include "vehicle_v17_contract.h"
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <limits.h>
static int failed;
#define CHECK(x) do {if(!(x)){++failed;fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);}}while(0)
static int same(const V17Config *a,const V17Config *b){
    for(unsigned i=0;i<2;i++){
        const V17Wheel *x=&a->wheel[i],*y=&b->wheel[i];
        if(x->motor_id!=y->motor_id||x->encoder_id!=y->encoder_id||x->drive_polarity!=y->drive_polarity||x->encoder_sign!=y->encoder_sign||x->cpr!=y->cpr)return 0;
    }
    return a->remote_limit==b->remote_limit&&a->wheel_verified==b->wheel_verified&&a->encoder_verified==b->encoder_verified;
}
int D_DataCases(void){
    V17Config c,bad;V17ConfigStatus a,b;V17Wheel w;int32_t start[2]={0,0},end[2]={0,-6500};
    failed=0;V17_DataDefaults(&c);CHECK(c.remote_limit==300);
    CHECK(c.wheel[0].motor_id!=c.wheel[1].motor_id);
    CHECK(c.wheel[0].encoder_id!=c.wheel[1].encoder_id);
    CHECK(V17_DataApply(&c)==V17_OK);V17_GetConfig(&a);
    bad=c;bad.remote_limit=501;CHECK(V17_DataApply(&bad)!=V17_OK);
    V17_GetConfig(&b);CHECK(a.generation==b.generation&&same(&a.active,&b.active));
    bad=c;bad.wheel[1].motor_id=bad.wheel[0].motor_id;CHECK(V17_DataApply(&bad)!=V17_OK);
    bad=c;bad.wheel[1].encoder_id=bad.wheel[0].encoder_id;CHECK(V17_DataApply(&bad)!=V17_OK);
    bad=c;bad.wheel[0].encoder_sign=0;CHECK(V17_DataApply(&bad)!=V17_OK);
    V17_GetConfig(&b);CHECK(a.generation==b.generation&&same(&a.active,&b.active));
    for(unsigned i=0;i<3;i++){const uint16_t caps[]={0,25,500};bad=c;bad.remote_limit=caps[i];CHECK(V17_DataApply(&bad)==V17_OK);V17_GetConfig(&b);CHECK(b.active.remote_limit==caps[i]);}
    w=c.wheel[0];CHECK(V17_EncoderCandidate(start,end,5,255,&w)==V17_OK);
    CHECK(w.encoder_id==1&&w.encoder_sign==-1&&w.cpr==1300);
    CHECK(w.motor_id==c.wheel[0].motor_id&&w.drive_polarity==c.wheel[0].drive_polarity);
    CHECK(V17_EncoderCandidate(start,end,5,1,&w)!=V17_OK);
    CHECK(V17_EncoderCandidate(start,end,0,255,&w)!=V17_OK);
    CHECK(V17_EncoderCandidate(start,end,11,255,&w)!=V17_OK);
    CHECK(V17_EncoderCandidate(start,start,5,255,&w)!=V17_OK);
    end[0]=100;CHECK(V17_EncoderCandidate(start,end,5,255,&w)!=V17_OK);
    end[0]=0;end[1]=65536;CHECK(V17_EncoderCandidate(start,end,1,255,&w)!=V17_OK);
    start[1]=INT32_MAX-10;end[1]=INT32_MIN+9;
    CHECK(V17_EncoderCandidate(start,end,1,255,&w)==V17_OK);
    CHECK(w.cpr==20&&w.encoder_sign==1);
    printf("D data contract failures=%d\n",failed);
    return failed?1:0;
}
