// Shared context rules for LtVox and LtVoxMini. Run after the dictionary
// and before tone sandhi. A zero result defers to the original reading.
#pragma once
#include <stdint.h>
#ifdef __cplusplus
typedef char16_t LtvChar;
#else
typedef uint16_t LtvChar;
#endif
static int ltv_in(LtvChar c,const LtvChar *set){
    while(*set)if(*set++==c)return 1;
    return 0;
}
// Both lexicons use the same initial/final numbering. Pack only the
// phonetic fields; boundary, name and erhua metadata stay in the adapter.
#define LTV_PY(c,f,t) ((uint16_t)((c)|((f)<<5)|((t)<<12)))
static __attribute__((noinline,optimize("Os"))) uint16_t
ltv_context(const LtvChar *s,int i,int n){
    const LtvChar c=s[i],p=i?s[i-1]:0,q=i>1?s[i-2]:0;
    const LtvChar a=i+1<n?s[i+1]:0,b=i+2<n?s[i+2]:0,d=i+3<n?s[i+3]:0;
    switch(c){
    case u'调':
        if(ltv_in(p,u"音声腔曲色格论低高单强") &&
           !(ltv_in(p,u"高低")&&ltv_in(a,u"节整温速")))return LTV_PY(8,40,4); /* diao4 */
        if(ltv_in(a,u"查动配度遣任离职"))return LTV_PY(8,40,4); /* diao4 */
        if(ltv_in(a,u"低高小大到节整准试和温速光平好慢快")||
           (a==u'一'&&ltv_in(b,u"点下调"))||ltv_in(p,u"左右微细再"))return LTV_PY(9,40,2); /* tiao2 */
        break;
    case u'校':
        if(ltv_in(a,u"对正准验勘订核稿样阅")&&!ltv_in(p,u"学全高校"))return LTV_PY(15,40,4); /* jiao4 */
        break;
    case u'差':
        if(p==u'出'&&a!=u'错')return LTV_PY(19,28,1); /* chai1 */
        if(p==u'相'||p==u'误'||ltv_in(a,u"距别异值额价"))return LTV_PY(19,25,1); /* cha1 */
        break;
    case u'切':
        if(ltv_in(p,u"一亲急密确迫恳关殷深真")&&a!=u'刀')return LTV_PY(16,39,4); /* qie4 */
        if(ltv_in(a,u"菜肉片丝丁块开成好碎断换割分除下削面入掉段刀葱瓜")||
           ltv_in(p,u"刀剪横竖再"))return LTV_PY(16,39,1); /* qie1 */
        break;
    case u'着':
        if((p==u'火'&&ltv_in(a,u"了啦呢"))||a==u'火'||a==u'急'||
           (ltv_in(p,u"点睡烧找")&&a==u'了'))return LTV_PY(18,30,2); /* zhao2 */
        break;
    case u'场':
        if(a==u'电'&&b==u'影')return LTV_PY(19,34,3); /* chang3 */
        if((a==u'比'&&b==u'赛')||(a==u'演'&&b==u'出'))return LTV_PY(19,34,3); /* chang3 */
        if(ltv_in(a,u"雨雪")||(ltv_in(a,u"大小暴")&&ltv_in(b,u"雨雪")))return LTV_PY(19,34,2); /* chang2 */
        break;
    case u'背':
        if((ltv_in(p,u"在到趴靠贴伏")&&a==u'上')||ltv_in(a,u"部面后景叛诵")||
           (a==u'着'&&ltv_in(b,u"我他她")&&ltv_in(d,u"偷私瞒")))return LTV_PY(4,29,4); /* bei4 */
        if((a==u'在'&&b==u'背')||(a==u'着'&&ltv_in(b,u"它包书背孩行"))||
           (a==u'上'&&ltv_in(b,u"书包行")))return LTV_PY(4,29,1); /* bei1 */
        break;
    case u'种':
        if(ltv_in(p,u"一二两几某品物树这那多各每三四五六七八九十")&&a!=u'在')break;
        if(a==u'在'||ltv_in(a,u"植花地田菜树粮瓜豆稻麦"))return LTV_PY(18,55,4); /* zhong4 */
        break;
    case u'曾':
        if(a==u'经')return LTV_PY(23,35,2); /* ceng2 */
        if(a==u'老'&&b==u'师')return LTV_PY(22,35,1); /* zeng1 */
        if((!i||ltv_in(p,u"系知叫找问是请姓给"))&&ltv_in(a,u"国伟明晓志文建小华庆强云俊")&&
           ((d==u'先'||d==u'女'||d==u'老'||d==u'教')||i+3==n))return LTV_PY(22,35,1); /* zeng1 */
        break;
    case u'个':
        if(ltv_in(p,u"这那哪每几一两二三四五六七八九十百千万亿"))return LTV_PY(12,27,5);
        break;
    case u'看':
        if(p==u'看'&&!a)return LTV_PY(13,32,5);
        break;
    case u'转':
        if(a==u'每'&&b==u'分')return LTV_PY(18,52,4); /* zhuan4 */
        break;
    case u'为':
        if(ltv_in(p,u"率度额值压量数频价速约")||(p==u'扣'&&q==u'折')||(q==u'电'&&p==u'流')||(q==u'范'&&p==u'围')||(p==u'期'&&q==u'日')||
           (p==u'号'&&q==u'编'))return LTV_PY(0,51,2); /* wei2 */
        break;
    }
    return 0;
}
#undef LTV_PY
