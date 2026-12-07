#include "asset_path.h"

int mw_asset_path_normalize(const char *source, char *destination,
                            size_t destination_capacity)
{
    size_t input = 0;
    size_t output = 0;
    if (source == NULL || destination == NULL || destination_capacity == 0)
        return 0;
    destination[0] = '\0';
    while (source[input] != '\0') {
        size_t component_start = output;
        while (source[input] == '/' || source[input] == '\\') ++input;
        if (source[input] == '\0') break;
        if (output != 0) {
            if (output + 1 >= destination_capacity) goto invalid;
            destination[output++] = '/';
            component_start = output;
        }
        while (source[input] != '\0' && source[input] != '/'
               && source[input] != '\\') {
            unsigned char character = (unsigned char)source[input++];
            if (character < 0x20 || character == ':'
                || output + 1 >= destination_capacity) goto invalid;
            if (character >= 'A' && character <= 'Z')
                character = (unsigned char)(character + ('a' - 'A'));
            destination[output++] = (char)character;
        }
        if (output == component_start) goto invalid;
        size_t component_length = output - component_start;
        if ((component_length == 1 && destination[component_start] == '.')
            || (component_length == 2 && destination[component_start] == '.'
                && destination[component_start + 1] == '.')) goto invalid;
    }
    if (output == 0) goto invalid;
    destination[output] = '\0';
    return 1;

invalid:
    destination[0] = '\0';
    return 0;
}
