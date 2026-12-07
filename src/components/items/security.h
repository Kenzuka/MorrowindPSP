#ifndef MWPSP_ITEMS_SECURITY_H
#define MWPSP_ITEMS_SECURITY_H

#include <stdint.h>

/*
 * Portable port of OpenMW's Security skill checks.
 *
 * Source: apps/openmw/mwmechanics/security.cpp (OpenMW 0.53.0,
 * 2f7c6c034e7de7e652cb287db5704a5c0b7e874a).
 *
 * The PSP runtime does not yet carry lockpick/probe quality records, so these
 * functions are the verified rule layer; inventory/tool integration is a
 * separate step.
 */

/* OpenMW Security::pickLock threshold. The caller compares a 0..99 roll
   against the returned value. Returns 0 for invalid or impossible input. */
float mw_security_pick_lock_chance(float agility, float luck,
                                    float security_skill,
                                    float fatigue_term, float pick_quality,
                                    int32_t lock_strength,
                                    float pick_lock_mult);

/* OpenMW Security::probeTrap threshold. */
float mw_security_disarm_trap_chance(float agility, float luck,
                                      float security_skill,
                                      float fatigue_term, float probe_quality,
                                      int32_t trap_spell_points,
                                      float trap_cost_mult);

/* One use is consumed per attempt; the tool is removed at zero. */
int32_t mw_security_remaining_uses(int32_t uses);

#endif
