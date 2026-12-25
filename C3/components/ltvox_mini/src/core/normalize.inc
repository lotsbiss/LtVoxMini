// SPDX-License-Identifier: Apache-2.0
// Adapted from LtVox's S3 normalizer.
// Input and output buffers have two extra sentinel positions. All spans
// are bounded. The caller owns storage so live synthesis needs no heap.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "controls.h"


namespace {
namespace ltv_text {
using C=char16_t;
using B=uint8_t;
using I=uint32_t;
inline int numb(C x){return x-u'0';}
inline bool dig(C x){return x>=u'0'&&x<=u'9';}
inline bool latin(C x){return (x>=u'a'&&x<=u'z')||(x>=u'A'&&x<=u'Z');}
inline bool cn(C x){return x>=0x4e00&&x<=0x9fff;}
inline bool white(C c){return c==32||c==9||c==13||c==10||c==0x3000;}
inline char lower(C c){return char(c>='A'&&c<='Z'?c+32:c);}
template<class T> bool in(T c,const T* s){for(;*s;s++)if(*s==c)return true;return false;}
bool edge(const C* a,int n,const C* s,bool last){
    while(s&&*s){
        if(*s=='|'){++s;continue;}
        int k=0;while(s[k]&&s[k]!='|')k++;
        if(k<=n){
            int start=last?n-k:0;
            int j=0;while(j<k&&a[start+j]==s[j])++j;
            if(j==k)return true;
        }
        s+=k;
    }
    return false;
}
bool ends(const C* a,int n,const C* s){return edge(a,n,s,true);}

struct Normalizer {
    C *src,*norm,*zhbuf;
    int MAXC,COUNT;
    bool mini;
    int nout,err;
    LtControls *controls=nullptr;
    Normalizer(C *s,C *o,C *tmp,int cap,int outcap,bool small):
        src(s),norm(o),zhbuf(tmp),MAXC(cap),COUNT(outcap),mini(small),nout(0),err(0){}
    int decode(const char*,size_t);
    bool put(C x){if(nout>=COUNT){err=-4;return false;}norm[nout++]=x;return true;}
    void literal(const C* s){while(*s&&put(*s))++s;}
    void literal(const char* s){while(*s&&put(C(*s)))++s;}
    void decimal(const C*,int,bool);
    void englishnum(int);
    void chinesenum(const C*,int,bool);
    int normal(int);
    int special(int i,int n,bool pure);
    int expand(const char *text,size_t bytes){
        int n=decode(text,bytes);
        return n<0?n:normal(n);
    }
};
// UTF-8 input and bounded date, number, unit and mixed-language normalization.
int Normalizer::decode(const char* p,size_t n){
    int pos=0;
    for(size_t i=0;i<n;){
        if(controls)s64_move(controls,(unsigned)i,(unsigned)pos);
        I v=B(p[i++]);int extra=0;
        if(v>=128){
            if(v<194||v>244)return -2;
            extra=v<224?1:v<240?2:3;
            v&=I(127>>(extra+1));
            if(n-i<size_t(extra))return -2;
            for(int j=0;j<extra;j++){
                B low=B(p[i++]);if((low&192)!=128)return -2;v=(v<<6)|(low&63);
            }
            if((extra==2&&v<2048)||(extra==3&&v<65536)||(v>=0xd800&&v<=0xdfff)||v>0x10ffff)return -2;
        }
        if(!v)return -2;
        if(v==31)v=32; // ASCII US is reserved for internally generated joins.
        if((v>=0x3400&&v<=0x4dbf)||(v>=0xf900&&v<=0xfaff))return -5;
        if(v==0xfeff)continue;
        // Supplementary variant of 吉. Other unknown CJK must not disappear.
        if(v==0x20bb7)v=0x5409;
        if(v>65535){
            if(v>=0x20000&&v<0x32400)return -5;
            v=32;
        }
        if(v>=0xff01&&v<=0xff5e)v-=0xfee0;
        if(v==0x2019||v==0x2018)v='\'';
        if(v==0x2212||v==0x2011||v==0x2013||v==0x2014)v='-';
        if(v==0xa0)v=' ';
        if(v==0x3000)v=' ';
        if(v==0xffe5)v=0xa5;
        if(pos>=MAXC)return -4;
        src[pos++]=C(v);
    }
    if(controls){
        s64_move(controls,(unsigned)n,(unsigned)pos);
        controls->next=0;
    }
    src[pos]=src[pos+1]=0;
    return pos;
}
static int toint(const C* s,int n){
    int a=0;for(int i=0;i<n;i++)a=a*10+numb(s[i]);return a;
}
static const C zhnums[]=u"零一二三四五六七八九";
void Normalizer::chinesenum(const C* s,int n,bool digits){
    if(n<=0){put(u'零');return;}
    if(digits||n>12||(n>1&&*s=='0')){
        for(int i=0;i<n;++i)put(zhnums[numb(s[i])]);
        return;
    }
    bool written=false,gap=false;int unitgroup=-1;
    for(int i=0;i<n;i++){
        int k=n-1-i,x=numb(s[i]);
        if(!x){gap=written;continue;}
        if(gap&&!(unitgroup==k/4+1&&k%4==3))put(u'零');
        unitgroup=k/4;
        gap=false;
        if(x!=1||written||k%4!=1)put(zhnums[x]);
        if(k%4)put(u" 十百千"[k%4]);
        written=true;
        if(k/4){
            int j=1;while(j<=k%4&&s[i+j]=='0')j++;
            if(j>k%4)put(u" 万亿"[k/4]);
        }
    }
    if(!written)put(u'零');
}
void Normalizer::englishnum(int k){
    static const char* const ones[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen"};
    static const char* const tens[]={"zero","ten","twenty","thirty","forty","fifty","sixty","seventy","eighty","ninety"};
    if(k<20){literal(ones[k]);put(' ');return;}
    if(k<100){literal(tens[k/10]);put(' ');if(k%10)englishnum(k%10);return;}
    int div=k<1000?100:1000;
    englishnum(k/div);literal(k<1000?"hundred ":"thousand ");
    if(k%div)englishnum(k%div);
}
void Normalizer::decimal(const C* s,int n,bool english){
    int dot=0;while(dot<n&&dig(s[dot]))++dot;
    if(english){
        put(' ');
        if(dot>4||s[0]=='0'){for(int i=0;i<dot;i++)englishnum(numb(s[i]));}
        else englishnum(toint(s,dot));
        if(dot<n){literal("point ");for(int j=dot+1;j<n;j++)englishnum(numb(s[j]));}
    }else{
        chinesenum(s,dot,false);
        if(dot<n){put(u'点');chinesenum(s+dot+1,n-dot-1,true);}
    }
}
static bool isword(const C* p,int n,const char* s){
    int k=0;
    while(*s){if(k==n||!latin(p[k])||lower(p[k])!=*s)return false;++k;++s;}
    return k==n;
}
// Keep known product names intact before a serial number (Intel14900K).
// The lookup reads the same Flash dictionary as the English tokenizer.
extern "C" int ltmini_has_term(const char *,int);
extern "C" int ltmini_has_initialism(const char *,int);
static bool product_prefix(const C *s,int n){
    if(n<3||n>6)return false;
    char key[6];
    for(int i=0;i<n;i++)key[i]=lower(s[i]);
    return ltmini_has_term(key,n)!=0;
}
// Pick the local language, even for a measurement inside a mixed line.
// An ASCII unit suffix alone should not switch the number to English.
static bool chinese_context(const C* s,int n){
    // Inspect the normalized prefix so a Chinese unit can carry across
    // a list separator (98.6 MHz、101 MHz). A new English word ends it.
    while(n && (white(s[n-1])||in(s[n-1],u":,、;=<>~/(【“\""))) --n;
    if(n>=2 && (isword(s+n-2,2,"fm")||isword(s+n-2,2,"am"))){
        n-=2;
        while(n && white(s[n-1]))--n;
    }
    return n && cn(s[n-1]);
}
static const C* zh_unit(const C* p,int n){
    struct Unit {const char* key;const C* name;};
    static const Unit units[]={
        {"hz",u"赫兹"},{"khz",u"千赫兹"},{"mhz",u"兆赫兹"},{"ghz",u"吉赫兹"},
        {"kb",u"千字节"},{"mb",u"兆字节"},{"gb",u"吉字节"},{"tb",u"太字节"},
        {"kbps",u"千比特每秒"},{"mbps",u"兆比特每秒"},{"gbps",u"吉比特每秒"},
        {"ms",u"毫秒"},{"fps",u"帧每秒"},{"db",u"分贝"},{"v",u"伏"},{"mv",u"毫伏"},
        {"a",u"安培"},{"ma",u"毫安"},{"mah",u"毫安时"},{"w",u"瓦"},{"kw",u"千瓦"},
        {"kg",u"千克"},{"km",u"千米"},{"cm",u"厘米"},{"mm",u"毫米"},
        {"us",u"微秒"},{"ns",u"纳秒"},{"thz",u"太赫兹"},{"mw",u"毫瓦"},
        {"bits",u"位"},{"bit",u"位"},{"rpm",u"转每分"},{"uf",u"微法"},
        {"nf",u"纳法"},{"pf",u"皮法"},{"ohm",u"欧姆"},{"kohm",u"千欧姆"}
    };
    for(const auto& u:units)if(isword(p,n,u.key))return u.name;
    return nullptr;
}
static const char* unitname(const C* p,int n,bool one){
    struct Unit {const char* key;const char* name;const char* singular;};
    static const Unit units[]={
        {"hz","hertz",nullptr},{"khz","kilohertz",nullptr},{"mhz","megahertz",nullptr},{"ghz","gigahertz",nullptr},
        {"kb","kilobytes","kilobyte"},{"mb","megabytes","megabyte"},{"gb","gigabytes","gigabyte"},
        {"mbps","megabits per second","megabit per second"},{"gbps","gigabits per second","gigabit per second"},
        {"fps","frames per second","frame per second"},{"ms","milliseconds","millisecond"}};
    for(const Unit& u:units)if(isword(p,n,u.key))return (one&&u.singular)?u.singular:u.name;
    return nullptr;
}
static int skipspace(const C* s,int i,int n){while(i<n&&white(s[i]))++i;return i;}
static int readnum(const C* s,int i,int n){while(i<n&&dig(s[i]))++i;return i;}
static bool isname(C c){return dig(c)||latin(c);}
static bool caps(C c){return c>='A'&&c<='Z';}
static bool hasfield(const C* s,int n){
    while(n&&(white(s[n-1])||in(s[n-1],u"为是:")))n--;
    return ends(s,n,u"号码|尾号|编号|型号|验证码|电话|密码|序列号|门牌号|房间号|账号|邮编|工号|序号|学号|单号|代码|证号|端口");
}
// Mainland mobile numbers, unbroken or grouped as 3-4-4. Only consume
// a complete number. Keep identifiers, quantities and dates on their own paths.
static int mobile_end(const C* s,int i,int n,bool pure){
    if(pure || (i && isname(s[i-1])))return 0;
    int a=i;
    if(i+2<=n && s[i]=='8' && s[i+1]=='6' && n-i>=13){
        i=skipspace(s,i+2,n);
        if(i<n && s[i]=='-')++i;
    }else if(i+3<=n && s[i]=='+' && s[i+1]=='8' && s[i+2]=='6'){
        i=skipspace(s,i+3,n);
        if(i<n && s[i]=='-')++i;
    }
    if(n-i<11 || s[i]!='1'||s[i+1]<'3'||s[i+1]>'9')return 0;
    int prefix=a;
    while(prefix && (white(s[prefix-1])||in(s[prefix-1],u"为是:"))) --prefix;
    const bool bare_number=ends(s,prefix,u"号码")&&!ends(s,prefix,u"证件号码|身份证号码|卡号码|订单号码|快递号码|车牌号码|座机号码|固定号码");
    const bool named=bare_number||ends(s,prefix,u"手机|手机号|手机号码|电话号码|电话|联系电话|联系方式|拨打|拨通|热线");
    if(!named && (hasfield(s,a)||ends(s,prefix,u"订单号|订单|卡号|账号|单号|学号|工号|快递号|流水号|身份证号")))return 0;
    int j=readnum(s,i,n);
    if(j==i+3){
        for(int k=0;k<2;++k){
            if(s[j]=='-')++j;
            else if(white(s[j]))j=skipspace(s,j,n);
            else return 0;
            int end=readnum(s,j,n);
            if(end-j!=4)return 0;
            j=end;
        }
    }else if(j!=i+11)return 0;
    const int m=skipspace(s,j,n);
    if(isname(s[j]) || (m>j && latin(s[m]) && !named) || (s[j]=='.'&&dig(s[j+1])) || (s[j]==','&&readnum(s,j+1,n)==j+4) ||
       in(s[m],u"%万亿年月日个次米元人辆台张秒条行项份名位件套块颗粒组页只本杯点段笔瓶架站盘卷根家种场对升克吨斤公里赫瓦度兆℃°℉"))return 0;
    return j;
}

// Structured spans have priority over individual decimal numbers.
// No partial matches of a mobile number, date or multi-part identifier.
// Chinese domestic standard identifiers. Only established code shapes with
// a numeric designation are consumed. Preserve English prose, paths and e.g. GB units.
#ifdef LT_CN7
static int ltm_standard(Normalizer &q,int i,int n,bool pure){
    const C *s=q.src;
    if(i+2>=n||!latin(s[i])||!latin(s[i+1])||
       (i&&(isname(s[i-1])||in(s[i-1],u"/\\.:_@"))))return i;
    int j=i;
    while(j<n&&latin(s[j])&&j-i<=3)++j;
    if(j-i!=2)return i;
    const int prefix_end=j;
    const char *codes[]={"gb","yy","jb","ny","hg","hj","qc","qb","sn","jt","yd","dl","sl",
        "sj","ws","bb","sy","ly","jg","ch","cj","dz","jj","sc","sh","tb","xb","mt",
        "wj","wh","wb","cb","cy","da","ej","fz","mh","mz","nb","yz","ga",
        "sb","ls","gh","yj","jy","jr","gy","hb","hs","hy","td","ys"};
    bool known=false;
    for(auto code:codes)if(isword(s+i,j-i,code)){known=true;break;}
    if(!known)return i;
    j=skipspace(s,j,n);
    const bool has_sep=j<n&&s[j]=='/';
    if(has_sep){
        j=skipspace(s,j+1,n);
        if(j>=n||lower(s[j])!='t')return i;
        j=skipspace(s,j+1,n);
    }else{
        // Without /T require a common mandatory prefix, avoid matching e.g. "GB 32".
        if(!(isword(s+i,2,"gb")||isword(s+i,2,"yy")||isword(s+i,2,"ws")||
             isword(s+i,2,"ga")||isword(s+i,2,"hj")))return i;
        if(i&&dig(s[i-1]))return i;
        int b=i;
        while(b&&white(s[b-1]))--b;
        if(b&&dig(s[b-1]))return i;
    }
    const int number=j;
    int k=readnum(s,j,n);
    if(k-j<(has_sep?1:3)||k-j>7)return i;
    for(int section=0;section<3 && k<n && s[k]=='.'&&k+1<n&&dig(s[k+1]);section++){
        const int x=readnum(s,k+1,n);
        if(x-k>5)return i;
        k=x;
    }
    const int body=k;
    int hy=skipspace(s,k,n),year=0;
    if(hy<n&&s[hy]=='-'){
        const int b=skipspace(s,hy+1,n),e=readnum(s,b,n);
        if(e-b!=4||s[b]<'1'||s[b]>'2')return i;
        year=b;k=e;
    }
    if(k<n&&(isname(s[k])||in(s[k],u"/\\_@")||(s[k]=='.'&&k+1<n&&isname(s[k+1]))))return i;
    if(pure){
        // Preserve all-English contexts, but accept a standalone Chinese code.
        int left=i;
        while(left>0&&white(s[left-1]))--left;
        if(left&&latin(s[left-1]))return i;
        const int right=skipspace(s,k,n);
        if(right<n&&latin(s[right]))return i;
    }
    for(int p=i;p<prefix_end;p++){
        q.put(C(lower(s[p])-'a'+'A'));q.put(u'、');
    }
    if(has_sep){q.put('T');q.put(u'、');}
    // Word boundaries keep digit tones independent of adjacent 一 / 三声 / 汉字.
    for(int p=number;p<body;p++){
        q.put(s[p]=='.'?u'点':zhnums[numb(s[p])]);q.put(' ');
    }
    if(year){
        q.put(u'杠');q.put(' ');
        for(int p=year;p<k;p++){q.put(zhnums[numb(s[p])]);q.put(' ');}
    }
    return k;
}
#endif
int Normalizer::special(int i,int n,bool pure){
    const C c=src[i],prev=i?src[i-1]:0,right=src[i+1];
#ifdef LT_CN7
    if(!pure&&latin(c)){const int next=ltm_standard(*this,i,n,pure);if(next>i)return next;}
#endif
    if(c==u'Ω'||c==u'Ω'){literal(u"欧姆");return i+1;}
    if((c=='k'||c=='K'||c=='M')&&(right==u'Ω'||right==u'Ω')){
        literal(c=='M'?u"兆欧姆":u"千欧姆");return i+2;
    }
    if((c==u'μ'||c==u'µ')&&in(right,u"FfASsV")){
        put(u'微');put(right=='A'?u'安':right=='V'?u'伏':in(right,u"Ss")?u'秒':u'法');
        return i+2;
    }
    if(prev=='.'&&i+3<=n&&isword(src+i,3,"wav")&&!isname(src[i+3])){
        literal(" wave ");return i+3;
    }
    if(c=='@'&&i&&latin(right)){literal(" at ");return i+1;}
    if(c=='.'&&i&&isname(prev)&&latin(right)&&
       !(caps(prev)&&caps(right))){literal(" dot ");return i+1;}
    if((c=='/'||c=='\\')&&(isname(prev)||in(prev,u":/\\_"))){
        literal(c=='/'?u"斜杠":u"反斜杠");return i+1;
    }
    if(c==':'&&in(right,u"/\\")){literal(u"冒号");return i+1;}
    if(c=='_'&&isname(prev)&&isname(right)){literal(u"下划线");return i+1;}
    if((c=='r'||c=='R')&&!latin(prev)&&n-i>=6&&isword(src+i,4,"risc")&&src[i+4]=='-'&&
       lower(src[i+5])=='v'&&!isname(src[i+6])){
        literal("risk five ");return i+6;
    }
    if(!pure&&in(c,u"+-=×÷*/:~")&&i){
        int l=i,r=skipspace(src,i+1,n);
        while(l&&white(src[l-1]))--l;
        if(l&&dig(src[l-1])&&r<n&&dig(src[r])){
            if(c=='-'){
                int a=l;while(a&&dig(src[a-1]))--a;
                if(a&&latin(src[a-1]))return i; // model suffix
                int b=readnum(src,r,n);
                put(src[b]=='='||ends(src,a,u"计算|算式")?u'减':u'到');
            }else if(c=='=')literal(u"等于");
            else if(c==u'÷'||c=='/')literal(u"除以");
            else put(c=='+'?u'加':c==':'?u'比':c=='~'?u'到':u'乘');
            return r;
        }
    }
    if(!dig(c))return i;
    int j=readnum(src,i,n),len=j-i;
    // A sequence of dotted components is a version or address, except
    // for YYYY.MM.DD. Preserve each dot and every leading zero.
    if(src[j]=='.'&&dig(src[j+1])){
        int b=readnum(src,j+1,n);
        if(src[b]=='.'&&dig(src[b+1])){
            int d=readnum(src,b+1,n);
            const bool date=len==4&&!latin(prev)&&b-j<=3&&d-b<=3&&src[d]!='.'&&
                toint(src+j+1,b-j-1)>=1&&toint(src+j+1,b-j-1)<=12&&
                toint(src+b+1,d-b-1)>=1&&toint(src+b+1,d-b-1)<=31;
            if(date)return i;
            while(src[d]=='.'&&dig(src[d+1]))d=readnum(src,d+1,n);
            for(int k=i;k<d;++k){
                if(pure){
                    if(src[k]=='.')literal(" point ");
                    else{put(' ');englishnum(numb(src[k]));}
                }else put(src[k]=='.'?u'点':zhnums[numb(src[k])]);
            }
            return d;
        }
    }
    if(pure)return i;
    if(latin(prev)&&len>=5&&latin(src[j])){
        chinesenum(src+i,len,true);return j;
    }
    if(isname(prev))return i;
    if((len==3||len==4)&&in(src[j],u"- ")){
        int b=skipspace(src,j+1,n),d=readnum(src,b,n);
        // Domestic area code plus subscriber number, or 400/800 hotline.
        if(src[i]=='0'&&(d-b==7||d-b==8)&&!isname(src[d])){
            chinesenum(src+i,len,true);put(u'、');chinesenum(src+b,d-b,true);return d;
        }
        if(len==3&&(toint(src+i,3)==400||toint(src+i,3)==800)&&
           d-b==3&&in(src[d],u"- ")){
            int k=skipspace(src,d+1,n),end=readnum(src,k,n);
            if(end-k==4&&!isname(src[end])){
                chinesenum(src+i,3,true);put(u'、');chinesenum(src+b,3,true);
                put(u'、');chinesenum(src+k,4,true);return end;
            }
        }
    }
#ifdef LT_CONTEXT_FOLLOWUP
    // Pronounce short service numbers only in telephone context. Never
    // consume a part of a decimal, serial, number with units or mobile.
    if(len>=3 && len<=8 && !isname(src[j])){
        int k=i;
        while(k && in(src[k-1],u" 是为:"))--k;
        const bool call=ends(src,k,u"拨打|致电|拨通|拨号|客服热线|热线电话|咨询热线|服务电话|联系电话|客服电话|客服号码|热线号码|服务号码|客服专线|举报热线|服务热线|拨打电话|拨打号码|热线|电话|回拨|拨入|拨出|呼叫|打给");
        int end=skipspace(src,j,n);
        const C next=src[end];
        const bool boundary=(end==n || in(next,u"，。；、！？）,?!;:。…\n\r") ||
            (next=='.'&&!dig(src[end+1])) ||
            edge(src+end,n-end,u"查询|咨询|办理|热线|转|联系|客服|电话|收听|确认|进行|人工|求助|按|试试|取消|申请|了解|获取|报修|查|即可|或者|和|并|然后|时|的|后|吗|吧|了|就|能|都|可以|重新|来|去",false));
        if(call&&boundary){
            for(int p=i;p<j;p++){
                if(mini&&p>i)put(src[p]==src[p-1]?u'、':u' ');
                put(src[p]=='1'?u'幺':zhnums[numb(src[p])]);
            }
            return j;
        }
    }
#endif
    if(len==3&&c=='1'&&!isname(src[j])){
        int v=toint(src+i,3);
        if(v==110||v==119||v==120||v==122){
            int k=i;
            while(k&&in(src[k-1],u" 、,和及或是为:0123456789"))--k;
            if(ends(src,k,u"电话|拨打|拨通|报警|急救|火警|求助")){
                for(int p=i;p<j;++p)put(src[p]=='1'?u'幺':zhnums[numb(src[p])]);
                return j;
            }
        }
    }
    if(len<=3&&src[j]==':'&&dig(src[j+1])&&ends(src,i,u"比分|比分为|比分是|战成|战至")){
        chinesenum(src+i,len,false);put(u'比');return j+1;
    }
    return i;
}

#ifdef LT_CN7
#include "py_keys.inc"
// U+E000.. is NOT an escape mechanism. Keep the syntax visible through
// normalization and consume it only when grouping contiguous Han runs in C.
static int supplied_py(Normalizer &q,int i,int n){
    const C *s=q.src;
    if(i+5>n||!isword(s+i+2,2,"py")||s[i+4]!='=')return i;
    int j=i+5;
    uint32_t code=0;
    while(j<n&&j<i+11&&(latin(s[j])||s[j]==u'ü'||s[j]==u'Ü')){
        const char x=latin(s[j])?lower(s[j]):'v';
        code=code*27+uint32_t(x-'a'+1);++j;
    }
    if(j==i+5||j+2>=n||s[j]<'1'||s[j]>'5'||s[j+1]!=']'||!cn(s[j+2]))return -2;
    const int count=int(sizeof(ltm_py_key)/sizeof(*ltm_py_key));
    int lo=0,hi=count;
    while(lo<hi){
        const int mid=(lo+hi)/2;
        if(ltm_py_key[mid]<code)lo=mid+1;else hi=mid;
    }
    if(lo>=count||ltm_py_key[lo]!=code)return -2;
    unsigned v=ltm_py_base[lo]|((s[j]-'0')<<12);
    // Only internal normalized input accepts this shape. A raw [*#...] is rejected.
    // A tag immediately after the reading marker still belongs to
    // this character. Keep it before the internal pinned syllable.
    if(q.controls)s64_move(q.controls,(unsigned)(j+2),(unsigned)q.nout);
    q.literal("[*#");
    for(int shift=12;shift>=0;shift-=4)q.put("0123456789abcdef"[(v>>shift)&15u]);
    q.put(']');
    return j+2;
}
static int priority_tag(const C* s,int i,int n){
    if(i+5>n||s[i]!='['||s[i+1]!='*'||s[i+4]!=']')return 0;
    return isword(s+i+2,2,"zh")?1:isword(s+i+2,2,"us")?2:0;
}
#endif
// One explicit, bounded numeric token. No mode persists beyond its number.
#ifdef LT_CN7
static int number_tag(const C* s,int i,int n,int &a){
    if(i+5>=n || s[i]!='[' || s[i+1]!='*')return 0;
    int k=i+2;
    while(k<n&&k<i+6&&latin(s[k]))++k;
    if(k>=n||s[k]!=']')return 0;
    int mode=isword(s+i+2,k-i-2,"cn")?1:isword(s+i+2,k-i-2,"en")?2:
             isword(s+i+2,k-i-2,"num")?3:0;
    if(!mode)return 0;
    a=skipspace(s,k+1,n);
    const int b=a+int(a<n&&in(s[a],u"+-"));
    return b<n&&dig(s[b])?mode:0;
}
static int tagged_number(Normalizer& q,int a,int n,int mode){
    const C* s=q.src;
    if(q.controls)s64_move(q.controls,(unsigned)a,(unsigned)q.nout);
    const bool sign=in(s[a],u"+-");
    const int first=a+int(sign);
    const int end=readnum(s,first,n);
    int k=end;
    if(k+1<n&&s[k]=='.'&&dig(s[k+1]))k=readnum(s,k+1,n);
    int b=first;
    if(mode!=3)while(b+1<end&&s[b]=='0')++b;
    q.put(' ');
    if(sign){
        if(mode==2)q.literal(s[a]=='-'?"minus ":"plus ");
        else q.put(s[a]=='-'?u'负':u'正');
    }
    if(mode==1)q.decimal(s+b,k-b,false);
    else if(mode==2){
        if(end-b<=12){
            static const char *group[]={"","thousand ","million ","billion "};
            if(end-b==1&&s[b]=='0')q.englishnum(0);
            while(b<end){
                const int power=(end-b-1)/3;
                const int size=end-b-3*power;
                int num=toint(s+b,size);
                if(num){
                    q.englishnum(num);q.literal(group[power]);
                }
                b+=size;
            }
            if(k>end){
                q.literal("point ");
                for(int j=end+1;j<k;j++)q.englishnum(numb(s[j]));
            }
        }else q.decimal(s+b,k-b,true);
    }else{
        for(int p=first;p<k;p++){
            if(p!=first)q.put(' ');
            q.put(s[p]=='.'?u'点':zhnums[numb(s[p])]);
        }
    }
    q.put(' ');
    int u=skipspace(s,k,n),e=u;
    while(e<n&&latin(s[e]))++e;
    if(e>u&&(e>=n||!isname(s[e]))){
        if(mode==2){
            if(const char *unit=unitname(s+u,e-u,end-first==1&&s[first]=='1'&&end==k)){
                q.literal(unit);q.put(' ');return e;
            }
        }else if(const C *unit=zh_unit(s+u,e-u)){
            if(e==u+2&&s[u]=='M'&&s[u+1]=='W')unit=u"兆瓦";
            if(e==u+2&&s[u]=='M'&&s[u+1]=='V')unit=u"兆伏";
            q.literal(unit);q.put(' ');return e;
        }
    }
    return k;
}
#endif
int Normalizer::normal(int n){
    nout=0;
    bool haszh=false,hasen=false;
    for(int i=0;i<n;i++){
#ifdef LT_CN7
        if(src[i]=='['){int b=0;if(priority_tag(src,i,n)){i+=4;continue;}if(number_tag(src,i,n,b)){i=b-1;continue;}}
#endif
        haszh|=cn(src[i]);
        if(src[i]==u'°'){
            int j=skipspace(src,i+1,n);
            if(j<n&&in(src[j],u"cCfF")){i=j;continue;}
        }
        hasen|=latin(src[i]);
    }
#ifdef LT_CN7
    // Match Lite on complete English sentences without a language tag.
    // A model name, a standalone unit or a number alone stays ambiguous.
    int words=0;
    bool prose=false;
    if(hasen&&!haszh){
        for(int i=0;i<n;){
            if(src[i]=='['&&src[i+1]=='*'){words=0;break;}
            if(!latin(src[i])){++i;continue;}
            const int a=i;
            bool small=false;
            while(i<n&&latin(src[i])){small|=!caps(src[i]);++i;}
            const int size=i-a;
            if(!small||size<2||(a&&isname(src[a-1]))||isname(src[i])||zh_unit(src+a,size))continue;
            ++words;
            static const char *const terms[]={"the","they","this","that","at","on","in","an","is","to","of","your",
                "was","were","are","will","from","by","for","can","you","we","please","it","and","with"};
            for(auto w:terms)if(isword(src+a,size,w))prose=true;
        }
    }
    bool pure=prose&&words>=2,preferZh=!pure;
#else
    bool preferZh=false,pure=hasen&&!haszh;
#endif
#ifdef LT_CN7
    bool explicitUS=false;
#endif
    bool enrun=pure;
    for(int i=0;i<n&&!err;){
        if(controls)s64_move(controls,(unsigned)i,(unsigned)nout);
        C c=src[i],prev=i?src[i-1]:0;
        if(white(c)){
            int j=skipspace(src,i,n);
            if(nout&&j<n&&!((cn(prev)&&(dig(src[j])||(in(src[j],u"+-")&&dig(src[j+1]))))||
                            ((dig(prev)||prev=='%')&&cn(src[j])&&!enrun)))put(' ');
            i=j;continue;
        }
        if(c==u'°'||c==u'℃'||c==u'℉'){
            int j=skipspace(src,i+1,n);C q=c==u'°'?src[j]:c;
            bool cel=in(q,u"cC℃"),fahr=in(q,u"fF℉");
            if(pure)literal(cel?" degrees Celsius ":fahr?" degrees Fahrenheit ":" degrees ");
            else{literal(cel?u"摄氏度":fahr?u"华氏度":u"度");enrun=false;}
            i=c==u'°'&&(cel||fahr)?j+1:i+1;continue;
        }
#ifdef LT_CN7
        if(c=='['&&src[i+1]=='*'){
            const int mode=priority_tag(src,i,n);
            if(mode){
                preferZh=mode==1;explicitUS=mode==2;pure=enrun=explicitUS;
                i+=5;
                if(nout&&latin(norm[nout-1]))put(' ');
                continue;
            }
            int y=supplied_py(*this,i,n);
            if(y<0)return y;
            if(y!=i){i=y;continue;}
            int b=0,kind=number_tag(src,i,n,b);
            if(kind){i=tagged_number(*this,b,n,kind);continue;}
            return -2;
        }
#endif
        int next=special(i,n,pure);
        if(next>i){
            i=next;
            enrun=nout&&latin(norm[nout-1]);
            continue;
        }
        if(latin(c)){
            enrun=true;
#ifdef LT_CN7
            // An order/parcel reference is not a product model or a phone.
            if((preferZh||explicitUS)&&!isname(prev)&&!in(prev,u"/\\._@")){
                int k=i;
                while(k<n&&latin(src[k]))++k;
                int a=k;
                bool upper=true;
                for(int p=i;p<k;p++)upper&=caps(src[p]);
                if(upper&&k-i<=4){
                    a=skipspace(src,a,n);
                    if(a<n&&src[a]=='-')a=skipspace(src,a+1,n);
                }
                const int end=readnum(src,a,n);
                if(k-i<=6&&end-a>=5&&!(src[end]=='.'&&dig(src[end+1]))&&
                    !in(src[end],u"/\\_@")&&(a==k||(k-i>1&&upper))){
                    if(product_prefix(src+i,k-i)){
                        while(i<k)put(src[i++]);
                        put(' ');
                    }else for(;i<k;++i){put(C(lower(src[i])-'a'+'A'));put(' ');}
                    for(int p=a;p<end;p++){
                        if(explicitUS)englishnum(numb(src[p]));
                        else{put(zhnums[numb(src[p])]);put(' ');}
                    }
                    enrun=explicitUS;i=end;continue;
                }
            }
#endif
            // Spell an uppercase identifier prefix before a long serial number.
            if(!pure&&caps(c)&&!latin(prev)){
                int k=i+1;
                while(k<n&&caps(src[k]))++k;
                if(k>i+1&&readnum(src,k,n)-k>=5&&latin(src[readnum(src,k,n)])&&!product_prefix(src+i,k-i)){
                    while(i<k){put(src[i++]);put(' ');}
                    continue;
                }
            }
            if(i>=7&&!latin(prev)&&i+4<=n&&isword(src+i,4,"read")&&!latin(src[i+4])&&
               white(prev)&&isword(src+i-7,6,"please")&&(i==7||!latin(src[i-8]))){
                literal("reed");i+=4;continue;
            }
            // Fold dotted initialisms only at token boundaries. Keep the dot
            // in domain names and leave ordinary words such as "a.museum" alone.
            if(!isname(prev)&&src[i+1]=='.'&&i+2<n&&latin(src[i+2])){
                char key[7];
                int j=i,len=0;
                bool upper=true;
                do{
                    upper&=caps(src[j]);
                    key[len++]=lower(src[j++]);
                    if(len==7||src[j]!='.'||!latin(src[j+1])||latin(src[j+2]))break;
                    ++j;
                }while(j<n);
                if(len>=2&&!latin(src[j])&&(upper||ltmini_has_initialism(key,len))){
                    for(int k=0;k<len;k++)put(src[i+2*k]);
                    if(src[j]=='.'&&j+1<n&&!isname(src[j+1]))++j;
                    i=j;continue;
                }
            }
            if(!latin(prev)&&i+5<=n&&isword(src+i,2,"wi")&&in(src[i+2],u"- \u2010")&&isword(src+i+3,2,"fi")&&!latin(src[i+5])){
                literal("wifi");i+=5;continue;
            }
            if(!latin(prev)&&i+6<=n&&lower(c)=='e'&&in(src[i+1],u"- ")&&isword(src+i+2,4,"mail")&&!latin(src[i+6])){
                literal("email");i+=6;continue;
            }
            if(!latin(prev)&&lower(c)=='c'&&src[i+1]=='#'){literal("C sharp ");i+=2;continue;}
            if(i+7<=n&&(isword(src+i,3,"rtx")||isword(src+i,3,"gtx"))){
                int j=i+3+(in(src[i+3],u"- ")?1:0);
                if(readnum(src,j,n)==j+4&&src[j]!='0'&&src[j+2]!='0'){
                    for(int k=0;k<3;k++)put(src[i+k]);
                    decimal(src+j,2,true);decimal(src+j+2,2,true);i=j+4;continue;
                }
            }
            put(c);++i;continue;
        }
        bool sign=in(c,u"+-")&&dig(src[i+1])&&!isname(prev);
        if(dig(c)||sign){
            int mobile=(c=='1'||c=='8'||c=='+')?mobile_end(src,i,n,pure):0;
            if(mobile){
                if(sign||c=='8'){
                    if(sign)put(u'加');
                    literal(u"八六");put(mini?C(31):u'、');i+=sign?3:2;
                }
                // A Mini phone join keeps the boundary for prediction, not playback.
                int count=0;
                C last=0;
                for(;i<mobile;++i)if(dig(src[i])){
                    if(count==3||count==7||(mini&&src[i]==last))put(mini?C(31):u'、');
                    // Delimit digits without adding an audible gap. In a phone
                    // number, five and nine retain their individual tones.
                    if(mini && count && count!=3 && count!=7 && src[i]!=last)put(' ');
                    put(src[i]=='1'?u'幺':zhnums[numb(src[i])]);
                    last=src[i];
                    ++count;
                }
                enrun=false;
                continue;
            }
            int a=i+int(sign),j=readnum(src,a,n),l=j-a;
            if(!pure&&!latin(prev)&&l==4&&in(src[j],u"-/.")){
                int m=readnum(src,j+1,n);
                if(m>j+1&&m<=j+3&&in(src[m],u"-/.")){
                    int d=readnum(src,m+1,n);
                    if(d>m+1&&d<=m+3 && src[m]==src[j] &&
                       toint(src+j+1,m-j-1)>=1 && toint(src+j+1,m-j-1)<=12 &&
                       toint(src+m+1,d-m-1)>=1 && toint(src+m+1,d-m-1)<=31){
                        chinesenum(src+a,l,true);put(u'年');
                        int s=j+1+(src[j+1]=='0'&&m>j+2);chinesenum(src+s,m-s,false);put(u'月');
                        s=m+1+(src[m+1]=='0'&&d>m+2);chinesenum(src+s,d-s,false);put(u'日');
                        enrun=false;i=d;continue;
                    }
                }
            }
            if(l<=2&&toint(src+a,l)<24&&src[j]==':'&&readnum(src,j+1,n)==j+3&&src[j+1]<'6'){
                int end=j+3,h=toint(src+a,l),mi=toint(src+j+1,2);
                if(pure){
                    put(' ');englishnum(h);
                    if(!mi)literal("o'clock ");
                    else{if(mi<10)literal("oh ");englishnum(mi);}
                }else{
                    int s=a+(l==2&&src[a]=='0');chinesenum(src+s,j-s,false);put(u'点');
                    bool sec=src[end]==':'&&readnum(src,end+1,n)==end+3&&src[end+1]<'6';
                    if(!sec&&!mi)put(u'整');
                    else for(int k=0;k<=int(sec);k++){
                        int t=j+1+k*3;
                        if(src[t]=='0'&&src[t+1]=='0')put(u'零');else chinesenum(src+t,2,false);
                        put(k?u'秒':u'分');
                    }
                    if(sec)end+=3;
                    enrun=false;
                }
                i=end;continue;
            }
            if(!pure&&!latin(prev)&&src[j]=='/'&&dig(src[j+1])){
                if(sign)put(c=='-'?u'负':u'正');
                int e=readnum(src,j+1,n);chinesenum(src+j+1,e-j-1,false);literal(u"分之");chinesenum(src+a,l,false);
                enrun=false;i=e;continue;
            }
            int size=0;for(int k=a;k<j;k++)zhbuf[size++]=src[k];
            while(src[j]==','&&readnum(src,j+1,n)==j+4){
                for(int k=1;k<=3;k++)zhbuf[size++]=src[j+k];
                j+=4;
            }
            if(src[j]=='.'&&dig(src[j+1])){
                int e=readnum(src,j+1,n);while(j<e)zhbuf[size++]=src[j++];
            }
            int m=skipspace(src,j,n),e=m;while(e<n&&latin(src[e]))++e;
            const bool zh_number=!pure && ((preferZh&&!latin(prev)) || chinese_context(norm,nout) ||
                (!enrun && !latin(prev)) || (haszh && !latin(prev) && m!=e &&
                 (prev==' '||prev==','||prev==u'、') && zh_unit(src+m,e-m)));
            const bool have_unit=m!=e&&!dig(src[e])&&(!latin(prev)||zh_number);
            const C* chinese=have_unit&&zh_number?zh_unit(src+m,e-m):nullptr;
            if(chinese&&e==m+2&&src[m]=='M'&&src[m+1]=='W')chinese=u"兆瓦";
            if(chinese&&e==m+2&&src[m]=='M'&&src[m+1]=='V')chinese=u"兆伏";
            const char* unit=have_unit&&!zh_number?unitname(src+m,e-m,size==1&&c=='1'):nullptr;
            const bool percent=src[m]=='%';
            bool product=(latin(prev)&&!zh_number)||(size==1&&in(c,u"23458")&&e==m+1&&in(src[m],u"dkDKgG"));
            bool field=in(src[m],u"年月日点分秒度米个次台元千万百℃°℉");
            bool speakEn=pure||unit||product||(!zh_number&&enrun&&!field&&!percent);
            bool dollar=a>0&&src[a-1]=='$';
            if(a>0&&src[a-1]==u'¥')speakEn=false;
            if(dollar)speakEn=pure;

            if(sign){
                if(speakEn)literal(c=='+'?" plus ":" minus ");
                else put(c=='+'?u'正':u'负');
            }
            if(!speakEn&&percent)literal(u"百分之");
            if(!speakEn&&size==l&&!percent&&!chinese&&!dollar&&(((l==3||l==4)&&src[m]==u'年')||hasfield(src,i)||
                            (l>=7&&!in(src[m],u"万亿年月日个次米元人辆台张秒条行项份名位件套块颗粒组页只本杯点段笔瓶架站盘卷根家种场对升克吨斤公里赫瓦度兆"))))chinesenum(zhbuf,l,true);
            else if(!speakEn&&size==1&&c=='2'&&!sign&&src[m]==u'小'&&src[m+1]==u'时')put(u'两');
            else decimal(zhbuf,size,speakEn);
            if(percent&&speakEn)literal(" percent ");
            if(chinese)literal(chinese);
            if(a>0&&src[a-1]==u'¥'&&src[m]!=u'元')put(u'元');
            if(dollar){
                if(speakEn)literal(size==1&&src[a]=='1'?" dollar ":" dollars ");
                else literal(u"美元");
            }
            if(unit){literal(unit);put(' ');}
            enrun=speakEn;i=(unit||chinese)?e:percent?m+1:j;
            continue;
        }
        if(cn(c))enrun=false;
        if((c==u'¥'||c=='$')&&dig(src[i+1])){++i;continue;}
        if(c==u'~'||c==u'至'){
            if(dig(prev)&&(dig(src[i+1])||in(src[i+1],u"+-"))&&!pure)c=u'到';
        }
        if(enrun&&c=='&')literal(" and ");
        else if(enrun&&c=='+')literal(" plus ");
        else put(c);
        if(!pure&&in(c,u"。?!;:"))enrun=false;
        ++i;
    }
    while(nout&&white(norm[nout-1]))--nout;
    if(controls){
        s64_move(controls,(unsigned)n,(unsigned)nout);
        controls->next=0;
    }
    norm[nout]=norm[nout+1]=0;
    return err?err:nout;
}
} // namespace ltv_text
} // anonymous namespace

