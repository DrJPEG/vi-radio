#ifndef LABEL_TEXT_H
#define LABEL_TEXT_H
#include <stddef.h>
#include <string.h>

static int label_text_is_custom(const char *cur, size_t n) {
    static const char en[] = "Thrillbilly Mud Club Radio";
    static const char ours[] = "Custom";
    if (n >= sizeof en - 1 && !memcmp(cur, en, sizeof en - 1)) return 1;
    if (n >= sizeof ours && !memcmp(cur, ours, sizeof ours)) return 1;
    return 0;
}

#endif