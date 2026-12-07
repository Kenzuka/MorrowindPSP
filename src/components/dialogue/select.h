#ifndef MWPSP_DIALOGUE_SELECT_H
#define MWPSP_DIALOGUE_SELECT_H

#include "components/dialogue/dlg1.h"

/* Lookup returns 1 for a known value, 0 for a known-missing variable, and -1
   when the runtime does not yet have enough state to evaluate the condition. */
typedef int (*mw_dialogue_condition_lookup)(void *userdata,
                                             uint8_t kind,
                                             uint16_t function,
                                             const char *name,
                                             float *value);

typedef struct mw_dialogue_speaker {
    const char *id;
    const char *race;
    const char *class_id;
    const char *faction;
    const char *cell;
    int32_t sex;
    int32_t rank;
    int32_t disposition;
    int creature;
} mw_dialogue_speaker;

typedef struct mw_dialogue_query {
    mw_dialogue_speaker speaker;
    int32_t choice;
    mw_dialogue_condition_lookup condition_lookup;
    void *userdata;
} mw_dialogue_query;

/* Returns the first ordered INFO response whose static and dynamic filters pass. */
enum mw_dlg1_result mw_dialogue_select_response(const mw_dlg1_file *file,
                                                 const mw_dlg1_topic *topic,
                                                 const mw_dialogue_query *query,
                                                 uint32_t *response_index);

#endif
