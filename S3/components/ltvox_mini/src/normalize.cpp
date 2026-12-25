// UTF-16 scratch is used only while the acoustic stream is idle.
#include "normalize.inc"
#include <new>
namespace {
// The decoded source is dead when the normalized UTF-8 output is written.
// Alias those two lifetimes to leave space for the inline event positions.
struct Source { char16_t src[1026],digits[1026]; };
struct Output { char text[3*1536+1]; };
struct Scratch {
    char16_t norm[1538];
    union { Source input; Output out; };
};
static_assert(sizeof(Scratch)<=7700,"normalization scratch exceeds the frontend budget");
}
extern "C" int ltmini_prepare(void *memory,size_t room,const char *input,size_t size,
                              const char **output,unsigned *lang,LtControls *ctrl){
    if(room<sizeof(Scratch))return -4;
    auto *buf=new(memory) Scratch;
    auto *in=new(&buf->input) Source;
    ltv_text::Normalizer normalizer(in->src,buf->norm,in->digits,1024,1536,true);
    if(ctrl->count)normalizer.controls=ctrl;
    normalizer.priority=(int)*lang;
    int n=normalizer.expand(input,size);
    if(n<0)return n;
    *lang=(unsigned)normalizer.priority;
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
