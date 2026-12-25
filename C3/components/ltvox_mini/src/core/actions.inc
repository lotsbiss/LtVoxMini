/* Decide ambiguous boundaries and verbal senses before matching substrings.
   Surnames, name pronunciations and fused 儿 are resolved upstream. */
static int prior_word(const uint16_t *s,int i,const uint16_t *words,int span){
    const int bound=i>span?i-span:0;
    for(int j=i;j>bound;j--)if(anyword(s,j,words,1))return 1;
    return 0;
}
static uint16_t action_context(const uint16_t *s,int i,int n){
    const uint16_t c=s[i],*right=s+i+1;
    const int m=n-i-1;
#define BACK(x) anyword(s,i,u##x,1)
#define NEXT(x) anyword(right,m,u##x,0)
#define IN_RANGE(x,w) prior_word(s,i,u##x,w)
    switch(c){
    case u'切':
        if(BACK("一")&&NEXT("一刀切|一概|照旧|都|如常|正常|顺利|平安|准备|就绪|安排|从头|皆|尽|可能|只|还|已经")&&!BACK("切一|刀一"))return CNPY(16,39,4);
        break;
    case u'量':
        if(BACK("容|重|产|数|流|剂|热|用|大|质|总|音|电|力|余|批|向|常|变"))
            return CNPY(11,44,4);
        if(BACK("正|正在|记得|先|顺便|再|帮忙|麻烦|帮我|请|来|要|打算|负责|需要|准备|可以|能不能|一起|万用表|电表|尺子|尺")&&
           NEXT("下|一下|点|电|血|水|脚|手|温|身|距离|尺寸|长|宽|高|内|外|体|功率|信号|一遍|一量|这|那|了|肉|个|两|几"))return CNPY(11,44,2);
        break;
    case u'转':
        if(BACK("翻|向左|向右|往左|往右|请左|请右|调|扭|顶|逆|反|拐|左|右")||NEXT("身|过身|头|弯|一弯|个弯|角|到对面|过来|移|接|账|学|让|换|寄|交|交给|为|出|入|述|发|到下"))
            return CNPY(18,52,3);
        if((!m||NEXT("了|起来|得|着|个|不|一|动|两|几|半|掉|太|很|并|就|才|没|完|啊|啦|吗|呢|吧|快|慢|一下|下去|到一半|过多|的时候|时"))&&
            IN_RANGE("风扇|扇叶|转子|电机|马达|齿轮|轴承|轮子|叶轮|水轮|车轮|轮胎|螺旋桨|桨叶|风车|转轴|电扇|转盘|硬盘|主轴|皮带轮|发动机|涡轮|滚轮|飞轮|唱片|机轴|转轮|车轴|螺杆|滑轮|地球|时针|分针|秒针|指针",13))
            return CNPY(18,52,4);
        break;
    case u'背':
        if(NEXT("着我|着你|着他|着她|着孩子|着弟弟|着妹妹|着妈妈|着姐姐|着朋友|着老人|着小朋友|着爷爷|着病人|着伤员|着奶奶|着爸爸")){
            int l=(right[1]==u'我'||right[1]==u'你'||right[1]==u'她'||right[1]==u'他')?2:((right[1]==u'小')?4:3);
            const uint16_t *r=right+l;
            if(m>=l&&anyword(r,m-l,u"走|跑|回家|上楼|下楼|上山|下山|爬|过河|走过|走上|走下|去医院|去医务室|去诊所|过桥|一路|上坡|下坡|赶路|穿过|继续走|上车|赶到|跑到|去急诊|向前|快步|慢慢地走",0)&&
              !anyword(r,m-l,u"走私|走关系|跑路",0))
                return CNPY(4,29,1);
            if(m>=l&&anyword(r,m-l,u"偷|做|瞒|安排|商量|买|卖|报|把|去见|私|跟|辞|签|说|借|开会|定|计划|给|悄悄|答应|联系|改|换|收|谈",0))
                return CNPY(4,29,4);
        }
        break;
    case u'没':
        if(NEXT("过|到|入")){
            int l=1;
            if(m>1&&right[l]==u'了')l++;
            if(anyword(right+l,m-l,u"脚尖|鞋|袜|腰|头顶|膝|脚|大腿|小腿|胸|肩|下巴|脖|桥面|路面|耳朵|全身|双脚|脚踝|脚面|水面|堤坝|岸边|半个身子|小臂|台阶|鼻子|膝盖|车轮|车顶|头部|屋顶",0)&&
               (NEXT("过")||IN_RANGE("水|雪|洪|潮|浪|泥",10)))return CNPY(6,26,4);
        }
        break;
    case u'长':
        if(NEXT("大|高|出|到一米|到两米|到三岁|到成年|到十岁|到现在这么大|到差不多")&&!BACK("时|身|拉|延"))return 0;
        if((!m||NEXT("一点|一些|得多|很多|多了|不少|几|十|了|吗|呢|呀|的|一截|一大截|一倍|一寸|两|三|多少|这么|那么"))&&
            (BACK("之前|以前|原先|平常|昨天|上次|想象中|原来|以往|开始时|过去|预期|往常|平时|这个|那个|前面|后面|之前的|前一段|正常的|上一个|原版|标准的")||
             IN_RANGE("比|长度|宽度|头发|身高|距离|时间|寿命|持续|工期|用时|时长|耳机线|数据线|电线|电缆|绳子|路径|路线|间隔",9)))return CNPY(19,34,2);
        break;
    case u'待':
        if(BACK("等|接|优|虐|交|款|看|对|善|应|招|期|留|有|尚|急")&&!BACK("想等"))return CNPY(8,28,4);
        if((!m||NEXT("一|上|下|会|几|着|在|过|得|到|够|不|久|了|多久|两|半"))&&
            (BACK("还想|多|再|愿意|不想|想|能|继续|一起|只好|就|坐着|独自|只能|不肯|别|在家|在家里|宁愿|宁肯|宁可")||IN_RANGE("屋里|门口|家里|房间|宿舍|这边|那里|这里|那儿|这儿|呆在",11)))return CNPY(8,28,1);
        break;
    case u'朝':
        if(NEXT("阳")&&(BACK("北京|长春|辽宁|北京市|沈阳到|去|住在")&&NEXT("阳区|阳门|阳路|阳市|阳站|阳公园")))return CNPY(19,30,2);
        if(NEXT("阳")&&BACK("看|初升的|清晨的|一轮|伴着|迎接|朝着|迎着|红色的")&&!NEXT("阳区|阳路|阳门|阳站|阳公园"))return CNPY(18,30,1);
        break;
    }
#undef IN_RANGE
#undef NEXT
#undef BACK
    return 0;
}

