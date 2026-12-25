/* Local ambiguities resolved after lexical matching, before tone sandhi.
   All changes are to input labels. The renderer never sees the original
   spelling. The lookup borrows an existing syllable, not another token. */
static void like_char(const S64View *v,S64Phones *p,uint16_t c,unsigned tone){
    S64Phones q;
    if(s64_phones(v,s64_char(v,c),&q)){
        if(tone)q.tone=(uint8_t)tone;
        *p=q;
    }
}
static void reading(const S64View *v,S64Text *s,int len){
    const uint16_t *x=s->han;
    for(int i=0;i<len;i++){
        const int n=len-i-1;
        const uint16_t c=x[i],*right=x+i+1,last=i?x[i-1]:0,next=n?*right:0;
        S64Phones *p=s->py+i;
        if(c==CH('没')&&next==CH('收')){
            /* 'not received' versus 'confiscate'. Preserve confiscation
               even before a matching verb when passive/legal cues exist. */
            if(LEFT("依法|予以|予|被|已被|一律|全部|强制|当场|扣押|罚款并|决定|应当|将被|遭到|遭")||
               RIGHT("收了|收的违禁|收非法|收违法|收财产|收全部|收其|收赃|收所得|收物品|收并|收销毁"))
                like_char(v,p,CH('莫'),4);
            else if(RIGHT("收到|收着|收过|收钱|收款|收件|收货|收信|收下|收拾|收好|收齐|收全|收完|收回|收走|收起|收进|收工|收费|收据|收音|收益|收入|收条|收发|收集|收看|收听|收获|收成|收纳|收盘|收尾|收敛")||
                    LEFT("一直|从来|还|都|怎么|也|始终|根本|收|并|迟迟"))
                like_char(v,p,CH('梅'),2);
        }else if(i&&last==c&&oneof(c,u"看听想试问读学教尝瞧聊说查找逛走坐写猜讲摸敲")&&
                 (i<2||x[i-2]!=c)&&next!=c){
            p->tone=5;
        }else if(c==CH('长')&&LEFT("变|太|较|够|过|拉|嫌|太过|越来越")&&!SOON("大高出满成个辈官江春安沙城")){
            like_char(v,p,CH('常'),2);
        }else if(c==CH('弹')&&!LAST("子炮枪导炸核榴飞空霰实")&&RIGHT("得|完|奏|过|琴|吉他|钢琴|古筝|琵琶|一曲|下去|给|出来")){
            like_char(v,p,CH('谈'),2);
        }else if(c==CH('教')&&RIGHT("我|他|她|您|你|孩子|学生|大家|小朋友|人学|教")&&!LAST("宗佛道天基请")){
            like_char(v,p,CH('交'),1);
        }else if(c==CH('种')){
            if(LAST("每各一两二三四五六七八九十几多那这哪某百千"))like_char(v,p,CH('中'),3);
            else if(!LAST("品物兵育接工人税语树病车险选原播资")&&RIGHT("在|到|下|上|好|植|满|了|进|完|地"))like_char(v,p,CH('中'),4);
        }else if(c==CH('转')&&(RIGHT("动|圈|速|轴|盘|得快|得慢|了几圈|一圈")||LEFT("旋|运|自|公|空|飞快地"))){
            like_char(v,p,CH('转'),4);
        }else if(c==CH('数')&&RIGHT("一下|一数|了数|清楚|出来|一遍|得清|不清|到十|一二|得过来|不完|不尽|落|钱|羊")){
            like_char(v,p,CH('暑'),3);
        }else if(c==CH('背')&&RIGHT("着书包|着背包|着他|着她|着孩子|着行李|上书包|上背包|起|书包|包|在背上")){
            like_char(v,p,CH('杯'),1);
        }else if(c==CH('量')&&(RIGHT("一量|一下|尺寸|身高|体温|血压|长度|尺码|多少|了量")||LEFT("量一|测|丈|掂|估"))&&!LEFT("数|力|重|测量|产|容|质|能|总|分|剂")){
            like_char(v,p,CH('良'),2);
        }else if(c==CH('卡')&&RIGHT("住|在喉|在嗓|在门缝|在中间|壳|脖子")){
            like_char(v,p,CH('恰'),3);
        }
    }
}
