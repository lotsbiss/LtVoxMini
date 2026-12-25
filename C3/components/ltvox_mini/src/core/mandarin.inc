/* Mandarin second-pass disambiguation and sandhi, matching the 02 training frontend.
   Text inside a run consists of BMP CJK code points. No segment is copied here. */
static int oneof(uint16_t c,const uint16_t *s){
    while(*s)if(*s++==c)return 1;
    return 0;
}
static int anyword(const uint16_t *s,int n,const uint16_t *alt,int suffix){
    while(*alt){
        int k=0;
        while(alt[k]&&alt[k]!='|')k++;
        if(k<=n&&!memcmp(s+(suffix?n-k:0),alt,2*k))return 1;
        alt+=k;if(*alt)alt++;
    }
    return 0;
}
static int list_has(const S64View *v,int list,const uint16_t *s,int n,int suffix){
    unsigned cur=0,k;const uint8_t *p;
    while((p=s64_list_next(v,list,&cur,&k))!=NULL){
        if((int)k<=n&&!memcmp(s+(suffix?n-(int)k:0),p,2*k))return 1;
    }
    return 0;
}
static int haslast(const uint16_t *s,int n,int span,uint16_t c){
    for(int j=n>span?n-span:0;j<n;j++)if(s[j]==c)return 1;
    return 0;
}
static int after_gei(const uint16_t *r,int n,int start,int end,const uint16_t *words){
    for(int i=start;i<=end&&i+1<n;i++)if(anyword(r+i+1,n-i-1,words,0))return 1;
    return 0;
}
#define LAST(set) oneof(last,u##set)
#define LEFT(set) anyword(x,i,u##set,1)
#define RIGHT(set) anyword(right,n,u##set,0)
#define SOON(set) oneof(next,u##set)
#define CH(c) ((uint16_t)u##c)
static int returning(const uint16_t *x,int i,const uint16_t *right,int n){
    uint16_t last=i?x[i-1]:0;
    if(LAST("归偿返退交送奉")||RIGHT("了|完|清|回去|房贷|车贷|信用卡|欠款|借款|贷款|债务|债|利息|本金|钱|书|款|不还")||LEFT("还不"))return 1;
    if(n&&!RIGHT("给|过|上|完|回去|回来|掉|到|吧|呢|吗"))return 0;
    unsigned reachable=1;
    for(int d=0;d<=4;d++){
        unsigned nextmask=0;
        for(int j=0;j<=i&&j<=4*d;j++)if((reachable>>j)&1u){
            if(anyword(x,i-j,u"书|图册|杂志|钥匙|伞|钱|款|账|费|债|借条|车|卡|笔|手机|电脑|电池|相机|充电器|耳机|东西|贷款|本子|工具|碟|盘|球|包|票|杯子|玩具|衣服|行李|雨衣",1))return 1;
            const uint16_t *s=u"我|你|他|她|我们|已经|刚刚|刚才|帮我|都|请|先|就|一起|可以|能|该|要|得|赶紧|快|尽快|快点|必须|别忘了|还没|没有|没";
            while(*s){
                int k=0;while(s[k]&&s[k]!='|')k++;
                if(j+k<=i&&!memcmp(x+i-j-k,s,2*k))nextmask|=1u<<(j+k);
                s+=k;if(*s)s++;
            }
        }
        if(!nextmask)break;
        reachable=nextmask;
    }
    if(!n&&LEFT("得|能|要|就|快|会|必须|该|该不该|赶紧|还没|还不|已经|没有|一直没|忘了|记得|记着|马上|及时|尽快|明天|下周|下次|按时|按期"))return 1;
    for(int j=1;j<=11&&j<i;j++)if(anyword(x,i-j,u"把|将|借的|借来|借走",1))return 1;
    return 0;
}
#include "reading.inc"
#include "people.inc"
#ifdef LT_PHRASE_MODEL
#include "phrase_model.inc"
#ifdef LT_CN6
#include "cn6_model.inc"
#ifdef LT_CN7
#include "cn7_model.inc"
#endif
#endif
#endif
#include "overlap.inc"
static void context(const S64View *v,S64Text *s,int len){
    const uint16_t *x=s->han;
    for(int i=0;i<len;i++){
        int n=len-i-1;
        const uint16_t *right=x+i+1;
        uint16_t c=x[i],last=i?x[i-1]:0,next=n?right[0]:0;
        S64Phones *p=s->py+i;
#define SET(a,b,t) do{p->initial=(a);p->final_id=(b);p->tone=(t);}while(0)
        if(c==CH('儿')){
            int literal=!i||list_has(v,0,x,i+1,1)||list_has(v,0,x+i,n+1,0)||!list_has(v,1,x,i,1);
            if(!literal)s->flags[i]|=2;
            SET(0,36,literal?2:5);
        }
        else if(c==CH('谁'))SET(20,29,2);
        else if(c==CH('地')&&n&&LEFT("兴高采烈|悠闲|积极|敏锐|认真|不断|清晰|主动|不住|大胆|熟练|耐心|热情|有趣|细心|大方|温柔|自然|快乐|不停|正确|仔细|流利|飞快|卖力|愉快|平静|努力|响亮|大声|缓慢|一朵|一个一个|一字一句"))SET(8,27,5);
        else if(c==CH('弹')&&!LAST("子炮枪导炸核榴飞空霰实")&&(SOON("回出起开力簧性跳拨射指琴唱到向动响飞进上")||RIGHT("吉他|钢琴")||LEFT("反|回|轻轻|会|按一下就")))SET(9,32,2);
        else if(c==CH('铺')&&!LAST("床门店商当上下卧钱药")&&(SOON("路设在开着床上到好平满地成垫了")||LEFT("新|刚|重新|准备|正|正在|修|先")))SET(5,47,1);
        else if(c==CH('还')&&next==CH('给')&&!LAST("归偿奉退送交")&&
             ((!haslast(x,i,10,CH('把'))&&after_gei(right,n,1,6,u"看了|演示|拍了|念了|表演|录了|播放|做了|举了|展示|解释"))||
              (!haslast(x,i,7,CH('把'))&&after_gei(right,n,0,5,u"带|寄|送|做|买|留|画|唱|准备|发了|介绍|讲|推荐|写|读|设计|安排|倒了|订|选|添|修"))))SET(14,28,2);
        else if(c==CH('还')&&list_has(v,2,right,n,0))SET(14,28,2);
        else if(c==CH('还')&&(returning(x,i,right,n)||RIGHT("信用卡|房贷|贷款|车贷|债|款|利息")))SET(14,52,2);
        else if(c==CH('得')&&RIGHT("了奖|了第|了分|到|知|出结论|以|名|益")&&!LAST("看听觉来记受找说"))SET(8,27,2);
        else if(c==CH('为')&&RIGHT("您|你|大家|这个|他|她|孩子|我们")&&!LAST("以认成作设称分改"))SET(0,51,4);
        else if(c==CH('扎')&&RIGHT("起|辫子|头发|马尾|好|成|了起来"))SET(22,25,1);
        else if(s->flags[i]&1)continue;
        else if(c==CH('长')&&LEFT("很|太|有点|真|这么|好|多|比较|更|特别|不算|那么|挺")&&!SOON("大高出满成得个"))SET(19,34,2);
        else if(c==CH('得')&&RIGHT("了|过奖")&&!LAST("觉显记来值干做听看要使受认玩说办跑"))SET(8,27,2);
        else if(c==CH('得')&&n&&LEFT("可能|早上|晚上|下午|中午|恐怕|一会儿|明儿|待会儿|还真|以后|之前|到时候"))SET(8,29,3);
        else if(c==CH('了')&&RIGHT("当初|当前|当天|当地|当年")&&!LEFT("一目|明|直截"))SET(11,27,5);
        else if(c==CH('为')&&haslast(x,i,14,CH('以'))&&RIGHT("标准|主要|择偶|品牌|基础|中心|目标|核心"))SET(0,51,2);
        else if(c==CH('地')&&i&&n&&((i>=2&&x[i-1]==x[i-2])||LEFT("飞快|开心|仔细|清楚|突然|认真|悄悄|轻声|耐心|高兴|特别|慢慢|大声|温柔|顺利|自由|安静|愉快|正确|用力|准确|兴奋|起劲|自信|静静|轻轻|高声|好奇|迅速|小心|平稳|使劲|清晰|大方|尽情|快乐|熟练|缓慢|紧张|好好|着急|不慌不忙|自在|不断|欢快|卖力")))SET(8,27,5);
        else if(c==CH('为')&&LEFT("温度|度|数值|总数|电量|气温|采样点|采样率|采样时间|总计|总共|数量|时长|频率|主频|时钟|速度|速率|功率|精度|误差|结果|延迟|大小|值|范围|采样数|温度|分数|上限|下限|电压|电流|长度|大小|称"))SET(0,51,2);
        else if(c==CH('得')){
            if(n&&(!i||LEFT("我|你|他|她|们|还|可|就|真|先|也|非|都|没准|恐怕|明天|早晨|总|今天|大概|不行")||
                (RIGHT("去一趟|先去|赶快|赶紧|出门|抓紧|坐车|回去|小心点|带上|记住|准备一下|提前|注意|按时")&&!LAST("吓急快跑逼忘弄害写干认说听看"))))SET(8,29,3);
            else if(!LEFT("取得|获|赢|求|习|记"))SET(8,27,5);
        }
        else if(oneof(c,u"吗呢吧么呀嘛啦们着")&&(!n||oneof(c,u"们着么")))p->tone=5;
        else if(c==CH('了')&&!n)SET(11,27,5);
        else if(c==CH('个')&&LAST("这那个哪几每一两二三四五六七八九十百千万亿上整"))SET(12,27,5);
        else if(c==CH('行')&&LAST("一两几二三四五六七八九十每各这那换按")&&!SOON("动走进驶为人业星"))SET(14,34,2);
        else if(c==CH('一'))SET(0,37,1);
        else if(c==CH('不'))SET(4,47,4);
        else if(last==c&&oneof(c,u"爸妈爷奶姐哥弟妹叔宝娃"))p->tone=5;
#undef SET
    }
    reading(v,s,len);
    boundaries(v,s,len);
    people(v,s,len);
    /* Apply context rules to lexical tones. Preserve names, surnames and erhua. */
    for(int i=0;i<len;i++){
        S64Phones *p=s->py+i;
        uint16_t base=(uint16_t)(p->initial|(p->final_id<<5)|(p->tone<<12));
        if(s->mode!=1 && !(s->flags[i]&6) && (s->mode==2||!(s->flags[i]&16))){
            uint16_t rule=ltv_context(x,i,len);
            uint16_t candidate=rule?rule:base;
            if(s->mode==0)candidate=ltv_predict(x,i,len,candidate,rule,s->flags[i]);
#ifdef LT_PHRASE_MODEL
            if(s->mode==0)candidate=ltm_phrase(x,i,len,candidate);
#ifdef LT_CN6
            if(s->mode==0){
                candidate=ltm6_predict(x,i,len,candidate);
#ifdef LT_CN7
                candidate=ltm7_predict(x,i,len,candidate);
#endif
                /* A light reduplicated syllable keeps the segment chosen for the
                   first verb. Its neutral tone is part of the original dictionary. */
                if(i && x[i]==CH('查') && x[i-1]==x[i] && (candidate>>12)==5 && !(s->flags[i-1]&6)){
                    candidate=(uint16_t)((5u<<12)|(s->py[i-1].final_id<<5)|s->py[i-1].initial);
                }
            }
#endif
#endif
            if(s->mode==3){
                uint16_t word=ltv_domain(x,i,len,candidate,s->flags[i]);
                if(word)candidate=word;
            }
            if(candidate!=base){
                p->initial=(uint8_t)(candidate&31);
                p->final_id=(uint8_t)((candidate>>5)&127);
                p->tone=(uint8_t)((candidate>>12)&7);
                base=candidate;
            }
        }
#ifdef LT_CN7
        if(s->pinned[i]){
            base=s->pinned[i];
            p->initial=(uint8_t)(base&31);
            p->final_id=(uint8_t)((base>>5)&127);
            p->tone=(uint8_t)(base>>12);
            s->flags[i]=(uint8_t)(s->flags[i]&~2u);
        }
#endif
    }
    for(int i=0;i+1<len;i++){
#ifdef LT_CN7
        if(s->pinned[i])continue; /* Literal tone wins, including third tone. */
#endif
        int j=s->py[i+1].tone;uint16_t c=x[i],last=i?x[i-1]:0,next=x[i+1];
        S64Phones *p=s->py+i;
        if((c==CH('一')||c==CH('不'))&&i&&last==next&&!SOON("零一二三四五六七八九"))p->tone=5;
        else if(c==CH('不')&&j==4)p->tone=2;
        else if(c==CH('一')&&!(s->flags[i]&4)&&last!=CH('第')&&!SOON("零一二三四五六七八九")&&(!LAST("零一二三四五六七八九")||(last==CH('零')&&SOON("十百千万亿个")))){
            if(j==4||next==CH('个'))p->tone=2;
            else if(j<=3)p->tone=4;
        }
        if(p->tone==3&&j==3&&!(s->flags[i]&8))p->tone=2;
    }
}
static int chinese(S64Tts *t,int len){
    S64Text *s=&t->work.front;
#ifdef LT_CN7
    /* Unit names and digits synthesized by mixed_run have no source
     * reading markers. Their scratch may still contain decoder data. */
    if(!s->han_start)memset(s->pinned,0,(size_t)len*sizeof(s->pinned[0]));
#endif
    memset(s->flags,0,(size_t)len);
    for(int layer=0;layer<=1;layer++){
        for(int i=0;i<len;){
            uint16_t codes[8];unsigned count=s64_match(&t->voice,s->han+i,(size_t)(len-i),layer,codes);
            if(!count){
                if(layer){i++;continue;}
                codes[0]=s64_char(&t->voice,s->han[i]);count=1;
            }
            for(unsigned j=0;j<count;j++,i++){
                if(!s64_phones(&t->voice,codes[j],s->py+i))return S64_ECHAR;
                if(layer)s->flags[i]=1;
            }
        }
    }
    context(&t->voice,s,len);
    /* Bind both phones of a syllable after all context, sandhi and
       reading overrides have been resolved on the unbroken word. */
    const char *at=s->han_start;
    s->han_start=NULL;
    for(int i=0;i<len;i++){
        if(at && s->controls.next<s->controls.count){
            s64_at(&s->controls,at);
            if(*at=='[')at+=8; /* validated internal [*#hhhh] */
            at+=3;             /* U+4E00..U+9FFF */
        }
        if(s->flags[i]&2)continue;
        S64Phones p=s->py[i];
        if(p.initial)TRY(add(t,6u*p.initial));
        TRY(add(t,6u*p.final_id+p.tone));
        /* Bit 9 and above condition the frame model on a fused rhotic
           final. Standalone er2, including child/kinship words, is intact. */
        if(i+1<len && (s->flags[i+1]&2) && s->han[i+1]==CH('儿')){
            static const uint16_t keys[] __attribute__((section(".rodata.mini.rhkeys"),aligned(4)))=u"点哪那这会味花事";
            for(unsigned n=0;n<8;n++)if(s->han[i]==keys[n]){
                t->ids[t->count-1]|=(uint16_t)((n+1u)<<9);
                break;
            }
        }
    }
    return 0;
}
#undef LAST
#undef LEFT
#undef RIGHT
#undef SOON
#undef CH
