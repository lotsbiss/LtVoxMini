/* One bounded local lookup. Preserve the dictionary for ambiguous contexts.
 * 6x/7x feature banks, multi-pass word correction and logits are absent. */
static uint16_t mini_context(const uint16_t *x,int i,int len){
    uint16_t c=x[i],last=i?x[i-1]:0,next=i+1<len?x[i+1]:0;
    const uint16_t *right=x+i+1;
    int n=len-i-1;
    #define PY(a,b,t) ((uint16_t)((a)|((b)<<5)|((t)<<12)))
    switch(c){
    case CH('的'):
        if((last==CH('质')||LEFT("项目|节目|栏目|题目|条目|目标|指标|商标"))&&next!=CH('确'))
            return PY(8,27,5);
        break;
    case CH('得'):
        if(LEFT("记|觉|舍|认|显|懂|舍不|恨不|忍不|怪不|说不|顾不|巴不"))return PY(8,27,5);
        if(LEFT("获|赢|取|夺|拾|只|应|竞|博|心|习|求|所")||
           (last==CH('不')&&SOON("进擅私超随入停携离任向作占违在大早直靠使低公改重"))||
           (!LAST("看听来问受动吃买办拿猜说站走跑穿装")&&
            RIGHT("出这|出那|出一|出同|了第|了个|过奖|过第|过一等|了奖|了病|过病|了感冒|了一场|了重病|满分|高分|冠军|第一|过冠|过金|过满|了冠|了满|知消息|出结论")))
            return PY(8,27,2);
        if((LAST("人俩们户员位方伙组家号证件书票班楼子猫货次事台船车钱箱课头床门仪照谷历")||
            LEFT("钥匙|合同|东西|客人|工作|机器|文件|设备|费用|资料|时间|之前|之后|至少|师傅|医生|老师|经理|同学|司机|申请|回去|今天|明天|这回"))&&
            (SOON("把凭在去从找排向由到先带交填请花走留放有得换按对付跟等提核搬赶过趁返")||
             RIGHT("本人|亲自|一起|凌晨|一早|半夜|重新|提前|至少|好几|两天|几个|明早|上午|下午")))
            return PY(8,29,3);
        break;
    case CH('背'):
        if(LAST("手脚后椅腰脊牛马龟")||RIGHT("诵|书法|课文|台词|古诗|唐诗|单词|着家|着父母|着大家|着同事|着老师|着朋友|着人偷")||
           (next==CH('上')&&LEFT("趴在我|趴在他|趴在她|的")))return PY(4,29,4);
        if(RIGHT("书包|吉他|相机|画板|行李|药箱|孩子|妹妹|弟弟|老人|伤员|竹筐|竹篓|着书包|着竹|着琴|着吉|着行|着相|着睡|着一袋|着画|着小孩|着孩子|走|过河|上楼|下楼|上车|过桥|起来|起书包|上书包|不动|我一|他一|你一|她一")||
           (LEFT("轮流|轮着|换着|交替")&&(!n||SOON("吧回走上过")))||
           (SOON("过到进上回下去在")&&i&&haslast(x,i,6,CH('把'))&&!RIGHT("过的|过一遍|过几遍|过这首")))
            return PY(4,29,1);
        break;
    case CH('种'):
        if(!LAST("一两三四五六七八九十这那哪每几多各另某同品物良树花麦选原播菌工语")&&
           (LEFT("再|能|改|春天|秋天|夏天|冬天|立春|立秋|时候|几时|何时|分开|轮流|试着|接|亲手|亲自")||
            (LAST("时春年刚前后")&&SOON("的下了"))||RIGHT("成了|下去|蒜|棉花|一棵|一排|几棵|几盆|几株|两种|三种|一片|瓜|小麦|农作物|玉米|果树|土豆|油菜|花生|西红柿|番茄|辣椒|蔬菜|水稻|葡萄|红薯|大豆|小葱")))
            return PY(18,55,4);
        if(LAST("这那哪几一两二三四五六七八九十各多某每")&&next!=CH('在'))return PY(18,55,3);
        break;
    case CH('查'):
        if(RIGHT("医生|主任|老师|大夫|经理|教授|教练|记者|编辑|医师|女士|同学|先生|师傅")){
            if(LEFT("可|能|网上|号码|扫码|上网|编号|帮我|去|查询|如何|怎么|在线"))return PY(19,25,2);
            if(LEFT("缺|少|差|给了|认准了|请了|由|换|遍|的|谢谢|找|请|联系|通知|轮到|有请"))return PY(18,25,1);
        }
        break;
    case CH('盛'):
        if(!LAST("旺丰茂昌兴繁强鼎隆全极")&&
           (SOON("碗进出菜满糖汤粥饭酒水油好在入到")||RIGHT("着|了|的是|半|多少|一小|一大|一勺|一盘|一杯|一碟|凉水|热水|不下|不了|得下|得了|一碗|牛奶|豆浆|食用油|汽油")))return PY(19,35,2);
        break;
    case CH('重'):
        if((last==CH('多')&&n&&!SOON("啊呀嘛吗呢的了吧才就都也要大视量")&&!RIGHT("东西|一些|一点|几斤|几公斤|任务|多高|多长"))||
           (LEFT("又一")&&!RIGHT("要|大"))||RIGHT("拾|逢|印|走|读|温|游|返|播|唱|写|修|试|又一重"))return PY(19,55,2);
        break;
    case CH('散'):
        if(LAST("零懒松")||LEFT("懒散|零零散|松松散")||RIGHT("装|客|架|沙|货|文|漫"))return PY(24,32,3);
        break;
    case CH('长'):
        if(LAST("最太较超更加")&&!SOON("大高出成个满"))return PY(19,34,2);
        break;
    case CH('着'):
        if(last==CH('点')&&SOON("一这那纸蜡火香灯烟"))return PY(18,30,2);
        if(LAST("看望盯围举守借对迎拿")&&next==CH('火')&&n>1&&oneof(right[1],u"苗焰车炉把堆光星花柴"))return PY(18,27,5);
        break;
    case CH('发'):
        if(LAST("头毛秀卷染理")&&!RIGHT("现|生|放|出|展|表"))return PY(7,25,4);
        break;
    case CH('空'):
        if(next==CH('出'))return PY(13,55,4);
        break;
    case CH('曾'):
        if(RIGHT("叔|伯|阿姨|大姐|大哥|老师|先生|女士|医生|师傅"))return PY(22,35,1);
        break;
    case CH('和'):
        if(LEFT("面|面团|面粉")&&next==CH('好')&&!RIGHT("好朋友|好人|好伙伴"))return PY(14,49,2);
        break;
    case CH('卡'):
        if(LAST("哨关设")&&next!=CH('车'))return PY(16,38,3);
        break;
    }
    #undef PY
    return ltv_context(x,i,len);
}
