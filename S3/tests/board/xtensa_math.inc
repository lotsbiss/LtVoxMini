// Independent wide references for the S3 acceleration. This file is
// included only by the test image, at the end of the real vocoder TU.
static void check_narrow(void){
    static const int32_t edges[]={
        INT32_MIN,INT32_MIN+1,-1073741825,-1073741824,-1073741823,
        -536870913,-536870912,-536870911,-4097,-4096,-4095,-2,-1,
        0,1,2,4095,4096,4097,536870911,536870912,536870913,
        1073741823,1073741824,1073741825,INT32_MAX-1,INT32_MAX
    };
    const unsigned ne=sizeof(edges)/sizeof(edges[0]);
    for(unsigned i=0;i<ne*ne+65536;i++){
        int32_t x=i<ne*ne?edges[i%ne]:(int32_t)random_word();
        int32_t y=i<ne*ne?edges[i/ne]:(int32_t)random_word();
        REQUIRE(twice_sat(x)==sat((int64_t)x*2));
        REQUIRE(mix_add(x,y)==sat((int64_t)x+y));
        REQUIRE(mix_sub(x,y)==sat((int64_t)x-y));
        REQUIRE(mul30(x,y)==(int32_t)QROUND((int64_t)x*y,30));
        int64_t phi=(int64_t)x+y;
        uint32_t p=(uint32_t)QROUND(phi*683565276,25);
        uint64_t combined=(uint64_t)phi*683565276u+(UINT64_C(1)<<24)+(UINT64_C(1)<<46);
        REQUIRE((((p+0x200000u)>>22)^(uint32_t)(combined>>47))%1024u==0);
        unsigned delta=i<ne*ne?i:random_word()%(600u*65536u);
        REQUIRE((uint32_t)taper_q30(delta)==((uint64_t)delta<<14)/600u);
        delta=600u*65536u-1u-delta;
        REQUIRE((uint32_t)taper_q30(delta)==((uint64_t)delta<<14)/600u);
    }
    printf("NARROW PASS pairs=%u taper=%u\n",ne*ne+65536,2u*(ne*ne+65536));
}
static void check_pair(void){
    _Alignas(16) int16_t x[40];
    unsigned total=0,clipped=0;
    for(unsigned k=0;k<511;k++)for(unsigned mode=0;mode<8;mode++){
        int32_t sums[2];int64_t ref[2]={0};
        for(unsigned i=0;i<40;i++){
            x[i]=mode<2?((phase_map[k][i]<0)^mode?-17204:17204):
                 mode<4?((mode+i)&1?-17204:17204):
                 (int16_t)((int)(random_word()%34409u)-17204);
            ref[0]+=(int64_t)x[i]*phase_map[k][i];
            ref[1]+=(int64_t)x[i]*phase_map[k+1][i];
        }
        ltvox_mini_phase9_pair(sums,x,phase_map[k]);
        REQUIRE(sums[0]==ref[0] && sums[1]==ref[1]);
        int32_t a=sat(2*ref[0]),b=sat(2*ref[1]);
        if(a==INT32_MIN || a==INT32_MAX)clipped++;
        unsigned u=mode<3?(mode==0?0:mode==1?0x80000u:0xfffffu):random_word()&0xfffffu;
        REQUIRE(phase_at(x,(k<<20)|u)==a+QROUND(((int64_t)b-a)*u,20));
        total++;
    }
    printf("SIMD PAIR PASS pairs=%u clipped=%u\n",total,clipped);
}
void lt_s3_selftest(void){
    check_narrow();check_mid();check_phase();check_pair();
    check_spectrum();check_mix();check_span();puts("S3 NUMERIC PASS");
}
