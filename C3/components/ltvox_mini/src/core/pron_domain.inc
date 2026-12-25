/* Conversation, measurements, music and administrative vocabulary.
   A marked name or fused er has already been excluded by the caller. */
#include "pron_lex.inc"
static uint16_t trusted_word(const uint16_t *s,int i,int n){
    int left=0,right=(int)(sizeof(ltv_index)/sizeof(*ltv_index))-1;
    while(left<right){
        int mid=(left+right)/2;
        if(ltv_index[mid][0]<s[i])left=mid+1;else right=mid;
    }
    if(ltv_index[left][0]!=s[i])return 0;
    unsigned p=ltv_index[left][1],end=ltv_index[left+1][1];
    while(p<end){
        const uint16_t *k=ltv_lexicon+p;
        int size=k[0]>>8,back=k[0]&255,front=size-back-1;
        if(i>=back && i+front<n &&
           (!back || !memcmp(s+i-back,k+2,2u*back)) &&
           (!front || !memcmp(s+i+1,k+2+back,2u*front)))return k[1];
        p+=(unsigned)size+1;
    }
    return 0;
}
static int cue_in(const uint16_t *s,int l,int r,int n,const uint16_t *set){
    for(int j=l<0?0:l; j<r&&j<n;j++) if(ltv_in(s[j],set))return 1;
    return 0;
}
#define CNPY(a,b,c) ((a)|((b)<<5)|((c)<<12))
#include "spoken_context.inc"
#include "cn5.inc"
#include "actions.inc"
#include "roles5.inc"
#ifdef LT_CN51
#include "arguments.inc"
#endif
static uint16_t ltv_domain(const uint16_t *s,int i,int n,uint16_t base,unsigned flags){
    uint16_t c=s[i],l=i?s[i-1]:0,b=i>1?s[i-2]:0,r=i+1<n?s[i+1]:0,a=i+2<n?s[i+2]:0;
#ifdef LT_CN51
    const uint16_t argument=argument_context(s,i,n);
    if(argument)return argument;
#endif
    const uint16_t role=role_context(s,i,n);
    if(role)return role;
    const uint16_t action=action_context(s,i,n);
    if(action)return action;
    const uint16_t syntax=cn5_context(s,i,n);
    if(syntax)return syntax;
    const uint16_t phrase=spoken_context(s,i,n);
    if(phrase)return phrase;
    if((c==u'啦'||c==u'哇') && (!r||ltv_in(r,u"吗呢呀吧")))return base;
    /* Adjective before a measured object, versus the verbs 长大 and
       长高. Pulled ahead of short class-title matches such as 队长. */
    if(c==u'长'&&ltv_in(r,u"尺棍刀枪绳凳裤靴裙袖衫袍桥跑路桌杆辫廊鞭纸剑笛条椅筒管钉棒轴镜")&&
        (ltv_in(l,u"把根条件柄支张对双座段套只幅个本那这的很更挺")||!i))return CNPY(19,34,2);
    if(c==u'着'&&l==u'找'&&(b==u'边'||b==u'面'||b==u'在'||b==u'正'))
        return CNPY(18,27,5);
    if(c==u'调'){
        if((b==u'价'&&l==u'格')||l==u'价'||l==u'度'||l==u'率'||l==u'速'){
            if(ltv_in(r,u"高低慢快大小准好到回亮暗平"))return CNPY(9,40,2);
        }
        if(r==u'配'){
            if(cue_in(s,i+2,i+8,n,u"色颜漆汁奶果饮料酱水液茶酒味香粉油酸碱胶药咖啡盐醋比例") ||
               cue_in(s,i-8,i,n,u"色颜漆汁奶果饮酱液茶酒味香粉油酸碱胶药咖啡盐醋"))
                return CNPY(9,40,2);
            return CNPY(8,40,4);
        }
        if((b==u'声'&&l==u'音')||(b==u'把'&&ltv_in(l,u"音声"))||l==u'量'){
            if(ltv_in(r,u"高低小大快慢好到亮暗回准节平整对")||r==u'一')return CNPY(9,40,2);
        }
        if(ltv_in(l,u"高低")&&ltv_in(r,u"整节温速"))return CNPY(9,40,2);
    }
    if(c==u'着' && l!=u'看'&&ltv_in(r,u"了啦呢")&&cue_in(s,i-4,i,n,u"火灯燃柴炉烧蜡烛睡点"))
        return CNPY(18,30,2);
    if(c==u'切'&&l==u'一'&&a!=u'刀'&& !ltv_in(b,u"切刀"))return CNPY(16,39,4);
    if(c==u'校'&&ltv_in(l,u"学全高院")&&ltv_in(r,u"对正准验"))return CNPY(17,40,4);
    if(c==u'还' && r==u'给'&&ltv_in(a,u"我他她你您")&&i+3<n&&ltv_in(s[i+3],u"画写做买倒拿寄讲带唱打发问介留准备了送分享加订推看跑帮"))return CNPY(14,28,2);
    if(c==u'还' && r==u'回' && a==u'到')return CNPY(14,28,2);
    if(c==u'还' && r==u'给' && a==u'了')return base;
    if(c==u'没' && l==u'出' && ltv_in(r,u"有能被再来什么"))return CNPY(6,29,2);
    if(c==u'边' && ltv_in(l,u"左右前后内外上这那两河路"))return base;
    if(c==u'得' && r==u'到'&&ltv_in(l,u"看听想等说闻摸找感办做来"))return CNPY(8,27,5);
    if(c==u'得' && ltv_in(l,u"记免省舍怪觉值懂使说笑跑看问做过听认写急逼吓唱"))return base;
    if(c==u'为' && ltv_in(l,u"成称指认视改分作定变以设转命"))return CNPY(0,51,2);
    if(c==u'曾' && r==u'经' && a==u'理')return CNPY(22,35,1);
    if(c==u'得' && r==u'了' && ltv_in(l,u"获赢取"))return CNPY(8,27,2);
    if(c==u'种' && ltv_in(l,u"这那哪几一两二三四五六七八九十各每多某") && r!=u'在')return CNPY(18,55,3);
    if(c==u'教' && ltv_in(l,u"宗佛道天基请"))return base;
    if(c==u'教' && l==u'教')return base;
    if(c==u'转'&&ltv_in(l,u"飞旋运公自空")&&r!=u'向')return CNPY(18,52,4);
    if(c==u'没'&&r==u'收')return base;
    if(c==u'好'&&r==u'学'&&ltv_in(l,u"很太真挺更"))return CNPY(14,30,3);
    if(c==u'量'&&r==u'体'&&a==u'裁')return CNPY(11,44,4);
    uint16_t z=trusted_word(s,i,n);
    if(z)return z;
    /* Keep neutral syllables of reduplications and grammatical particles;
       the encyclopedia corpus often uses citation tones instead. */
    if(((base>>12)==5&&(l==c||ltv_in(c,u"个们得了边看地着服的和么吧啊吗来头是")) ) || (n==1 && ltv_in(c,u"啊哦啦吧吗呢呀嘛哇哟")))return base;
    if(c==u'子' && (base>>12)==5 && !ltv_in(l,u"粒质太皇公麒甲分王诸世曾孟嫡侄浪瓜莲种"))return base;
    if(ltv_in(c,u"得教看种个没卡了曾") || ((flags&1)&&ltv_in(c,u"为切场量转差给数系背")))return base;
    (void)flags;
    return 0;
}
#undef CNPY

