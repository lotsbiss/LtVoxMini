#include "s64_flash.h"
#include <string.h>

enum {
    HEAD = 20, DIRECT = 0x5200 * 11 / 8,
    DIRECTORY = 257 * 2, MAP_BYTES = 752 / 8,
    HAN_BYTES = DIRECT + 412 * 2
};
static unsigned le16(const uint8_t *p) {
    return p[0] + (unsigned)p[1] * 256u;
}

/* Reflected CRC-32. Two table iterations consume one byte. */
static uint32_t payload_crc(const uint8_t *p, const uint8_t *end) {
    static const uint32_t nibble[16] = {
        0x00000000,0x1db71064,0x3b6e20c8,0x26d930ac,
        0x76dc4190,0x6b6b51f4,0x4db26158,0x5005713c,
        0xedb88320,0xf00f9344,0xd6d6a3e8,0xcb61b38c,
        0x9b64c2b0,0x86d3d2d4,0xa00ae278,0xbdbdf21c
    };
    uint32_t value = UINT32_MAX;
    for (; p != end; ++p) {
        value ^= *p;
        value = nibble[value & 15] ^ (value >> 4);
        value = nibble[value & 15] ^ (value >> 4);
    }
    return ~value;
}

/* Offsets into the bit stream must be monotone. The word decoder also
 * checks its per-entry bit budget before it consumes an optional field. */
static int valid_dictionary(const S64View *v) {
    const uint8_t *index = v->words;
    if (le16(index)) return 0;
    for (unsigned bin = 0; bin < 256; ++bin, index += 2)
        if (le16(index + 2) < le16(index)) return 0;
    if (le16(index) != (unsigned)(v->lists - v->words) - DIRECTORY) return 0;

    const uint8_t *part = v->lists;
    for (unsigned list = 0; list < 3; ++list) {
        if (v->map - part < 3) return 0;
        unsigned bytes = le16(part+1), entries = part[0];
        part += 3;
        if (bytes > (unsigned)(v->map - part)) return 0;
        while (entries--) {
            if (!bytes) return 0;
            unsigned span = 1u + 2u * part[0];
            if (span > bytes) return 0;
            bytes -= span;
            part += span;
        }
        if (bytes) return 0;
    }
    if (part != v->map) return 0;
    unsigned rows = 0;
    for (unsigned i = 0; i < MAP_BYTES; ++i)
        for (unsigned bits = v->map[i]; bits; bits &= bits - 1) ++rows;
    return rows == 505;
}

unsigned s64_bytes(const S64View *v, unsigned section) {
    if (!v || !v->model || section > S64_MAP) return 0;
    const uint8_t *sizes = v->model - (HEAD - 4);
    return le16(sizes + 2*section) << (section == S64_MODEL ? 2 : 0);
}

int s64_open(S64View *v, const void *blob, size_t size) {
    const uint8_t *b = (const uint8_t *)blob;
    if (!v || !b || size < HEAD) return 0;
    if (memcmp(b, "S66F", 4) || le16(b+14)) return 0;

    /* Only the first section is counted in four-byte words. All bounds
     * below fit size_t on every supported (32- and 64-bit) target. */
    unsigned model = le16(b+4)*4, words = le16(b+8), lists = le16(b+10);
    if (model < 4 || words < DIRECTORY || lists < 9 ||
        le16(b+6) != HAN_BYTES || le16(b+12) != MAP_BYTES) return 0;
    if (size != HEAD + model + HAN_BYTES + words + lists + MAP_BYTES) return 0;
    if (memcmp(b+HEAD, "BI26", 4)) return 0;
    uint32_t expected = le16(b+16) | ((uint32_t)le16(b+18) << 16);
    if (payload_crc(b+HEAD, b+size) != expected) return 0;

    S64View sections;
    sections.model = b + HEAD;
    sections.han = sections.model + model;
    sections.words = sections.han + HAN_BYTES;
    sections.lists = sections.words + words;
    sections.map = sections.lists + lists;
    if (!valid_dictionary(&sections)) return 0;
    *v = sections;
    return 1;
}

