/* English side of the two script routers. This file owns no storage in
   the stream. Every lookup consumes a half-open slice, never a sentinel
   from the following Chinese run. See tools/g2p/README.md. */
#include "ltg2p.h"
#include "technical_en.inc"
#include "common_en.inc"

static int en_alpha(int c){
    return c >= 'a' && c <= 'z';
}

/* Read a bucket of length-prefixed records from flash. Letter names and
   product terms omit one prefix character, ordinary words omit two. */
static const uint8_t *en_find(const char *key, int len, int common){
    if(len <= common || !en_alpha(key[0]))return NULL;
    unsigned bucket = (unsigned)(key[0] - 'a');
    if(common){
        if(!en_alpha(key[1]) && key[1] != '\'')return NULL;
        bucket = 27 * bucket + (key[1] == '\'' ? 26u : (unsigned)(key[1] - 'a'));
    }
    unsigned tail = (unsigned)(len - 1 - common);
    if(tail > 15)return NULL;
    const uint8_t *table = common ? en_lex : en_term;
    const uint8_t *row = table + (common ? en_lex_at[bucket] : en_term_at[bucket]);
    const uint8_t *stop = table + (common ? en_lex_at[bucket + 1] : en_term_at[bucket + 1]);
    while(row < stop){
        unsigned suffix = row[0] & 15u;
        if(suffix == tail && !memcmp(row + 1, key + 1 + common, suffix))return row;
        row += 1 + suffix + (row[0] >> 4);
    }
    return NULL;
}

/* The shared UTF-16 normalizer passes lowercase keys without a terminator. */
int ltmini_has_term(const char *key, int len){
    return en_find(key, len, 0) != NULL;
}

static int en_code_policy(const char *key, int len, int capitals){
    if(len < 2 || !en_alpha(key[0]))return 0;
    unsigned first = (unsigned)(key[0] - 'a');
    for(unsigned k = en_code_at[first]; k < en_code_at[first + 1]; ){
        unsigned header = en_code[k];
        int size = (int)(header & 127u);
        if(size == len && (capitals || header < 128) &&
           !memcmp(en_code + k + 1, key + 1, (size_t)len - 1))return 1;
        k += (unsigned)size;
    }
    return 0;
}

int ltmini_has_initialism(const char *key, int len){
    return en_code_policy(key, len, 0);
}

static int initialism(const char *key, int len, int capitals){
    if(en_code_policy(key, len, capitals))return 1;
    /* Hardware identifiers can be unfamiliar all-capital clusters. Avoid
       spelling a known name or a pronounceable English word automatically. */
    if(!capitals || len < 2 || len > 8 || ltmini_has_term(key, len))return 0;
    for(int i = 0; i < len; ++i){
        if(!en_alpha(key[i]) || strchr("aeiou", key[i]))return 0;
        if(len > 3 && key[i] == 'y')return 0;
    }
    return 1;
}

static int en_play_entry(S64Tts *t, const uint8_t *row){
    unsigned count = row[0] >> 4;
    const uint8_t *data = row + 1 + (row[0] & 15u);
    for(unsigned j = 0; j < count; ++j)TRY(add(t, 500u + data[j]));
    return S64_OK;
}

static int en_is_vowel(uint8_t p){
    return en_symbol[LTG2P_BASE(p)] >= 24;
}

/* Centers are vowel indices. An interior consonant belongs to the nearest
   center, ties going right. Two cursors keep this pass linear. */
static int en_predict(S64Tts *t, const char *key, int len){
    uint8_t *phones = t->work.front.phones;
    int count = ltg2p_predict(key, len, phones, (int)sizeof(t->work.front.phones));
    if(count <= 0)return count == -2 ? S64_ELIMIT : S64_EPHONE;
    int previous = -1, next = 0;
    for(int i = 0; i < count; ++i){
        uint8_t code = phones[i];
        unsigned symbol = en_symbol[LTG2P_BASE(code)];
        unsigned slot;
        if(en_is_vowel(code)){
            previous = i;
            unsigned stress = LTG2P_STRESS(code);
            if(!stress && symbol == en_symbol[LTG2P_AH])symbol = 39;
            if(!stress && symbol == en_symbol[LTG2P_ER])symbol = 40;
            slot = stress ? stress : 3;
        }else{
            if(next <= i){
                next = i + 1;
                while(next < count && !en_is_vowel(phones[next]))++next;
            }
            slot = previous < 0 || (next < count && next - i <= i - previous) ? 4 : 5;
        }
        TRY(add(t, 504 + 6 * symbol + slot));
    }
    return S64_OK;
}

/* Plural and possessive suffixes attach to the last sound of the head.
   The head may itself be a sequence of spoken letter names. */
