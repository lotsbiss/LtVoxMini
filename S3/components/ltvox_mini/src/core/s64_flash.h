/* S66F read-only access. Supply the memory-mapped voice.s64 for the entire lifetime. */
#ifndef S64_FLASH_H
#define S64_FLASH_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    const uint8_t *model, *han, *words, *lists, *map;
} S64View;
enum { S64_MODEL, S64_HAN, S64_WORDS, S64_LISTS, S64_MAP };
enum { S64_REGULAR=0, S64_PRIORITY=1, S64_MAX_WORD=8 };
typedef struct { uint8_t initial, final_id, tone; } S64Phones;

/* Open checks lengths and CRC in place. Zero on failure. */
int s64_open(S64View *v,const void *blob,size_t size);
unsigned s64_bytes(const S64View *v,unsigned section);
/* Input is decoded U+4E00..9FFF, not raw UTF-8. Zero denotes no entry. */
uint16_t s64_char(const S64View *v,uint32_t cp);
int s64_phones(const S64View *v,uint16_t code,S64Phones *out);
/* Return longest matching prefix length. Output space: 8 uint16_t.
   No match: return 0, fall back to s64_char in layer 0. Layer 1 is an
   independent pass over the input after layer 0, before tone sandhi. */
unsigned s64_match(const S64View *v,const uint16_t *text,size_t n,
                   unsigned layer,uint16_t out[S64_MAX_WORD]);
/* Index in the model's 505-row embedding matrix. -1 if absent. */
int s64_model_id(const S64View *v,unsigned raw);
/* Zero-copy iteration of rhotic/context word lists. Supply list=0,1,2
   and cursor initially zero. Returns byte pointer to UTF-16LE code units,
   and sets nchars. NULL at end. Do not cast unaligned bytes to uint16_t*. */
const uint8_t *s64_list_next(const S64View *v,unsigned list,unsigned *cursor,unsigned *nchars);
#ifdef __cplusplus
}
#endif
#endif
