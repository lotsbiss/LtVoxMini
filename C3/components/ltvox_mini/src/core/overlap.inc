/* Resolve overlapping segments before sandhi. One word may finish on
   the first character of the next dictionary hit (e.g., 队长 + 长长地).
   Handle the adjustment verb separately from a tune and a transfer. */
static void boundaries(const S64View *v,S64Text *s,int len){
    const uint16_t *x=s->han;
    for(int i=0;i<len;i++){
        const int n=len-i-1;
        const uint16_t c=x[i],*right=x+i+1,last=i?x[i-1]:0,next=n?*right:0;
        S64Phones *p=s->py+i;
        if(c==CH('没')){
            if(LEFT("淹|沉|埋|隐|湮|覆|吞|浸|泯|全军覆")||RIGHT("落|入水|入海|入云|入夜色|入黑暗|顶之灾|过膝|过头顶|过了脚|过了鞋|过脚|过鞋|过腰|过胸|过小腿|过脖"))
                like_char(v,p,CH('莫'),4);
            else if(next!=CH('收')&&((i>=2&&x[i-2]==c)||(n>=2&&right[1]==c)||RIGHT("尾|头|脑|眼|完|心|用|脸|事|有|想到|看|听|做|打算|法|办法|意思|关系|能|来|去|见|空|想到|多久|问题|什么|钱|到|过多久")))
                like_char(v,p,CH('梅'),2);
        }else if(c==CH('了')&&(LEFT("没完没|一了百|受不|办不|干不|走不|做不|去不|吃不|睡不|挡不|不得|来不|忘不|少不|停不|看不|听不|免不|离不"))){
            like_char(v,p,CH('辽'),3);
        }else if(c==CH('调')){
            int object=LEFT("声音|音量|屏幕|音箱|把音|往左|往右|向左|向右|往上|往下|向上|向下|空|微|协|谐|调一|空调|轻轻|稍微|重新|再|帮我|把它|往回|向前|向后");
            int noun=LEFT("音|语|曲|声|情|调门|色|腔|基|格|单|步|论|低|高|强|旋律的|大|小|口|升|降|语气和声");
            if(LEFT("音调|声调|曲调|语调")||(LEFT("上|下")&&RIGHT("利率|价格|幅度|音量|到|了")))object=1;
            if(LEFT("空|协调|微")&&!LEFT("凌空"))like_char(v,p,CH('条'),2);
            else if(RIGHT("查|研|令|离|动|度|职|用|派|取|往|配人员|转|走|头|任|集|拨|换|档案|兵|子|号|入|出|岗|侃")||LEFT("借|抽|调动|人事|外派|征|离|召|异地"))
                like_char(v,p,CH('吊'),4);
            else if(noun&&!object)like_char(v,p,CH('吊'),4);
            else if(object||RIGHT("整|节|低|高|大|小|亮|暗|快|慢|宽|窄|准|好|到|回|成|一|两|几|半|试|校|音|频|色|和|焦|电|温|制|料|理|皮|教|味|养|解|平|一下|了一|得|不动|不准|不对|过来|出来|清楚|开|柔|细|粗|近|远|为|至|慢点"))
                like_char(v,p,CH('条'),2);
        }else if(c==CH('地')&&LEFT("长长|慢慢|轻轻|悄悄|高兴|快乐|认真|仔细|缓缓|静静")){
            like_char(v,p,CH('的'),5);
        }else if(c==CH('钮')&&next==CH('往')&&n>1&&oneof(right[1],u"左右里外上下一两")){
            s->flags[i]|=8u; /* end of 旋钮 | 往左, not a 3-syllable word */
        }else if(c==CH('长')){
            int title=LAST("队师班院校厂连局科行村所团排庭省舰馆股处部乡县台镇段营园厅室社官司船家组会警站店秘书军旅机场");
            if(next==c&&title)like_char(v,p,CH('掌'),3);
            else if((last==c&&SOON("地的"))||(next==c&&n>1&&oneof(right[1],u"地的"))||
                   (i>=2&&last==c&&x[i-2]==c)||RIGHT("文本|文|句|篇|段|音|波|线|方|假|途|按|期|链|列表|时间|夜|跑|风|途|短|路|度|腿|裙|靴|廊|颈鹿|尾巴|鼻子|筒|江|城|短|远|途|期|时间|达|久|安|沙|春|发|袖|裤|方形|篇|宽|线|年|征|枪"))
                like_char(v,p,CH('常'),2);
        }
    }
}