static int en_suffix(S64Tts *t, const uint8_t *entry){
    unsigned length = (entry[0] >> 4) + (entry[0] & 15u);
    unsigned symbol = (entry[length] - 4u) / 6u;
    unsigned tail = LTG2P_Z;
    if(symbol == en_symbol[LTG2P_CH] || symbol == en_symbol[LTG2P_JH] ||
       symbol == en_symbol[LTG2P_S] || symbol == en_symbol[LTG2P_Z] ||
       symbol == en_symbol[LTG2P_SH] || symbol == en_symbol[LTG2P_ZH]){
        TRY(add(t, 504 + 6 * en_symbol[LTG2P_IH] + 3));
    }else if(symbol == en_symbol[LTG2P_K] || symbol == en_symbol[LTG2P_P] ||
             symbol == en_symbol[LTG2P_T] || symbol == en_symbol[LTG2P_F] ||
             symbol == en_symbol[LTG2P_TH])tail = LTG2P_S;
    return add(t, 504 + 6 * en_symbol[tail] + 5);
}

static int en_token(S64Tts *t, const char *key, int length, int upper){
    int n = length;
    const uint8_t *term = en_find(key, n, 0);
    int spell = !term && en_code_policy(key, n, upper);
    if(!term && !spell){
        const uint8_t *full = en_find(key, length, 1);
        if(full)return en_play_entry(t, full);
    }
    if(!term && !spell && n > 2 && key[n-1] == 's'){
        int stem = n - (key[n-2] == '\'' ? 2 : 1);
        term = en_find(key, stem, 0);
        spell = !term && en_code_policy(key, stem, upper);
        if(term || spell)n = stem;
    }
    if(term){
        TRY(en_play_entry(t, term));
    }else if(spell || initialism(key, n, upper)){
        for(int i = 0; i < n; ++i){
            term = en_find(key + i, 1, 0);
            if(!term)return S64_EPHONE;
            TRY(en_play_entry(t, term));
        }
    }else{
        return en_predict(t, key, length);
    }
    return length == n ? S64_OK : en_suffix(t, term);
}

static int en_literal(S64Tts *t, const char *s){
    return en_token(t, s, (int)strlen(s), 0);
}

/* The phone-number router also uses these first ten digit names. */
static const char *const ones[] = {
    "zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine",
    "ten", "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen",
    "seventeen", "eighteen", "nineteen"
};
#define WORD(name) en_literal(t, (name))

static int en_group(S64Tts *t, unsigned value){
    static const char *const decades[] = {
        "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"
    };
    if(value >= 100){
        TRY(WORD(ones[value / 100]));
        TRY(WORD("hundred"));
        value %= 100;
    }
    if(value >= 20){
        TRY(WORD(decades[value / 10 - 2]));
        value %= 10;
    }
    return value ? WORD(ones[value]) : S64_OK;
}

/* Unlike the normalizer's quantity tags, free English text can contain
   dates. Interpret common four-digit years as century + two-digit year.
   The first decade after a millennium uses the millennium name. */
static int en_integer(S64Tts *t, const char *begin, const char *end, unsigned digits,
                      int date){
    static const char *const powers[] = { NULL, "thousand", "million", "billion", "trillion" };
    if(date && digits == 4 && end - begin == 4){
        unsigned century = 10u * (begin[0] - '0') + (begin[1] - '0');
        unsigned year = 10u * (begin[2] - '0') + (begin[3] - '0');
        if(century >= 11 && century <= 20 && (century % 10 || year >= 10)){
            TRY(en_group(t, century));
            if(!year)return WORD("hundred");
            if(year < 10)TRY(WORD("oh"));
            return en_group(t, year);
        }
    }
    if(digits > 3 * (sizeof(powers) / sizeof(powers[0]))){
        for(const char *p = begin; p < end; ++p)if(digit(*p))TRY(WORD(ones[*p-'0']));
        return S64_OK;
    }
    unsigned block = 0, spoken = 0;
    for(const char *p = begin; p < end; ++p){
        if(!digit(*p))continue;
        block = block * 10 + (*p - '0');
        --digits;
        if(digits % 3 || !block)continue;
        TRY(en_group(t, block));
        if(digits)TRY(WORD(powers[digits / 3]));
        spoken = 1;
        block = 0;
    }
    return spoken ? S64_OK : WORD(ones[0]);
}

static const char *en_gap(const char *p, const char *end){
    while(p < end && (*p == ' ' || *p == '\t'))++p;
    return p;
}

static const char *en_unit(const char *start, const char *end, int single,
                           const char **spoken){
    /* Whole-token comparison keeps "Microsoft" or "Mbps" out of "ms". */
    static const struct { char key[4]; const char *many, *one; } measures[] = {
        {"gb", "gigabytes", "gigabyte"}, {"ghz", "gigahertz", NULL},
        {"hz", "hertz", NULL}, {"kb", "kilobytes", "kilobyte"},
        {"khz", "kilohertz", NULL}, {"mb", "megabytes", "megabyte"},
        {"mhz", "megahertz", NULL}, {"ms", "milliseconds", "millisecond"},
        {"tb", "terabytes", "terabyte"}, {"thz", "terahertz", NULL}
    };
    char code[4];
    const char *p = start;
    while(p < end && letter(*p)){
        if(p - start == 3)return NULL;
        code[p-start] = (char)lower(*p);
        ++p;
    }
    if(p - start < 2)return NULL;
    code[p-start] = 0;
    for(unsigned i = 0; i < sizeof(measures)/sizeof(measures[0]); ++i){
        if(strcmp(measures[i].key, code))continue;
        *spoken = single && measures[i].one ? measures[i].one : measures[i].many;
        return p;
    }
    return NULL;
}

