#pragma once
/* Included by game.h. Declarations only: games never own sockets or serializers. */
#include <stddef.h>

typedef enum {
    LC_NET_BOOL, LC_NET_U8, LC_NET_U16, LC_NET_U32, LC_NET_I32, LC_NET_F32, LC_NET_Q16
} LcNetType;
typedef struct {
    size_t offset;
    LcNetType type;
    /* Q16 maps a finite float in [low, high] to two bytes. Out-of-range values
     * fail publication instead of silently clipping gameplay. Other types use zero. */
    float low, high;
    bool reset; /* Teleport/life revision: discard interpolation history. */
} LcNetField;
#define LC_NET_NATIVE_TYPE(value) _Generic((value), bool: LC_NET_BOOL, uint8_t: LC_NET_U8, \
    uint16_t: LC_NET_U16, uint32_t: LC_NET_U32, int32_t: LC_NET_I32, float: LC_NET_F32)
#define LC_NET_FIELD(T, member, kind) {offsetof(T, member) + \
    0 * sizeof(char[LC_NET_NATIVE_TYPE(((T *)0)->member) == LC_NET_##kind ? 1 : -1]), \
    LC_NET_##kind, 0, 0, false}
#define LC_NET_QUANTIZED(T, member, low_, high_) {offsetof(T, member) + \
    0 * sizeof(char[_Generic(((T *)0)->member, float: 1, default: -1)]), LC_NET_Q16, low_, high_, false}
typedef struct {
    size_t offset, stride;
    unsigned count; /* Fixed pool size; per_player uses the session capacity instead. */
    const LcNetField *fields;
    unsigned field_count;
    bool per_player;
    bool owner_only; /* Per-player groups only. Never send another player's secrets. */
} LcNetGroup;
typedef struct {
    uint32_t revision; /* Bump for changes to rules, content or field meanings. Zero opts out. */
    uint32_t actions;  /* Allowed LcInput bits, densely packed by the host. */
    bool aim;         /* Two quantized angles; omit for button-only games. */
    const LcNetGroup *groups;
    unsigned group_count;
    /* Opt into the shared online round runner once draw is fully described by
     * these fields. The authority alone initializes and steps live rules. */
    bool playable;
    /* Optional. Rebuild result columns from public state without running game rules. */
    void (*guest_stats)(const void *state, LcRound *round);
} LcNetwork;
