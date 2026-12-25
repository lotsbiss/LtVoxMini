/* Utterance grammar for equipment, actions and stative complements.
   This layer consumes Han characters only and never edits training labels.
   Word lists use the same suffix / prefix matcher as mandarin.inc. */
static int anyword(const uint16_t *,int,const uint16_t *,int);
static uint16_t spoken_context(const uint16_t *s,int i,int n){
    const uint16_t c=s[i],*right=s+i+1;
    const int m=n-i-1;
#define ENDS(words) anyword(s,i,u##words,1)
#define BEGINS(words) anyword(right,m,u##words,0)
    switch(c){
    case u'行':
        /* Travelling together, compared with a peer or a row. */
        if(ENDS("同")){
            if(BEGINS("业|评议|评审|竞争|评价|的意见|的看法|的建议|的认可|的支持|的产品|公司|厂家|机构|专家|企业|交流|之间|眼中|眼里|都知道|都在")||
               ENDS("业界同|业内同|专业同|国内同|各位同|各路同|国外同"))
                return CNPY(14,34,2);
            if(BEGINS("的旅|的乘|的游|的朋|的伙|的同学|的同事|的家|的路|的小|的孩|的客|者|旅客|人员|出发|前往|去|回|一路|上路|到达")||
               ENDS("结伴同|可以同|不能同|一路同|愿意同|一起同|与我同|与他同|与她同|与您同|与你同|和他同|和我同|和她同|和你同|相约同|陪我同|携手同|与我们同"))
                return CNPY(17,45,2);
        }
        if(ENDS("逐|隔|跨|整|首|末|同一") &&
           !BEGINS("走|进|程|车|动|为|驶"))return CNPY(14,34,2);
        break;
    case u'得':
        /* Preceding nouns or a topic ending in 起来, not a degree
           complement as in 响得久 / 拍得重 / 来得及. */
        if((ENDS("指令|配置|程序|文件|数据|代码|参数|主板|设备|芯片|线程|模块|电池|号码|地址|按钮|工程|时钟|频率|电压|消息|报告|明早|后天|今晚|今天下午|明天早上|这次|这回|事情|东西|问题|任务|大家|孩子|老师|师傅|工程师|队长|班长|行长|起来") &&
            BEGINS("先|再|从|要|放|花|留|等|换|改|靠|调|做|看|算|让|加|去|按|给|拿|多|慢慢|重新|赶|开|关|提前|检查|手动|通过|分开|尽快|注意|接|一起|单独|立刻|用|在|保留|提交|备份|安装|交给|向|考虑|装|准备|寄|带|当|早点|坐|跑|安排|设置|拔|拆|拧|修|发|找|选|报|返回|进|回|送|读|清|写|删|听|来"))||
           (ENDS("还|也|就|真|总|都|恐怕") &&
            BEGINS("把|先|再|花|等|抓紧|注意|去|重新|提早|提前")))
            return CNPY(8,29,3);
        break;
    case u'为':
        if(ENDS("另存|保存|暂存|转存|导出|导入|标记|选择|显示|识别|设置|设定|更改|配置|转换|编码|解码|命名|输出|输入|默认|预设|定义|初始化|改写|替换|切换|更新|调整|标注|格式化|翻译|计算|记录|总结|归类|指定|表示|划分|简称|修改") &&
           !BEGINS("了|何"))return CNPY(0,51,2);
        break;
    case u'背':
        /* Distinguish loads and recitation from doing something in secret. */
        if(BEGINS("着相机|着照相机|着单反|着摄影机|着摄像机|着电脑|着笔记本电脑|着乐器|着吉他|着提琴|着装备|着工具|着行囊|着帐篷|着背篓|着箱|着袋|着包袱|着一袋|着一筐|着一箱|着一捆|着一把|着一床|着竹篓|着沉重的|着粮食|着木头|着行李|着雨伞|着琴|着水壶|着书包|着重物|着货物|着画板|着登山包|着双肩包|着大包|着小包|着旅行包|着行装|着砖|着麻袋"))
            return CNPY(4,29,1);
        if(BEGINS("着家人|着父母|着老板|着同事|着老师|着大家|着领导|着课文|着单词|着古诗|着台词|着公式|着乘法|着书上的|着我偷偷|着他偷偷|着她偷偷"))
            return CNPY(4,29,4);
        break;
    case u'觉':
        if(ENDS("睡|补|睡个|补个|睡一|补一|睡个好|补个好|睡一小|回笼|睡午|睡懒|睡大|睡好|眯一|睡上一个好") &&
           !BEGINS("得|察|悟"))return CNPY(15,40,4);
        break;
    case u'转':
        if(BEGINS("着|个不停|不停|得飞快|得好快|了一圈|了半圈")&&
           !ENDS("左|右|往左|往右|翻|扭")&&!BEGINS("着弯"))return CNPY(18,52,4);
        break;
    case u'着':
        if(ENDS("亮|闪|开|关|熄|挂|留|放|拿|站|坐|等|看|守|连接|盯|转|转动|跑|运转|运行|靠|抓|响|抱|摆|戴|穿|照|忙|显示")&&
           (!m||BEGINS("呢|的|吗|呀|啊|吧|就|等|没|不|别|同|在|和|也|还|看|听")))
            return CNPY(18,27,5);
        break;
    case u'数':
        /* A verb after an invitation, in contrast to mathematical nouns
           and the second character of 人数 / 个数. */
        if(((!i&&!BEGINS("张|根|箱|颗|辆|瓶|袋|盘|杯|包|秒|票|格|圈|片|粒|人次|人数十"))||ENDS("我来|你来|他来|她来|请|帮忙|再|先|都在|正在|一起|负责|帮我|仔细|慢慢|认真|开始|帮着|挨个|轮流|试着|接着|别忘了|去|来帮忙|直接|正要|挨着|从头|重新|自己"))&&
           BEGINS("人数|个数|人头|人次|人名|人有|箱|票|车|鸡|鸭|羊|书|袋|包|张|杯|硬币|零件|星|台阶|格|根|手指|钱|卡片|瓶|盘|颗|花瓣|叶子|日子|秒|孩子|桌上|有几|这些|一下|一遍|铅笔|苹果|糖|座位|行数|件数|次数|圈数|条数|页数|多少|完了|清楚"))
            return CNPY(20,47,3);
        break;
    }
#undef BEGINS
#undef ENDS
    return 0;
}
