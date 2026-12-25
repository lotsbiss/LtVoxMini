/* Match the emitted Mandarin ID pattern 1xx-xxxx-xxxx. Each repeated
   digit has an explicit boundary. English, cardinal numbers and non-digits
   are excluded, including yi1 (the phone prefix must begin with yao1). */
static unsigned dial_end(const S64Tts *t,unsigned k) {
    static const uint8_t initial[10]={11,0,0,24,24,0,11,16,4,15};
    static const uint8_t vowel[10]={126,100,83,60,208,137,108,85,25,107};
    if(k+13>t->count || t->ids[k]!=100)return 0;
    unsigned last=10;
    for(unsigned i=0;i<11;i++){
        if(k>=t->count)return 0;
        int pause=(t->ids[k]&511u)==3;
        if(pause&&++k>=t->count)return 0;
        unsigned d=0;
        while(d<10){
            if(initial[d]){
                if(t->ids[k]==initial[d]&&k+1<t->count&&t->ids[k+1]==vowel[d])break;
            }else if(t->ids[k]==vowel[d])break;
            d++;
        }
        if(d>=10||(i==1&&d<3)||pause!=(i==3||i==7||last==d))return 0;
        k+=1+(initial[d]!=0);last=d;
    }
    return k;
}
static int dial_role(const S64Tts *t,unsigned j,unsigned end) {
    if(j>=end)return 0;
    if(t->ids[j]!=83)return 1;
    unsigned l=j>=2&&(t->ids[j-1]&511u)==3&&t->ids[j-2]==83;
    unsigned r=j+2<end&&(t->ids[j+1]&511u)==3&&t->ids[j+2]==83;
    return (l||r)?3:2;
}

