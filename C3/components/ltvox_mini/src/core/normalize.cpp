// UTF-16 scratch is used only while the acoustic stream is idle.
#include "normalize.inc"
#if defined(__wasm__)
inline void* operator new(size_t,void *p) noexcept {return p;}
#else
#include <new>
#endif
namespace {
// The decoded input is dead before the UTF-8 pass. Reusing its
// storage leaves room for all 1024 clean-byte boundaries and tags.
struct Source { char16_t src[1026],digits[1026]; };
struct Output { char text[3*1536+1]; };
struct Scratch {
    char16_t norm[1538];
    union { Source input; Output out; };
};
static_assert(sizeof(Scratch)<=7700,"normalizer exceeds its frontend budget");
}
extern "C" int ltmini_prepare(void *memory,size_t room,const char *input,size_t size,
                              const char **output,LtControls *ctrl){
    if(room<sizeof(Scratch))return -4;
    auto *buf=new(memory) Scratch;
    auto *in=new(&buf->input) Source;
    ltv_text::Normalizer normalizer(in->src,buf->norm,in->digits,1024,1536,true);
    if(ctrl->count)normalizer.controls=ctrl;
    int n=normalizer.expand(input,size);
    if(n<0)return n;
    auto *out=new(&buf->out) Output;
    char *p=out->text;
    for(int i=0;i<n;i++){
        if(ctrl->count)s64_move(ctrl,(unsigned)i,(unsigned)(p-out->text));
        unsigned c=buf->norm[i];
        if(c<128)*p++=(char)c;
        else {
            if(c>=2048){
                *p++=(char)(224|(c>>12));
                *p++=(char)(128|((c>>6)&63));
            }else *p++=(char)(192|(c>>6));
            *p++=(char)(128|(c&63));
        }
    }
    if(ctrl->count){
        s64_move(ctrl,1536,(unsigned)(p-out->text));
        ctrl->next=0;
    }
    *p=0; *output=out->text;
    return n;
}
