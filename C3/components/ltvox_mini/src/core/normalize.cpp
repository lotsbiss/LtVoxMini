// UTF-16 scratch is used only while the acoustic stream is idle.
#include "normalize.inc"
#if defined(__wasm__)
inline void* operator new(size_t,void *p) noexcept {return p;}
#else
#include <new>
#endif
namespace {
struct Scratch {
    char16_t src[1026],norm[1538],digits[1026];
    char text[3*1536+1];
};
}
extern "C" int ltmini_prepare(void *memory,size_t room,const char *input,size_t size,
                              const char **output){
    if(room<sizeof(Scratch))return -4;
    auto *buf=new(memory) Scratch;
    ltv_text::Normalizer normalizer(buf->src,buf->norm,buf->digits,1024,1536,true);
    int n=normalizer.expand(input,size);
    if(n<0)return n;
    char *p=buf->text;
    for(int i=0;i<n;i++){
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
    *p=0; *output=buf->text;
    return n;
}
