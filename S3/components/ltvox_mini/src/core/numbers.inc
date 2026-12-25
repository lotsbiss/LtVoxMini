/* Number+unit as one spoken quantity. In mixed text and stand-alone
   specifications, prefer Chinese. A full English clause keeps its voice. */
static const char *unit_word(const char *p,const char *end,const uint16_t **name){
    const char *s=p;
    while(s<end&&letter((unsigned char)*s))s++;
    unsigned n=(unsigned)(s-p);
    if(n<2||n>4)return NULL;
    char key[5];
    for(unsigned i=0;i<n;i++)key[i]=(char)lower((unsigned char)p[i]);
    key[n]=0;
    static const struct {char key[5];const uint16_t *name;} list[]={
        {"hz",u"赫兹"},{"khz",u"千赫兹"},{"mhz",u"兆赫兹"},{"ghz",u"吉赫兹"},
        {"thz",u"太赫兹"},{"ms",u"毫秒"},{"us",u"微秒"},{"ns",u"纳秒"},
        {"db",u"分贝"},{"mv",u"毫伏"},{"ma",u"毫安"},{"mw",u"毫瓦"},
        {"kw",u"千瓦"},{"bit",u"位"},{"bits",u"位"},{"fps",u"帧每秒"}};
    for(unsigned i=0;i<sizeof(list)/sizeof(*list);i++){
        if(!strcmp(key,list[i].key)){*name=list[i].name;return s;}
    }
    return NULL;
}
static int spec_only(const char *p,const char *end){
    /* Initialisms and units can form a specification on their own. */
    while(p<end){
        if(!letter((unsigned char)*p)){p++;continue;}
        char buf[9];int n=0,cap=1;
        const char *a=p;
        while(p<end&&letter((unsigned char)*p)){
            if(n>=8)return 0;
            int ch=*p++;if(ch>='a')cap=0;
            buf[n++]=(char)lower(ch);
        }
        buf[n]=0;
        const uint16_t *label=NULL;
        if(!unit_word(a,p,&label)&&!initialism(buf,n,cap))return 0;
    }
    return 1;
}
/* Numeric text normalization. Keep the decimal spelling in a small array
   and collect groups of four, without uint64 division or a second lexicon. */
typedef struct {
    const uint16_t *unit;
    uint8_t d[36];
    unsigned n,all,serial,percent,sign,join;
} ZNumber;
static const char *zskip(const char *p,const char *end){
    while(p<end&&(*p==' '||*p=='\t'||*p=='*'||*p=='_'))p++;
    return p;
}
static const char *znumeric(const char *lo,const char *p,const char *end,int latin,int han_context,ZNumber *z){
    const char *begin=p;
    uint32_t cp;
    int k;
    z->unit=NULL;
    z->n=z->percent=z->sign=z->join=0;
    if(p<end&&(*p=='-'||*p=='+')){
        if(p>lo&&digit((unsigned char)p[-1]))return NULL;
        z->sign=*p=='-'?1:2;
        p++;
    }
    if(p>=end||(begin>lo&&(letter((unsigned char)begin[-1])||begin[-1]=='$')))return NULL;
    unsigned segment=0,grouped=0;
    while(p<end){
        k=utf(p,&cp);
        int d=tel_digit(cp);
        if(d>=0){
            if(z->n>=sizeof(z->d))return NULL;
            z->d[z->n++]=(uint8_t)d;segment++;p+=k;
        }else if(cp==','&&segment&&segment<=3&&(!grouped||segment==3)){
            /* Only consume an entire, well-formed 3-digit group. A comma
               between clauses or list elements keeps its original pause. */
            const char *s=p+k;
            unsigned len=0;
            while(s<end&&len<=3){
                k=utf(s,&cp);if(tel_digit(cp)<0)break;
                s+=k;len++;
            }
            if(len!=3)break;
            p++;segment=0;grouped=1;
        }else break;
    }
    if(!z->n)return NULL;
    z->all=z->n;
    if(p<end&&(*p=='.'||(unsigned char)*p==0xef)){
        k=utf(p,&cp);
        if(cp=='.'||cp==0xff0e){
            const char *s=p+k;
            while(s<end){
                k=utf(s,&cp);
                int d=tel_digit(cp);
                if(d<0)break;
                if(z->all>=sizeof(z->d))return NULL;
                z->d[z->all++]=(uint8_t)d;
                s+=k;p=s;
            }
        }
    }
    if(p<end){
        k=utf(p,&cp);
        if(cp=='%'||cp==0xff05){p+=k;z->percent=1;}
    }
    const char *s=zskip(p,end);
    const char *u=unit_word(s,end,&z->unit);
    if(u){p=u;s=zskip(p,end);}
    else if(!han_context)return NULL;
    uint32_t next=0;
    if(s==end&&*end)utf(end,&next);
    if(latin&&!z->unit&&!oneof((uint16_t)next,u"个台件种次点元人条米份秒分钟页帧组章节位家年月日天小时块万亿倍字张套段辆行"))return NULL;
    z->join=(next>=0x4e00&&next<=0x9fff);
    /* Years, leading zeroes and explicit codes retain digit-by-digit speech. */
    z->serial=z->n>12||(z->n>1&&!z->d[0])||(!grouped&&z->n==4&&next==u'年'&&z->d[0]<=2);
    while(begin>lo&&(begin[-1]==' '||begin[-1]=='*'||begin[-1]=='_'))begin--;
    if(!grouped&&begin-lo>=6){
        static const char *const tags[]={"编号","尾号","账号","号码","邮编","工号","序号","密码","学号","单号","代码","证号","证码","号是","码是"};
        for(unsigned i=0;i<sizeof(tags)/sizeof(*tags);i++)if(!memcmp(begin-6,tags[i],6))z->serial=1;
    }
    return p;
}
static int zsay(S64Tts *t,const ZNumber *z,const char **after){
    uint16_t *w=t->work.front.han;
    const uint16_t *dig=u"零一二三四五六七八九";
    int n=0;
    if(z->sign)w[n++]=z->sign==1?u'负':u'正';
    if(z->percent){w[n++]=u'百';w[n++]=u'分';w[n++]=u'之';}
    if(z->serial||z->n==1){
        for(unsigned i=0;i<z->n;i++)w[n++]=dig[z->d[i]];
    }else{
        int any=0,zero=0,section=0;
        for(unsigned i=0;i<z->n;i++){
            unsigned j=z->n-1-i,q=j&3,d=z->d[i];
            if(!d){if(any)zero=1;}
            else{
                if(zero)w[n++]=dig[0];
                if(any||d!=1||q!=1)w[n++]=dig[d];
                if(q)w[n++]=u"零十百千"[q];
                zero=0;any=1;section=1;
            }
            if(!q){
                if(section&&j){w[n++]=j==4?u'万':u'亿';zero=0;}
                section=0;
            }
        }
    }
    if(z->all>z->n){
        w[n++]=u'点';
        for(unsigned i=z->n;i<z->all;i++)w[n++]=dig[z->d[i]];
    }
    if(z->unit){
        for(const uint16_t *s=z->unit;*s;s++)w[n++]=*s;
    }
    /* Keep the classifier in the same tone-sandhi domain as the quantity.
       All characters were validated by s64_encode before it got here. */
    if(z->join)while(**after&&n<S64_ZH_RUN){
        uint32_t c;int k=utf(*after,&c);
        if(c<0x4e00||c>0x9fff)break;
        w[n++]=(uint16_t)c;
        *after+=k;
    }
    return chinese(t,n);
}
