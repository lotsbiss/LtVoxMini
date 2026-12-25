/* Match names in the pronunciation lexicon before applying surname cues. */
#include "names.inc"
static int match_name(S64Text *s,int i,int n,const uint16_t *r){
    while(r&&*r){
        int k=*r++;
        if(*r>s->han[i])break;
        if(k<=n&&!memcmp(s->han+i,r,2*k)){
            for(int j=0;j<k;j++){
                uint16_t code=r[k+j];
                S64Phones *p=s->py+i+j;
                p->initial=(uint8_t)(code>>10);
                p->final_id=(uint8_t)((code>>3)&127u);
                p->tone=(uint8_t)(code&7u);
                s->flags[i+j]=4; /* retain 一 in given names */
            }
            return k;
        }
        r+=k*2;
    }
    return 0;
}
static void people(const S64View *v,S64Text *s,int len){
    const uint16_t *x=s->han;
    static const uint16_t surnames[][2]={
        {u'单',u'善'},{u'曾',u'增'},{u'解',u'谢'},{u'仇',u'球'},{u'查',u'扎'},
        {u'区',u'欧'},{u'朴',u'瓢'},{u'任',u'人'},{u'华',u'化'},{u'纪',u'己'},
        {u'缪',u'庙'},{u'曲',u'屈'},{u'应',u'英'},{u'阚',u'看'},{u'覃',u'秦'},
        {u'盖',u'葛'},{u'种',u'虫'},{u'乐',u'月'},{u'都',u'督'},{u'冼',u'显'}};
    for(int i=0;i<len;i++){
        const uint16_t c=x[i],*right=x+i+1,last=i?x[i-1]:0;
        const int n=len-i-1;
        int k=0;
        if(!k)k=match_name(s,i,len-i,name_words);
        if(k){i+=k-1;continue;}
        S64Phones *p=s->py+i;
        if(c==CH('一')&&i&&n&&LAST("赵钱孙李周吴郑王冯陈褚卫蒋沈韩杨朱秦许何吕张曹范彭马林刘罗梁邓高唐程杜郭徐谢萧胡黄宋郭顾")&&
           RIGHT("鸣|凡|博|帆|航|诺|然|洋|晨|心|宁|泽|涵|菲|辰|轩|维|桐|可|彤")&&
           (n==1||anyword(right+1,n-1,u"先生|同学|女士|老师|你好|到了|来了|的电话",0))){
            s->flags[i]|=4;p->tone=1;continue;
        }
        if(c==CH('尉')&&RIGHT("迟")){like_char(v,p,CH('玉'),4);continue;}
        if(c==CH('令')&&RIGHT("狐")&&!RIGHT("狐狸")){like_char(v,p,CH('灵'),2);continue;}
        if(c==CH('万')&&RIGHT("俟")){like_char(v,p,CH('莫'),4);like_char(v,p+1,CH('其'),2);i++;continue;}
        unsigned j=0;
        while(j<sizeof(surnames)/sizeof(*surnames)&&c!=surnames[j][0])j++;
        if(j==sizeof(surnames)/sizeof(*surnames))continue;
        int signature=LAST("姓")||LEFT("姓氏是");
        int anchor=!i||LEFT("有请|联系|通知|转告|告诉|麻烦|转交|呼叫|拜访|接待|请教|谢谢您|等候|我叫|他叫|她叫|请问是|您是|你是|是不是|这位是|我叫做|名叫|姓名是|请问|我找|叫我|我是|这是|他是|她是|交给|谢谢|请|欢迎|下一个是|下一位是|接通|转接|打给|你好|找|请找|小|老|叫|和|跟|与|由|给|喊|问|经理|主任|教授|老师");
        int title=RIGHT("先生|女士|小姐|老师|教授|医生|大夫|同学|律师|局长|主任|校长|师傅|警官|经理|工程师|护士|博士|大哥|大姐|会计|院长|总监|总经理|总裁|厂长|队长|老师傅");
        if(s->mode!=1&&s->mode!=2){
            /* An engineering title follows a surname in a direct address.
               Keep 单工模式, 单工通信 and other technical uses unchanged. */
            if(anchor&&RIGHT("工正在|工刚才|工在现场|工在车间|工在调|工在测|工马上|工稍后|工今晚|工昨天|工前天|工上周|工上午|工这边|工那边|工已经|工还没|工还在|工亲自|工正忙|工比较忙|工跟|工带来|工写的|工打来|工回电|工联系|工辛苦|工请|工您|工记得|工告诉|工做的|工修好|工能来|工刚到|工等会|工周一|工给我|工发来|工来了|工来了没|工能不能"))title=1;
            if(anchor&&RIGHT("工")&&
               (n==1||RIGHT("工把|工将|工来|工先|工再|工负责|工确认|工在吗|工接|工过来|工您好|工你好|工帮|工说|工看|工到|工去|工明天|工下午|工今天|工检查|工核对|工审核|工发|工一起")))title=1;
            if(title&&LEFT("联系一下|问一下|打给了|通知一下|问问|请问一下|拜托|转达给|转交给|陪同|请教过|咨询一下|请来|找一下|问过|交由|认识|咨询|见到|遇到|看见|转给|叫一下|找到|请到|跟着|给了|邀请|拜访过|刚才那位|通知到|联系上|换成|这次请"))anchor=1;
        }
        /* A title can identify the surname even after an object pronoun.
           Do not use this extra cue to override 给医生查 / 全国各区 etc. */
        if(s->mode!=1 && s->mode!=2 && title && (LAST("是他她您你请找由向让问叫在与随和跟把给替接送等帮见")||
           LEFT("这位|那位|联系到|告诉过|对接|交给|委托|通知了|接待了|欢迎新来的|多亏了|谢谢你|谢谢您|有请|拜访了")))anchor=1;
        int width=n;
        if(n>1){
            const uint16_t *rest=u"吗|呢|吧|是谁|请|有空|在吗|接听|接电话|的电话|回电话|打电话|发短信|回消息|老师|女士|先生|到了|来了|来一下|来开会|去开会|听电话|的手机号|回个电话|起床|你好|您好|同学";
            if(n>=3&&anyword(right+2,n-2,rest,0))width=2;
            else if(anyword(right+1,n-1,rest,0))width=1;
        }
        int given=((width==1&&i>0)||width==2)&&oneof(right[0],u"明晓建国志远伟军进强云清思杰文凯丽芳燕楠欣宇晨佳雨飞悦宁海淑嘉静慧琳雅磊敏刚平博雪林亮娜婷峰浩航涛宏玥一小春梅秋子梓宇佳天红平俊新立少爱德安");
        if(!signature&&(!anchor||(!title&&!given)))continue;
        if(!signature&&!title&&((c==CH('华')&&RIGHT("丽|美|贵|夏|人|语|文|中|北|东|南|西|为"))||
           (c==CH('曾')&&RIGHT("经|任|在|有|是|用|被|获|给"))||
           (c==CH('查')&&RIGHT("明|清|一"))||
           (c==CH('解')&&RIGHT("开|放|清|明"))||(c==CH('单')&&RIGHT("一|飞"))||
           (c==CH('都')||c==CH('种')||c==CH('盖')||c==CH('乐')||c==CH('应'))))continue;
        like_char(v,p,surnames[j][1],c==CH('查')?1:c==CH('盖')?3:0);
        s->flags[i]|=16; /* protected surname in the learned selector */
    }
}


