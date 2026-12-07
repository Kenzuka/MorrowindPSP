#include "components/magic/effects.h"

#include <ctype.h>
#include <string.h>

static int id_equals(const char *left, const char *right)
{
    if (left == NULL || right == NULL) return 0;
    while (*left != '\0' && *right != '\0') {
        unsigned char a = (unsigned char)*left++;
        unsigned char b = (unsigned char)*right++;
        if (a >= 'A' && a <= 'Z') a = (unsigned char)(a + ('a' - 'A'));
        if (b >= 'A' && b <= 'Z') b = (unsigned char)(b + ('a' - 'A'));
        if (a != b) return 0;
    }
    return *left == '\0' && *right == '\0';
}

int mw_magic_effect_kind_from_id(const char *effect_id)
{
    if (id_equals(effect_id, "RestoreHealth"))
        return MW_MAGIC_EFFECT_RESTORE_HEALTH;
    if (id_equals(effect_id, "RestoreMagicka"))
        return MW_MAGIC_EFFECT_RESTORE_MAGICKA;
    if (id_equals(effect_id, "RestoreFatigue"))
        return MW_MAGIC_EFFECT_RESTORE_FATIGUE;
    if (id_equals(effect_id, "DamageHealth")
        || id_equals(effect_id, "FireDamage")
        || id_equals(effect_id, "FrostDamage")
        || id_equals(effect_id, "ShockDamage")
        || id_equals(effect_id, "Poison")
        || id_equals(effect_id, "SunDamage"))
        return MW_MAGIC_EFFECT_DAMAGE_HEALTH;
    if (id_equals(effect_id, "DamageMagicka"))
        return MW_MAGIC_EFFECT_DAMAGE_MAGICKA;
    if (id_equals(effect_id, "DamageFatigue"))
        return MW_MAGIC_EFFECT_DAMAGE_FATIGUE;
    return MW_MAGIC_EFFECT_UNSUPPORTED;
}

static int restore(int32_t *value, int32_t maximum, int32_t magnitude)
{
    int32_t before;
    if (value == NULL || maximum <= 0 || magnitude <= 0)
        return MW_MAGIC_APPLY_NO_EFFECT;
    before = *value;
    if (before >= maximum)
        return MW_MAGIC_APPLY_NO_EFFECT;
    if (magnitude > maximum - before)
        *value = maximum;
    else
        *value = before + magnitude;
    return *value != before ? MW_MAGIC_APPLY_OK : MW_MAGIC_APPLY_NO_EFFECT;
}

static int damage(int32_t *value, int32_t magnitude)
{
    int32_t before;
    if (value == NULL || magnitude <= 0)
        return MW_MAGIC_APPLY_NO_EFFECT;
    before = *value;
    if (before <= 0)
        return MW_MAGIC_APPLY_NO_EFFECT;
    if (magnitude >= before)
        *value = 0;
    else
        *value = before - magnitude;
    return MW_MAGIC_APPLY_OK;
}

int mw_magic_apply_instant(mw_player_stats *stats, int kind, int32_t magnitude)
{
    if (stats == NULL || magnitude <= 0)
        return MW_MAGIC_APPLY_UNSUPPORTED;
    switch (kind) {
    case MW_MAGIC_EFFECT_RESTORE_HEALTH:
        return restore(&stats->health, stats->health_max, magnitude);
    case MW_MAGIC_EFFECT_RESTORE_MAGICKA:
        return restore(&stats->magicka, stats->magicka_max, magnitude);
    case MW_MAGIC_EFFECT_RESTORE_FATIGUE:
        return restore(&stats->fatigue, stats->fatigue_max, magnitude);
    case MW_MAGIC_EFFECT_DAMAGE_HEALTH:
        return damage(&stats->health, magnitude);
    case MW_MAGIC_EFFECT_DAMAGE_MAGICKA:
        return damage(&stats->magicka, magnitude);
    case MW_MAGIC_EFFECT_DAMAGE_FATIGUE:
        return damage(&stats->fatigue, magnitude);
    default:
        return MW_MAGIC_APPLY_UNSUPPORTED;
    }
}

int32_t mw_magic_roll_magnitude(int32_t minimum, int32_t maximum,
                                uint32_t roll)
{
    int64_t span;
    if (maximum < minimum) {
        int32_t swap = minimum;
        minimum = maximum;
        maximum = swap;
    }
    span = (int64_t)maximum - minimum + 1;
    if (span <= 0) return minimum;
    return minimum + (int32_t)(roll % (uint32_t)span);
}
