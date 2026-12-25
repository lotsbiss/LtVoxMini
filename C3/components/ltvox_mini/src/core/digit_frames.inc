/* CN5.1, learned duration policy for repeated yao1 and er4 in a
   validated 3-4-4 telephone group. A boundary is a real predicted token.
   Do not affect cardinal numbers, singleton digits or English.
   Version 2 stores 2 rows of 4 percent scales and zeros in the existing
   48-word extension. Version 1 is the prior er4 projection. */
static int digit_frames(const S64Tts *t,const LtSpeaker *v,int d,
                        unsigned j,unsigned start,unsigned end) {
    if(j<start || j>=end)return d;
    unsigned c=t->ids[j],role;
    if(c==3u){
        if(j==start||j+1>=end||t->ids[j-1]!=t->ids[j+1])return d;
        c=t->ids[j-1];role=1;
    } else {
        if(c!=100u&&c!=83u)return d;
        int before=j>=start+2 && (t->ids[j-1]&511u)==3 && t->ids[j-2]==c;
        int after=j+2<end && (t->ids[j+1]&511u)==3 && t->ids[j+2]==c;
        if(!before&&!after)return d;
        int last=j+1>=t->count || t->ids[j+1]==2 ||
            ((t->ids[j+1]&511u)==3 && (j+2>=t->count || t->ids[j+2]==2));
        role=before?(last?3u:2u):0u;
    }
    if(c!=100u&&c!=83u)return d;
    int percent=v->repeat_color[(c==100u?0u:4u)+role];
    if(percent<65||percent>165)return d;
    int adjusted=(d*percent+50)/100;
    return adjusted<1?1:adjusted;
}

