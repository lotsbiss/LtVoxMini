/* Competing word boundaries and verb arguments, before the short-word lookup.
   Name pronunciations have already been selected. */
static uint16_t argument_context(const uint16_t *s,int i,int n){
    const uint16_t *right=s+i+1;
    const int m=n-i-1;
#define LEFT_OF(x) anyword(s,i,u##x,1)
#define RIGHT_OF(x) anyword(right,m,u##x,0)
    switch(s[i]){
    case u'调':
        /* 播放 is the right operand. Do not conflate it with the verb 调拨. */
        if(RIGHT_OF("播放速度|播放音量|播放时长|播放进度|播放倍速|播放器|播放顺序|播放参数|播出速度|播音速度|拨码开关|拨盘|播放模式")&&!LEFT_OF("音|声|曲|强|腔|语|步|格|基"))return CNPY(9,40,2);
        break;
    case u'差':
        if(RIGHT_OF("在哪|在什|得远|得多|得离谱|不远|这么远|那么远|这么多|那么多")&&!LEFT_OF("时|温|偏|误|公|反|视|残|出|相|落|价|逆|顺|方|标准|压|差旅|派"))return CNPY(19,25,4);
        break;
    case u'空':
        if(LEFT_OF("腾")&&!RIGHT_OF("位|余|挡|档|闲|隙|给|来|去|休|开会|陪|帮|办|到|处|看|吃|打|了个|儿|出|出来"))return CNPY(13,55,1);
        break;
    case u'还':
        if(RIGHT_OF("的款|的贷款|的借款|的欠款|的房贷|的车贷|的外债|的债务|的书|的钱|的本息|的本金|的利息|的设备|的工具|的钥匙|的图书|的押金|完这笔|完房贷|完贷款|完钱|完本金|完款")&&!LEFT_OF("仍|归还"))return CNPY(14,52,2);
        break;
    case u'曲':
        if((LEFT_OF("弯弯")&&RIGHT_OF("曲"))||LEFT_OF("弯弯曲|崎岖弯|曲里拐|蜿蜒弯|扭扭曲"))return CNPY(16,57,1);
        break;
#ifdef LT_CONTEXT_FOLLOWUP
    case u'场':
        if(RIGHT_OF("比赛|演出|演唱会|话剧|音乐会|电影|球赛|足球赛|篮球赛|表演|考试|演讲|发布会|辩论|竞赛|戏剧|舞会|演奏|晚会|赛事|对决|决赛|联赛|对抗赛"))
            return CNPY(19,34,3);
        break;
    case u'着':
        /* The object or modifier starts with 实. Do not bind 着实
           across the aspect-particle / noun boundary. */
        if(LEFT_OF("带|领|跟|牵|拉|推|拿|抱|背|扛|捧|指|沿|看|护送|提|装|怀|对|穿|开|坐|盯|围绕|守|背负")&&
           RIGHT_OF("实习|实验|实训|实地|实施|实际|实物|实用|实心|实力|实体|实木|实景|实录|实测|实拍|实情|实事|实例|实战|实现|实业|实况"))
            return CNPY(18,27,5);
        break;
#endif
    case u'倒':
#ifdef LT_CONTEXT_FOLLOWUP
        if(LEFT_OF("碰|撞|推|拉|压|吹|绊|撂|滑|扑|击|打|摔|跌|放|扳|晕|躺|摁|掀|冲|刮|震|推搡")&&
           (!m||RIGHT_OF("了|啦|吗|啊|吧|他|她|我|对方|一|在|下|的|地|就|不|没|后|时|过|旁|路|树|人|桌|杯|水杯|瓶|花瓶|怎|墙|也|还|才|再|架|到|椅|积木|站")))
            return CNPY(8,30,3);
#endif
        if(RIGHT_OF("了|啦|吗|啊|下来|下去|了没|在|向|下|地|不下|不了|在地上|在路上|在桌上|了怎么办")&&
           LEFT_OF("树|柜子|杯子|水杯|瓶子|花瓶|桌子|椅子|架子|凳子|电线杆|招牌|围墙|墙|柱子|房子|货架|箱子|自行车|摩托车|单车|栏杆|花盆|屏风|酒杯|茶杯|大楼|梯子|支架|书架|花架|灯架|积木")&&
           !prior_word(s,i,u"把|被|将|往|朝|拿|清|泼",6))
            return CNPY(8,30,3);
        break;
    case u'种':
#ifdef LT_CONTEXT_FOLLOWUP
        if(LEFT_OF("块地|片地|这地|那地|亩地|田地|菜地|耕地|农田|块田|片田|稻田|菜园|果园|院里|大棚|山坡|田里|田间|地上|山上|地头|水田|菜畦|花盆|阳台|梯田|村里|园里|家家户户|农人|农家|村子里")&&
           RIGHT_OF("的|着|过|满|上|下|完|了|什|啥|哪|些|一|几|两|大|水稻|菜|稻|玉米|树|果|瓜|花|麦|草|小麦|粮|棉"))
            return CNPY(18,55,4);
#endif
        if(RIGHT_OF("的玉米|的西红柿|的花|的菜|的树|的果|的麦|的豆|的苗|的稻|的粮|的水稻|的蔬菜|的土豆|的黄瓜|的西瓜|的南瓜|的辣椒|的番茄|的葱|的蒜|的小麦|的小树|的庄稼|的萝卜|的草莓|的葡萄|的茶|的苹果|的白菜|的梨|的地|的桃|的花生|的红薯|的藕|的绿植")&&
           !LEFT_OF("这|那|哪|多|某|各|一|二|三|四|五|六|七|八|九|十|两|几|品|物|变|树|育|选|兵|人|语|异|灭|纯|同|杂|瓜|花|稻|优良品|特") )
            return CNPY(18,55,4);
        if(RIGHT_OF("的")&&LEFT_OF("我|你|他|她|我们|他们|她们|你们|农民|园丁|爷爷|奶奶|爸爸|妈妈|外公|外婆|叔叔|阿姨|亲手|去年|前年|今年|刚|新|自己|家里|田里|地里|院子里|一起|大家|之前|农户|村民|亲自|冬天|夏天|春天|秋天"))return CNPY(18,55,4);
        break;
    }
#undef LEFT_OF
#undef RIGHT_OF
    return 0;
}

