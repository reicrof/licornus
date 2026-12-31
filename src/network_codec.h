#pragma once
#include <licornus/game.h>

enum { LC_NET_GROUPS = 16, LC_NET_FIELDS = 22, LC_NET_RECORDS = 512, LC_NET_INPUT_MAX = 21 };
typedef union { uint32_t u; int32_t i; float f; uint16_t q; uint8_t b; bool flag; } NetValue;
typedef struct {
    uint32_t epoch;
    uint16_t index;
    NetValue values[LC_NET_FIELDS];
} NetRecord;

/* Local schema validation and compatibility identity. No native padding is hashed. */
uint32_t lc_net_protocol(const LcGame *game, unsigned capacity);
unsigned lc_net_group_count(const LcNetGroup *group, unsigned capacity);
bool lc_net_record_pack(const LcNetGroup *group, const void *state, unsigned index,
                        uint32_t epoch, NetRecord *record);
void lc_net_record_apply(const LcNetGroup *group, const NetRecord *record, void *state);
size_t lc_net_input_pack(const LcNetwork *schema, uint32_t epoch, LcInput input,
                         uint8_t out[LC_NET_INPUT_MAX]);
bool lc_net_input_read(const LcNetwork *schema, uint32_t epoch, const uint8_t *data,
                       size_t size, LcInput *out);