static int en_quantity(S64Tts *t, const char **cursor, const char *end){
    const char *p = *cursor;
    int money = *p == '$';
    if(money)++p;
    const char *start = p;
    while(p < end && digit(*p))++p;
    unsigned digits = (unsigned)(p - start);
    if(digits <= 3){
        while(end - p >= 4 && *p == ',' && digit(p[1]) && digit(p[2]) && digit(p[3]) &&
              (end - p == 4 || !digit(p[4]))){
            p += 4;
            digits += 3;
        }
    }
    int fraction = end - p >= 2 && *p == '.' && digit(p[1]);
    int single = digits == 1 && *start == '1' && !fraction;
    TRY(en_integer(t, start, p, digits, !money && !fraction));
    if(fraction){
        TRY(WORD("point"));
        ++p;
        while(p < end && digit(*p)){
            TRY(WORD(ones[*p - '0']));
            ++p;
        }
    }
    const char *after = en_gap(p, end);
    if(money){
        TRY(WORD(single ? "dollar" : "dollars"));
    }else if(after < end && *after == '%'){
        TRY(WORD("percent"));
        p = after + 1;
    }else{
        const char *unit = NULL;
        const char *tail = en_unit(after, end, single, &unit);
        if(tail){
            TRY(WORD(unit));
            p = tail;
        }
    }
    *cursor = p;
    return S64_OK;
}

/* Accept a spelling variant only at the registered component boundary.
   In particular no prefix is removed from an ordinary English word. */
static int utf(const char *, uint32_t *);
static int en_compound(char *key, int n, const char **rest, const char *end){
    const char *p = *rest;
    if(p == end || (*p != '-' && (unsigned char)*p < 128))return n;
    uint32_t cp;
    int step = utf(p, &cp);
    if(step <= 0 || (cp != '-' && cp != 0x2010 && cp != 0x2011 && cp != 0xff0d))return n;
    p += step;
    for(unsigned i = 0; i < sizeof(en_dashed)/sizeof(en_dashed[0]); ++i){
        const char *name = en_dashed[i];
        const char *join = strchr(name, '-');
        if(join - name != n || memcmp(key, name, (size_t)n))continue;
        const char *suffix = join + 1;
        const char *q = p;
        while(q < end && *suffix && lower(*q) == *suffix){++q; ++suffix;}
        if(*suffix)continue;
        if(q < end && *q == '\'' && end - q >= 2 && lower(q[1]) == 's')q += 2;
        else if(q < end && lower(*q) == 's')++q;
        if(q < end && (letter(*q) || *q == '\''))continue;
        if(q - p > 96 - n)continue;
        while(p < q)key[n++] = (char)lower(*p++);
        *rest = q;
        break;
    }
    return n;
}

/* Tokenize plain ASCII inside a validated mixed-language slice. Dot
   boundaries in paths are spoken, sentence stops become pauses. */
static int english(S64Tts *t, const char *p, const char *end){
    const char *begin = p;
    while(p < end){
        s64_at(&t->work.front.controls,p);
        if(letter(*p)){
            char *key = t->work.front.word;
            int n = 0, upper = 1;
            while(p < end && (letter(*p) ||
                  (*p == '\'' && end - p > 1 && letter(p[1])))){
                if(n == 96)return S64_ELIMIT;
                if(*p >= 'a' && *p <= 'z' && !(*p == 's' && n > 1 &&
                   (end - p == 1 || !letter(p[1]))))upper = 0;
                key[n++] = (char)lower(*p++);
            }
            n = en_compound(key, n, &p, end);
            key[n] = 0;
            const char *next = en_gap(p, end);
            if(n == 1 && key[0] == 'a' && next < end && letter(*next) &&
               end - next > 1 && letter(next[1])){
                TRY(add(t, 504 + 6 * 39 + 3));
            }else{
                TRY(en_token(t, key, n, upper));
                if(n == 1 && key[0] == 'c' && p < end){
                    if(end - p >= 2 && *p == '+' && p[1] == '+'){
                        TRY(WORD("plus"));
                        TRY(WORD("plus"));
                        p += 2;
                    }else if(*p == '#'){
                        TRY(WORD("sharp"));
                        ++p;
                    }
                }
            }
        }else if(digit(*p) || (*p == '$' && end - p > 1 && digit(p[1]))){
            TRY(en_quantity(t, &p, end));
        }else{
            if(*p == '.' && p > begin && letter(p[-1]) && end - p > 1 && letter(p[1])){
                TRY(WORD("dot"));
            }else if(strchr("?!.,:;", (unsigned char)*p)){
                TRY(pause_id(t));
            }
            ++p;
        }
    }
    return S64_OK;
}
