#include "components/dialogue/select.h"

#include <ctype.h>
#include <string.h>

static int equal_folded(const char *left, const char *right)
{
    if (!left)
        left = "";
    if (!right)
        right = "";
    while (*left && *right) {
        if (tolower((unsigned char)*left) != tolower((unsigned char)*right))
            return 0;
        ++left;
        ++right;
    }
    return *left == *right;
}

static int starts_folded(const char *value, const char *prefix)
{
    if (!value)
        value = "";
    if (!prefix)
        prefix = "";
    while (*prefix) {
        if (!*value || tolower((unsigned char)*value) != tolower((unsigned char)*prefix))
            return 0;
        ++value;
        ++prefix;
    }
    return 1;
}

static int compare(uint8_t op, float left, float right)
{
    switch (op) {
    case '0': return left == right;
    case '1': return left != right;
    case '2': return left > right;
    case '3': return left >= right;
    case '4': return left < right;
    case '5': return left <= right;
    default: return 0;
    }
}

static enum mw_dlg1_result read_filter(const mw_dlg1_file *file,
                                        uint32_t offset,
                                        char *buffer,
                                        uint32_t capacity)
{
    return mw_dlg1_read_string(file, offset, buffer, capacity);
}

static int speaker_matches(const mw_dlg1_file *file,
                           const mw_dlg1_response *response,
                           const mw_dialogue_speaker *speaker)
{
    char filter[5][256];
    unsigned i;
    for (i = 0; i < 5; ++i)
        if (read_filter(file, response->speaker_filter_offsets[i], filter[i], sizeof(filter[i])) != MW_DLG1_OK)
            return 0;

    if (speaker->creature && filter[0][0] == '\0')
        return 0;
    if (filter[0][0] && !equal_folded(filter[0], speaker->id))
        return 0;
    if (!speaker->creature) {
        if (filter[1][0] && !equal_folded(filter[1], speaker->race))
            return 0;
        if (filter[2][0] && !equal_folded(filter[2], speaker->class_id))
            return 0;
        if (filter[3][0]) {
            if (equal_folded(filter[3], "ffff")) {
                if (speaker->faction && speaker->faction[0])
                    return 0;
            } else if (!equal_folded(filter[3], speaker->faction)) {
                return 0;
            }
        }
        if (response->rank >= 0 && !equal_folded(filter[3], "ffff") &&
            speaker->rank < response->rank)
            return 0;
        if (response->sex >= 0 && speaker->sex != response->sex)
            return 0;
    }
    if (filter[4][0] && !starts_folded(speaker->cell, filter[4]))
        return 0;
    return 1;
}

static int difference_condition(uint8_t kind,
                               const char *name,
                               const mw_dialogue_speaker *speaker,
                               const char *cell)
{
    switch (kind) {
    case '7': return !equal_folded(speaker->id, name);
    case '8': return !equal_folded(speaker->faction, name);
    case '9': return !equal_folded(speaker->class_id, name);
    case 'A': return !equal_folded(speaker->race, name);
    case 'B': return !starts_folded(cell, name);
    default: return 0;
    }
}

static int condition_matches(const mw_dlg1_file *file,
                             const mw_dlg1_condition *condition,
                             const mw_dialogue_query *query)
{
    char name[256];
    float value = 0.0f;
    int found;
    if (mw_dlg1_read_string(file, condition->name_offset, name, sizeof(name)) != MW_DLG1_OK)
        return 0;
    if (condition->kind == '7' || condition->kind == '8' || condition->kind == '9' ||
        condition->kind == 'A' || condition->kind == 'B')
        return difference_condition(condition->kind, name, &query->speaker, query->speaker.cell);
    if (condition->kind == '1' && condition->function == 50) {
        if (query->choice < 0)
            return 0;
        value = (float)query->choice;
        found = 1;
    } else {
        if (!query->condition_lookup)
            return 0;
        found = query->condition_lookup(query->userdata, condition->kind,
                                         condition->function, name, &value);
    }
    if (condition->kind == 'C')
        return found == 0 || (found > 0 && !compare(condition->op, value, condition->value));
    if (condition->kind == '2' && found == 0)
        return 1; /* OpenMW ignores a response condition for an undefined global. */
    if (found <= 0)
        return 0;
    return compare(condition->op, value, condition->value);
}

enum mw_dlg1_result mw_dialogue_select_response(const mw_dlg1_file *file,
                                                 const mw_dlg1_topic *topic,
                                                 const mw_dialogue_query *query,
                                                 uint32_t *response_index)
{
    uint32_t i;
    if (!file || !topic || !query || !response_index ||
        topic->first_response > file->response_count ||
        topic->response_count > file->response_count - topic->first_response)
        return MW_DLG1_BAD_FORMAT;
    for (i = 0; i < topic->response_count; ++i) {
        uint32_t index = topic->first_response + i;
        uint32_t condition_index;
        mw_dlg1_response response;
        if (mw_dlg1_read_response(file, index, &response) != MW_DLG1_OK)
            return MW_DLG1_BAD_FORMAT;
        if (!speaker_matches(file, &response, &query->speaker) ||
            query->speaker.disposition < response.disposition)
            continue;
        for (condition_index = 0; condition_index < response.condition_count; ++condition_index) {
            mw_dlg1_condition condition;
            if (mw_dlg1_read_condition(file, response.first_condition + condition_index,
                                       &condition) != MW_DLG1_OK)
                return MW_DLG1_BAD_FORMAT;
            if (!condition_matches(file, &condition, query))
                break;
        }
        if (condition_index == response.condition_count) {
            *response_index = index;
            return MW_DLG1_OK;
        }
    }
    return MW_DLG1_NOT_FOUND;
}
