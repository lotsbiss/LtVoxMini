/* Inline controls never reach the tokenizer. During normalization, translate
 * just the boundaries that have controls, leaving the input words intact. */
#ifndef LTVOX_MINI_CONTROLS_H
#define LTVOX_MINI_CONTROLS_H
#include <stdint.h>
#include <stddef.h>

enum { LT_TEXT_BYTES = 1024, LT_SPEED_MASK = 31, LT_TONE_SHIFT = 5, LT_PAUSE_SHIFT = 9 };
typedef struct {
    uint16_t at, value;
} LtChange;
typedef struct {
    const char *base;
    uint16_t count, next, value;
    /* One entry per distinct byte boundary, including both ends. */
    LtChange changes[LT_TEXT_BYTES+1];
} LtControls;

/* The three fields contain level + 1. Zero means use the request default.
 * Never consume a partial, out-of-range or unrecognized bracketed string. */
static inline unsigned s64_parse_control(const char *p,size_t left,uint16_t *value){
    if(left<3 || *p!='[')return 0;
    if(p[1]=='r' && p[2]==']'){*value=0;return 3;}
    if(left<4 || (unsigned)(p[2]-'0')>9u)return 0;
    unsigned v=(unsigned)(p[2]-'0'),n=4;
    if(p[3]!=']'){
        if(left<5 || !v || (unsigned)(p[3]-'0')>9u || p[4]!=']')return 0;
        v=10*v+(unsigned)(p[3]-'0');
        n=5;
    }
    unsigned mask,shift;
    if(p[1]=='s' && v<=30){mask=LT_SPEED_MASK;shift=0;}
    else if(p[1]=='t' && v<=10){mask=15;shift=LT_TONE_SHIFT;}
    else if(p[1]=='p' && v<=10){mask=15;shift=LT_PAUSE_SHIFT;}
    else return 0;
    *value=(uint16_t)((*value & ~(mask<<shift)) | ((v+1)<<shift));
    return n;
}

/* Strip at most one frontend window. Keep the physical byte count separate
 * so tags do not change long-input split points. A retry is transactional. */
static inline size_t s64_strip_limit(LtControls *c,char *out,const char *raw,size_t size,
                               uint16_t active,size_t *used,size_t limit){
    if(limit>LT_TEXT_BYTES)limit=LT_TEXT_BYTES;
    size_t i=0,n=0;
    c->count=c->next=0;
    c->value=active;
    while(i<size){
        if(raw[i]=='['){
            unsigned k=s64_parse_control(raw+i,size-i,&active);
            if(k){
                if(!n)c->value=active;
                else{
                    if(!c->count || c->changes[c->count-1].at!=n)++c->count;
                    c->changes[c->count-1].at=(uint16_t)n;
                    c->changes[c->count-1].value=active;
                }
                i+=k;
                continue;
            }
        }
        if(n==limit)break;
        out[n++]=raw[i++];
    }
    out[n]=0;
    *used=i;
    return n;
}

static inline size_t s64_strip(LtControls *c,char *out,const char *raw,size_t size,
                               uint16_t active,size_t *used){
    return s64_strip_limit(c,out,raw,size,active,used,LT_TEXT_BYTES);
}

/* Translate the chosen clean split back to the caller's UTF-8 input. */
static inline size_t s64_raw_bytes(const char *p,size_t size,size_t n){
    size_t i=0;
    uint16_t dummy=0;
    while(i<size && n){
        unsigned k=s64_parse_control(p+i,size-i,&dummy);
        if(k)i+=k;
        else {++i;--n;}
    }
    return i;
}

static inline uint16_t s64_end(const LtControls *c){
    return c->count ? c->changes[c->count-1].value : c->value;
}

/* Each pass is monotone. An event inside an indivisible token (e.g. a
 * number expanded into words) takes effect at the next stable boundary. */
static inline void s64_move(LtControls *c,unsigned index,unsigned out){
    while(c->next<c->count && c->changes[c->next].at<=index)
        c->changes[c->next++].at=(uint16_t)out;
}
static inline void s64_at(LtControls *c,const char *p){
    if(c->next<c->count){
        size_t at=(size_t)(p-c->base);
        while(c->next<c->count && c->changes[c->next].at<=at)
            c->value=c->changes[c->next++].value;
    }
}
#endif
