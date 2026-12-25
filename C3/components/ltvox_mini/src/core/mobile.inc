/* Read a mainland mobile number as an identifier, not a large cardinal.
   Caller already validated UTF-8. Sign and separators are never spoken.
   Exact 3-4-4 grouping stops a product code or a longer identifier being
   treated as a mobile tail. Group-local tones are independent of context. */
static int utf(const char *,uint32_t *);
static int tel_digit(uint32_t x){
    if(x>='0'&&x<='9')return (int)(x-'0');
    if(x>=0xff10&&x<=0xff19)return (int)(x-0xff10);
    return -1;
}
static int tel_sep(uint32_t x){
    return x==' '||x=='-'||x==9||x==0xff0d||x==0x3000||x==0xa0||x==0x2011||x==0x2013;
}
static const char *tel_number(const char *p,const char *end,uint8_t *digits,int *country){
    if(p>=end)return NULL;
    uint32_t c;
    int k=utf(p,&c);
    int cc=(c=='+'||c==0xff0b);
    if(!cc&&tel_digit(c)!=1&&tel_digit(c)!=8)return NULL;
    if(cc)p+=k;
    int has_cc=cc||tel_digit(c)==8,offset=has_cc?2:0;
    for(int j=-offset;j<11;j++){
        if(p>=end)return NULL;
        k=utf(p,&c);
        if((j==0&&has_cc)||j==3||j==7){
            while(tel_sep(c)){
                if((p+=k)>=end)return NULL;
                k=utf(p,&c);
            }
        }
        int d=tel_digit(c);
        if(d<0||(j==-2&&d!=8)||(j==-1&&d!=6)||(j==0&&d!=1)||(j==1&&d<3))return NULL;
        digits[j+offset]=(uint8_t)d;p+=k;
    }
    if(p<end){
        utf(p,&c);
        if(tel_digit(c)>=0)return NULL;
    }
    *country=offset;
    return p;
}
static int say_mobile(S64Tts *t,const uint8_t *digits,int offset,int en){
    for(int j=-offset;j<11;j++){
        const uint8_t *here=digits+(j+offset);
        unsigned digit=*here;
        int pause=(j==0&&offset)||j==3||j==7;
        /* Match the normalized Mandarin path, but keep English pauses. */
        if(!en&&j>0&&digit==here[-1])pause=1;
        if(pause)TRY(en?pause_id(t):dial_join(t));
        if(en)TRY(WORD(ones[digit]));
        else{
            S64Phones a;
            uint16_t ch=u"零幺二三四五六七八九"[digit];
            if(!s64_phones(&t->voice,s64_char(&t->voice,ch),&a))return S64_ECHAR;
            if(a.initial)TRY(add(t,6u*a.initial));
            TRY(add(t,6u*a.final_id+a.tone));
        }
    }
    return 0;
}
/* Normal runs retain their English or Han behavior. Only validated
   identifiers break out. Both halves of a run use its language context. */
static int plain_run(S64Tts *t,const char *start,const char *end,int eng){
    if(eng)return english(t,start,end);
    while(start<end){
        s64_at(&t->work.front.controls,start);
        uint32_t c=0;
        int k=utf(start,&c);
        if(tel_digit(c)>=0){
            int n=0;
            do{
                if(n>=S64_ZH_RUN)return S64_ELIMIT;
                t->work.front.han[n++]=u"零一二三四五六七八九"[tel_digit(c)];
                start+=k;
            }while(start<end&&(k=utf(start,&c))>0&&tel_digit(c)>=0);
            TRY(chinese(t,n));
        }else{
            if(c<=127&&strchr(".,!?;:",(int)c))TRY(pause_id(t));
            start+=k;
        }
    }
    return 0;
}
#include "numbers.inc"
static int mixed_run(S64Tts *t,const char *lo,const char *start,const char **after,int latin,int han_context){
    const char *span=start,*end=*after;
    int last_digit=0,eng=latin||!han_context;
    int zh_units=han_context||(latin&&spec_only(start,end));
    while(start<end){
        uint32_t c;int k=utf(start,&c);
        if(!last_digit&&(c=='+'||c==0xff0b||tel_digit(c)==1||tel_digit(c)==8)){
            uint8_t d[13];int cc;
            const char *q=tel_number(start,end,d,&cc);
            if(q){
                TRY(plain_run(t,span,start,eng));
                s64_at(&t->work.front.controls,start);
                TRY(say_mobile(t,d,cc,latin&&!han_context));
                span=start=q;last_digit=1;continue;
            }
        }
        if(zh_units&&letter((int)c)&&(start==span||!letter(start[-1]))){
            const uint16_t *label=NULL;
            const char *q=unit_word(start,end,&label);
            if(q&&lower(q[-1])=='z'){
                TRY(plain_run(t,span,start,eng));
                s64_at(&t->work.front.controls,start);
                int n=0;
                while(*label)t->work.front.han[n++]=*label++;
                TRY(chinese(t,n));
                span=start=q;last_digit=0;continue;
            }
        }
        if(zh_units&&!last_digit&&(tel_digit(c)>=0||c=='-'||c=='+')){
            ZNumber z;
            const char *q=znumeric(lo,start,end,latin,han_context,&z);
            if(q){
                TRY(plain_run(t,span,start,eng));
                s64_at(&t->work.front.controls,start);
                TRY(zsay(t,&z,after));
                span=start=q;last_digit=1;continue;
            }
        }
        last_digit=tel_digit(c)>=0;
        start+=k;
    }
    return plain_run(t,span,end,eng);
}
