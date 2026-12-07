#include "components/items/security.h"

#include <assert.h>
#include <math.h>

static int close_enough(float actual, float expected)
{
    return fabsf(actual - expected) < 0.001f;
}

int main(void)
{
    float chance;

    /* Security::pickLock: (0.2*Agility + 0.1*Luck + Security) * quality
       * fatigue + fPickLockMult * lock strength. */
    chance = mw_security_pick_lock_chance(50.0f, 40.0f, 30.0f, 0.9f, 1.2f,
                                          20, 0.5f);
    assert(close_enough(chance, 57.52f));

    /* High skill still cannot pick a non-positive lock level. */
    assert(mw_security_pick_lock_chance(100.0f, 100.0f, 100.0f, 1.0f, 2.0f,
                                        0, 1.0f) == 0.0f);
    assert(mw_security_pick_lock_chance(100.0f, 100.0f, 100.0f, 1.0f, 2.0f,
                                        -5, 1.0f) == 0.0f);

    /* Security::probeTrap adds fTrapCostMult * spell points before scaling. */
    chance = mw_security_disarm_trap_chance(50.0f, 40.0f, 30.0f, 0.9f, 1.1f,
                                            15, 0.4f);
    assert(close_enough(chance, 49.5f));

    /* Degenerate inputs are impossible, not negative chances. */
    assert(mw_security_pick_lock_chance(0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 10,
                                        0.0f) == 0.0f);
    assert(mw_security_disarm_trap_chance(0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 10,
                                          0.0f) == 0.0f);
    assert(mw_security_pick_lock_chance(NAN, 0.0f, 0.0f, 1.0f, 1.0f, 10,
                                        1.0f) == 0.0f);
    assert(mw_security_disarm_trap_chance(0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 10,
                                          1.0f) == 0.0f);
    assert(mw_security_pick_lock_chance(50.0f, 40.0f, 30.0f, 0.9f, -1.0f, 20,
                                        0.5f) == 0.0f);

    /* One use per attempt; an exhausted tool is removed by the caller. */
    assert(mw_security_remaining_uses(5) == 4);
    assert(mw_security_remaining_uses(1) == 0);
    assert(mw_security_remaining_uses(0) == 0);
    assert(mw_security_remaining_uses(-3) == 0);

    return 0;
}
