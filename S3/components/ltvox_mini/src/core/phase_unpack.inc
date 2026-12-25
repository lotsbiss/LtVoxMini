// Unpack once into the same memory tier as the active context.
// Host builds store the unpacked matrix in a static array.
#include "phase_packed.inc"
#ifdef ESP_PLATFORM
#define phase_map s64_phase_map
#else
static int16_t phase_map[512][40] __attribute__((aligned(16)));
#endif
int s64_phase_init(void){
#ifdef ESP_PLATFORM
    if(!phase_map || ((uintptr_t)phase_map&15u))return 0;
#endif
    const uint8_t *p=phase_data,*end=phase_data+sizeof(phase_data);
    for(unsigned j=0;j<40;j++){
        int32_t prev=0;
        for(unsigned i=0;i<512;i+=16){
            if(p==end)return 0;
            unsigned n=*p++;
            if(n>16 || (size_t)(end-p)<2*n)return 0;
            uint32_t mask=(1u<<n)-1u,acc=0,used=0;
            for(unsigned k=0;k<16;k++){
                while(used<n){acc|=(uint32_t)(*p++)<<used;used+=8;}
                uint32_t q=acc&mask;
                acc>>=n;used-=n;
                prev+=(int32_t)(q>>1)^-(int32_t)(q&1);
                if(prev>32767 || prev< -32768)return 0;
                phase_map[i+k][j]=(int16_t)prev;
            }
        }
    }
    return p==end;
}
