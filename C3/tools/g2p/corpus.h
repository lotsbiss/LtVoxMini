#include "ltg2p.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
using namespace std;

static const char* phone_names[]={
    "AA","AE","AH","AO","AW","AY","B","CH","D","DH","EH","ER","EY","F","G","HH",
    "IH","IY","JH","K","L","M","N","NG","OW","OY","P","R","S","SH","T","TH","UH",
    "UW","V","W","Y","Z","ZH"
};
static int letter(char c){return c==39?27:c-'a'+1;}
static inline char unletter(int i){return i==27?char(39):char('a'-1+i);}
static int parse_phone(string s){
    int stress=0;
    if(s.back()>='0' && s.back()<='2'){stress=s.back()-'0';s.pop_back();}
    for(int i=0;i<39;i++) if(phone_names[i]==s) return i+stress*64;
    throw runtime_error(s);
}
static inline string display(int p){
    string s=phone_names[p&63];
    if(s.size()==2 && string("AEIOU").find(s[0])!=string::npos) s+=char('0'+(p>>6));
    return s;
}
static constexpr int K=40*40, L=32;
struct Sample {
    string word;
    vector<int> p;
    uint8_t g[L+2]{};
    vector<int> units;
};
static inline vector<Sample> read_train(const char *path){
    vector<Sample> data;
    ifstream file(path); string last,line;
    if(!file) throw runtime_error(path);
    while(getline(file,line)){
        istringstream in(line); Sample s;
        if(!(in>>s.word) || s.word==last) continue;
        last=s.word;
        if(s.word.size()>L)throw runtime_error(s.word);
        for(int i=0;i<(int)s.word.size();i++) {
            int c=letter(s.word[i]); assert(c>=1 && c<=27 && i<L); s.g[i+1]=uint8_t(c);
        }
        string p;
        while(in>>p) s.p.push_back(parse_phone(p));
        if(s.p.empty() || s.p.size()>2*s.word.size() || s.p.size()>L) continue;
        data.push_back(move(s));
    }
    return data;
}