uint16_t s64_char(const S64View *v,uint32_t cp){
    uint32_t i=cp-0x4e00u;
    if(i>=0x5200u) return 0;
    uint32_t bit=i*11u;
    const uint8_t *p=v->han+(bit>>3);
    uint32_t x=le16(p);
    if((bit&7u)>5u) x|=(uint32_t)p[2]<<16;
    return (uint16_t)((x>>(bit&7u))&2047u);
}
int s64_phones(const S64View *v,uint16_t code,S64Phones *out){
    if(!code||code>2044u) return 0;
    unsigned base=code<=2040u?(code-1u)/5u:408u+code-2041u;
    out->initial=v->han[DIRECT+2*base];
    out->final_id=v->han[DIRECT+2*base+1];
    out->tone=(uint8_t)(code<=2040u?1u+(code-1u)%5u:1u);
    return 1;
}
/* Little-endian bit fields, at most 26 bits. No unaligned loads or speculative overreads. */
static unsigned get(const uint8_t *data,unsigned pos,unsigned n){
    unsigned y=0,used=0;
    while(used<n){
        unsigned shift=pos&7u, k=8u-shift;
        if(k>n-used) k=n-used;
        y|=(((unsigned)data[pos>>3]>>shift)&((1u<<k)-1u))<<used;
        pos+=k;used+=k;
    }
    return y;
}
unsigned s64_match(const S64View *v,const uint16_t *text,size_t n,
                   unsigned layer,uint16_t out[S64_MAX_WORD]){
    if(n<2||layer>1) return 0;
    unsigned a=text[0]-0x4e00u,b=text[1]-0x4e00u;
    if(a>=0x5200u||b>=0x5200u)return 0;
    unsigned bin=((a*131u)^b)&255u;
    const uint8_t *d=v->words+2u*bin,*p=v->words+DIRECTORY;
    unsigned pos=le16(d)*8u,stop=le16(d+2)*8u;
    if(stop>(s64_bytes(v,S64_WORDS)-DIRECTORY)*8u)return 0;
    while(pos+26u<=stop){
        unsigned head=get(p,pos,26),len=2u+((head>>22)&7u);
        pos+=26;
        if(len>S64_MAX_WORD || pos+(len-2)*15u+len>stop)return 0;
        int hit=(head&0x3fffffu)==(a|((b>>8)<<15));
        hit=hit&&((head>>25)==layer)&&(len<=n);
        if(hit){
            for(unsigned i=2;i<len;i++){
                if(get(p,pos+15u*(i-2),15)+0x4e00u!=text[i]){hit=0;break;}
            }
        }
        pos+=15u*(len-2);
        unsigned mask=get(p,pos,len);
        pos+=len;
        for(unsigned i=0;i<len;i++){
            if((mask>>i)&1u){
                if(pos+3u>stop)return 0;
                unsigned tone=get(p,pos,3);pos+=3;
                if(tone){
                    if(hit){
                        unsigned code=s64_char(v,text[i]);
                        if(!code||code>2040||tone>5)return 0;
                        out[i]=(uint16_t)(((code-1)/5)*5+tone);
                    }
                }else{
                    if(pos+11u>stop)return 0;
                    if(hit)out[i]=(uint16_t)get(p,pos,11);
                    pos+=11;
                }
            }else if(hit) out[i]=s64_char(v,text[i]);
        }
        if(hit)return len;
    }
    return 0;
}
int s64_model_id(const S64View *v,unsigned raw){
    if(raw>=752u||!(v->map[raw>>3]&(1u<<(raw&7u))))return -1;
    int count=0;
    for(unsigned j=0;j<=raw/8u;j++){
        unsigned x=v->map[j];
        if(j==raw/8u)x&=(1u<<(raw&7u))-1u;
        x=x-((x>>1)&0x55u);
        x=(x&0x33u)+((x>>2)&0x33u);
        count+=(int)((x+(x>>4))&15u);
    }
    return count;
}
const uint8_t *s64_list_next(const S64View *v,unsigned list,unsigned *cursor,unsigned *nchars){
    if(list>2)return NULL;
    const uint8_t *p=v->lists;
    size_t left=s64_bytes(v,S64_LISTS);
    for(unsigned i=0;;i++){
        if(left<3)return NULL;
        unsigned len=le16(p+1);
        if(len+3>left)return NULL;
        if(i==list){
            if(*cursor>=len)return NULL;
            const uint8_t *q=p+3+*cursor;
            unsigned step=1u+2u*q[0];
            if(step>len-*cursor)return NULL;
            *cursor+=step;
            *nchars=q[0];
            return q+1;
        }
        p+=len+3;left-=len+3;
    }
}
