/*
 * fish.c — bitta baliqning mantiqi: o'lcham darajasi, sprite, harakat.
 * 1-bosqich: faqat o'lcham darajasini aniqlash. Qolgani 3-4-bosqichlarda.
 */
#include "fish.h"
#include "config.h"

/* RSS (KB) bo'yicha baliq o'lchami darajasini qaytaradi */
fish_size_t fish_size_from_rss(unsigned long rss_kb)
{
    if (rss_kb < RSS_SMALL_KB)
        return FISH_TINY;
    if (rss_kb < RSS_MEDIUM_KB)
        return FISH_SMALL;
    if (rss_kb < RSS_WHALE_KB)
        return FISH_MEDIUM;
    return FISH_WHALE;
}
