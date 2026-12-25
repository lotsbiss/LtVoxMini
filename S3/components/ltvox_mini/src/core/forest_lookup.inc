/* CMU/Chinese token layout belongs to the deployed S66F model.
   Caller selects voice 03. An ordinary pause, English phone, onset,
   control token or malformed entry never receives a correction. */
#ifndef LR_NODES
#define LR_NODES lr_nodes
#endif
#ifndef LR_NODE_COUNT
#define LR_NODE_COUNT (sizeof(LR_NODES)/sizeof((LR_NODES)[0]))
#endif
static inline uint8_t lr_final(const S64Tts *t,int i,unsigned tone){
    if(tone<1 || tone>5)return 255;
    return (uint8_t)(((t->ids[i]&511u)-25u)/5u);
}
static inline unsigned forest_lookup(const S64Tts *t,int idx,unsigned d){
    unsigned tone=tone_label(t,idx);
    if(tone<1 || tone>5)return 0;
    int l=idx-1,r=idx+1;
    unsigned left=tone_label(t,l),right=tone_label(t,r);
    unsigned onset=left==0;
    if(onset)left=tone_label(t,--l);
    if(!right)right=tone_label(t,++r);
    const uint8_t feature[8]={
        lr_final(t,idx,tone),(uint8_t)tone,(uint8_t)left,(uint8_t)right,
        (uint8_t)onset,(uint8_t)(d>255u?255u:d),lr_final(t,l,left),lr_final(t,r,right)
    };
    unsigned i=0;
    for(unsigned visits=0;visits<128;visits++){
        if(i>=LR_NODE_COUNT)return 0;
        const uint8_t *row=(LR_NODES)[i];
        unsigned key=row[0];
        if(key>=8)return 0;
        unsigned x=feature[key];
        unsigned yes=key==5?x<=row[1]:x==row[1];
        i=row[yes?2:3];
        if(i&128u)return i&127u;
    }
    return 0;
}

