#include "wm.h"

#include <stdlib.h>

static int compare_frame(const void *left, const void *right)
{
    const Client *a = *(Client *const *)left;
    const Client *b = *(Client *const *)right;
    return (a->frame > b->frame) - (a->frame < b->frame);
}

/* Temporary view only: caller must not manage/unmanage/rebuild clients while
 * using it. No index or Client pointer survives the operation's transaction. */
bool client_frame_index_create(ClientFrameIndex *index)
{
    Client *client;
    size_t i = 0U;
    index->entries = NULL;
    index->count = 0U;
    for (client = wm.clients; client != NULL; client = client->next) ++index->count;
    if (index->count == 0U) return true;
    index->entries = calloc(index->count, sizeof(*index->entries));
    if (index->entries == NULL) { index->count = 0U; return false; }
    for (client = wm.clients; client != NULL; client = client->next) index->entries[i++] = client;
    qsort(index->entries, index->count, sizeof(*index->entries), compare_frame);
    return true;
}

Client *client_frame_index_find(const ClientFrameIndex *index, Window frame)
{
    size_t first = 0U, last = index->count;
    if (frame == None) return NULL;
    while (first < last) {
        size_t middle = first + (last - first) / 2U;
        Client *client = index->entries[middle];
        if (client->frame == frame) return client;
        if (client->frame < frame) first = middle + 1U;
        else last = middle;
    }
    return NULL;
}

void client_frame_index_destroy(ClientFrameIndex *index)
{
    free(index->entries);
    index->entries = NULL;
    index->count = 0U;
}
