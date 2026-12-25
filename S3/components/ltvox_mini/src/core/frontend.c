/* UTF-8 -> 505 model symbols. All input storage is bounded and reclaimed
   before neural inference. Text and PCM are supplied by the caller. */
#include "tts.h"
#include <string.h>
#define TRY(call) do{int rc_=(call);if(rc_)return rc_;}while(0)
static int add(S64Tts *t,unsigned raw){
    if(t->count>=S64_MAX_IDS)return S64_ELIMIT;
    int id=s64_model_id(&t->voice,raw);
    if(id<0)return S64_EPHONE;
    t->control[t->count]=t->work.front.controls.value;
    t->ids[t->count++]=(uint16_t)id;
    return 0;
}
static int dial_join(S64Tts *t){
    if(t->count>=S64_MAX_IDS)return S64_ELIMIT;
    t->control[t->count]=t->work.front.controls.value;
    t->ids[t->count++]=S64_DIAL_JOIN;
    return 0;
}
static int pause_id(S64Tts *t){
    if(t->count&&t->ids[t->count-1]>3)return add(t,3);
    return 0;
}
#include "context_rules.h"
#include "mandarin.inc"
static int letter(int c){return (c>='A'&&c<='Z')||(c>='a'&&c<='z');}
static int digit(int c){return c>='0'&&c<='9';}
static int lower(int c){return c>='A'&&c<='Z'?c+32:c;}
#include "tech.inc"
static int utf(const char *str,uint32_t *value){
    const uint8_t *s=(const uint8_t*)str;
    unsigned first=s[0];
    if(first<128){*value=first;return 1;}
    if(first<194||first>244)return -1;
    int n=first<224?2:first<240?3:4;
    unsigned cp=first&((1u<<(7-n))-1u);
    for(int j=1;j<n;j++){
        if((s[j]&192)!=128)return -1;
        cp=(cp<<6)|(s[j]&63u);
    }
    if((n==3&&cp<2048)||(n==4&&cp<65536)||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))return -1;
    *value=cp;return n;
}
#include "mobile.inc"
#undef WORD
static int han(uint32_t c){return c>=0x4e00u&&c<=0x9fffu;}
static int boundary(uint32_t c){return c<65536&&oneof((uint16_t)c,u"，、。！？；：\r\n");}
// Returned by the normalizer only after checking the syllable and its target.
// Keep the original character inside its word, even when its reading is pinned.
static int pin_start(const char *p,int expanded){
    return expanded && *p=='[' && p[1]=='*' && p[2]=='#';
}
extern int ltmini_prepare(void *,size_t,const char *,size_t,const char **,unsigned *,LtControls *);
static int encode_part(S64Tts *t,const char *text,unsigned *lang){
    if(!text||!t)return S64_ETEXT;
    int has_han=0,has_measure=0,has_latin=0,has_symbol=0,needs_unicode=0;
    for(const char *p=text;*p;){
        uint32_t c;int k=utf(p,&c);
        if(k<0)return S64_ETEXT;
        if(han(c))has_han=1;
        if(letter((int)c))has_latin=1;
        if((c>=0xff21&&c<=0xff3a)||(c>=0xff41&&c<=0xff5a))has_latin=needs_unicode=1;
        if(c==0x2019||c==0x2018||c==0x2011)needs_unicode=1;
        /* Route isolated Wi-Fi variants through the existing WiFi rule.
           Ordinary ASCII sentences normally skip normalization. */
        if((c=='-'||c==' '||c==0xff0d||c==0x2010||c==0x2013||c==0x2014||c==0x2212) &&
           p-text>=2&&lower(p[-2])=='w'&&lower(p[-1])=='i'&&(p-text==2||!letter(p[-3]))&&
           lower(p[k])=='f'&&lower(p[k+1])=='i'&&!letter(p[k+2]))needs_unicode=1;
        if(c=='.'&&p>text&&letter(p[-1])&&letter(p[1])&&p[2]=='.'&&letter(p[3]))
            needs_unicode=1;
        if(c=='@'||c==':'||c=='_'||c=='/'||c=='\\')has_symbol=1;
        if(c==0x20bb7)needs_unicode=1;
        if((c=='['&&p[1]=='*')||c==0xff3b)needs_unicode=1;
        if(digit((int)c)||(c>=0xff10&&c<=0xff19)||c==0x00b0||c==0x2103||c==0x2109)has_measure=1;
        p+=k;
    }
    const char *p=text;
    S64Text *front=&t->work.front;
    LtControls *c=&front->controls;
    const int expand=*lang || needs_unicode || has_measure || (has_symbol&&has_latin&&has_han);
    if(expand){
        int rc=ltmini_prepare(front->normalized,sizeof(front->normalized),text,strlen(text),&p,lang,c);
        if(rc<0)return rc==-4?S64_ELIMIT:rc==-5?S64_ECHAR:S64_ETEXT;
    }
    // Non-expanded numbers and units have their own Han-run constructor.
    // The stream reuses this memory, so never inherit a pin from a past run.
    if(!expand)memset(t->work.front.pinned,0,sizeof(t->work.front.pinned));
    front->han_start=NULL;
    c->base=p;
    s64_at(c,p);
    t->count=0;TRY(add(t,1));
    while(*p){
        s64_at(c,p);
        uint32_t cp=0;int k=utf(p,&cp);
        if(han(cp)||pin_start(p,expand)){
            int n=0;
            front->han_start=p;
            while(*p){
                unsigned pin=0;
                if(pin_start(p,expand)){
                    p+=3;
                    for(int j=0;j<4;j++){
                        int h=(unsigned char)*p++;
                        if(!digit(h)&&(h<'a'||h>'f'))return S64_ETEXT;
                        pin=(pin<<4)|(unsigned)(digit(h)?h-'0':h-'a'+10);
                    }
                    if(*p++!=']'||!pin)return S64_ETEXT;
                }
                k=utf(p,&cp);
                if(k<=0||!han(cp)){if(pin)return S64_ETEXT;break;}
                if(n>=S64_ZH_RUN)return S64_ELIMIT;
                t->work.front.pinned[n]=(uint16_t)pin;
                t->work.front.han[n++]=(uint16_t)cp;p+=k;
            }
            TRY(chinese(t,n));
            front->han_start=NULL;
        }else if(expand&&cp==31){TRY(dial_join(t));p+=k;}
        else if(boundary(cp)){TRY(pause_id(t));p+=k;}
        else{
            const char *start=p;int eng=0;
            while(*p&&(k=utf(p,&cp))>0&&!han(cp)&&!boundary(cp)){
                if(pin_start(p,expand))break;
                if(letter((int)cp))eng=1;
                p+=k;
            }
            if(!expand){TRY(mixed_run(t,text,start,&p,eng,has_han));}
            else if(eng){TRY(english(t,start,p));}
            else for(const char *it=start;it<p;it++){
                s64_at(c,it);
                if(strchr(".,!?;:",(unsigned char)*it))TRY(pause_id(t));
            }
        }
    }
    if(t->ids[t->count-1]==3)t->count--;
    if(t->count==1)return S64_ETEXT;
    return add(t,2);
}

/* Commit language and overrides only after a successful encode. A smaller
 * retry must begin with exactly the same state as the first attempt. */
int s64_encode_window(S64Tts *t,unsigned *lang){
    unsigned next=*lang;
    int rc=encode_part(t,t->work.front.input,&next);
    if(!rc){
        *lang=next;
        t->active=s64_end(&t->work.front.controls);
    }
    return rc;
}
int s64_encode_scoped(S64Tts *t,const char *text,size_t n,unsigned *lang){
    if(!t||!text)return S64_ETEXT;
    S64Text *f=&t->work.front;
    size_t used;
    s64_strip(&f->controls,f->input,text,n,t->active,&used);
    if(used!=n)return S64_ELIMIT;
    return s64_encode_window(t,lang);
}
int s64_encode_n(S64Tts *t,const char *text,size_t n){
    unsigned lang=0;
    if(t){t->active=0;t->pitch=0;t->pause_q16=S64_SPEED_ONE;}
    return s64_encode_scoped(t,text,n,&lang);
}
int s64_encode(S64Tts *t,const char *text){
    return text ? s64_encode_n(t,text,strlen(text)) : S64_ETEXT;
}
