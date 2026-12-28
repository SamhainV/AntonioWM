#include "wm.h"

#include <stdlib.h>

static bool is_special_above_type(const Client *client)
{
    return client->window_type == CLIENT_TYPE_DOCK ||
           client->window_type == CLIENT_TYPE_MENU ||
           client->window_type == CLIENT_TYPE_DROPDOWN_MENU ||
           client->window_type == CLIENT_TYPE_POPUP_MENU ||
           client->window_type == CLIENT_TYPE_TOOLTIP ||
           client->window_type == CLIENT_TYPE_NOTIFICATION ||
           client->window_type == CLIENT_TYPE_SPLASH;
}

static int base_layer(const Client *client)
{
    if (client->window_type == CLIENT_TYPE_DESKTOP) {
        return 0;
    }
    if (client->below) {
        return 1;
    }
    if (client->fullscreen) {
        return 5;
    }
    if (client->above || is_special_above_type(client)) {
        return 3;
    }
    return 2;
}

static int client_layer(const Client *client)
{
    Window parent_window;
    int layer;
    unsigned int depth = 0U;

    if (client == NULL) {
        return 2;
    }

    layer = base_layer(client);
    parent_window = client->transient_for;
    while (parent_window != None && depth < 32U) {
        Client *parent = client_find(parent_window);
        int parent_layer;

        if (parent == NULL || parent == client) {
            break;
        }
        parent_layer = base_layer(parent);
        if (parent_layer > layer) {
            layer = parent_layer;
        }
        parent_window = parent->transient_for;
        ++depth;
    }
    return layer;
}

static size_t managed_visible_count(void)
{
    Client *client;
    size_t count = 0U;

    if (wm.taskbar_window != None) {
        ++count;
    }
    if (menu_is_open() && wm.menu_window != None) {
        ++count;
    }

    for (client = wm.clients; client != NULL; client = client->next) {
        if (client->visible && client->frame != None) {
            ++count;
        }
    }
    return count;
}

typedef struct {
    Window frame;
    Client *client;
    int layer;
} StackEntry;

static int compare_frame(const void *left, const void *right)
{
    const StackEntry *a = left;
    const StackEntry *b = right;
    return (a->frame > b->frame) - (a->frame < b->frame);
}

/* The transaction keeps this temporary index valid. It avoids a client-list
 * walk for every root child, layer and transient-parent comparison. */
static const StackEntry *entry_for_frame(const StackEntry *index, size_t count,
                                         Window frame)
{
    StackEntry key = {.frame = frame};
    return bsearch(&key, index, count, sizeof(*index), compare_frame);
}

static void keep_transients_above_parents(StackEntry *bottom_to_top, size_t count)
{
    bool changed = true;
    unsigned int pass = 0U;

    while (changed && pass < 32U) {
        size_t child_index;

        changed = false;
        for (child_index = 0U; child_index < count; ++child_index) {
            Client *child = bottom_to_top[child_index].client;
            size_t parent_index;

            if (child == NULL || child->transient_for == None) {
                continue;
            }
            for (parent_index = 0U; parent_index < count; ++parent_index) {
                Client *parent = bottom_to_top[parent_index].client;

                if (parent != NULL && parent->window == child->transient_for) {
                    break;
                }
            }
            if (parent_index < count && child_index < parent_index) {
                StackEntry child_entry = bottom_to_top[child_index];
                size_t move;

                for (move = child_index; move < parent_index; ++move) {
                    bottom_to_top[move] = bottom_to_top[move + 1U];
                }
                bottom_to_top[parent_index] = child_entry;
                changed = true;
                break;
            }
        }
        ++pass;
    }
}

static void apply_stacking(void)
{
    size_t wanted = managed_visible_count();
    StackEntry *bottom_to_top;
    StackEntry *index_by_frame;
    size_t indexed = 0U;
    Client *client;
    Window *top_to_bottom;
    Window root_return;
    Window parent_return;
    Window *children = NULL;
    unsigned int child_count = 0U;
    size_t count = 0U;
    int layer;
    unsigned int index;

    if (wanted == 0U) {
        ewmh_update_client_list();
        return;
    }

    index_by_frame = calloc(wanted, sizeof(*index_by_frame));
    bottom_to_top = calloc(wanted, sizeof(*bottom_to_top));
    top_to_bottom = calloc(wanted, sizeof(*top_to_bottom));
    if (index_by_frame == NULL || bottom_to_top == NULL || top_to_bottom == NULL) {
        free(index_by_frame);
        free(bottom_to_top);
        free(top_to_bottom);
        return;
    }

    if (XQueryTree(wm.display,
                   wm.root,
                   &root_return,
                   &parent_return,
                   &children,
                   &child_count) == 0) {
        free(index_by_frame);
        free(bottom_to_top);
        free(top_to_bottom);
        return;
    }

    for (client = wm.clients; client != NULL; client = client->next) {
        if (client->visible && client->frame != None) {
            index_by_frame[indexed++] = (StackEntry){client->frame, client,
                                                     client_layer(client)};
        }
    }
    if (wm.taskbar_window != None) {
        index_by_frame[indexed++] = (StackEntry){wm.taskbar_window, NULL, 4};
    }
    if (menu_is_open() && wm.menu_window != None) {
        index_by_frame[indexed++] = (StackEntry){wm.menu_window, NULL, 4};
    }
    qsort(index_by_frame, indexed, sizeof(*index_by_frame), compare_frame);
    for (layer = 0; layer <= 5; ++layer) {
        for (index = 0U; index < child_count; ++index) {
            const StackEntry *entry = entry_for_frame(index_by_frame, indexed,
                                                       children[index]);
            if (entry != NULL && entry->layer == layer && count < wanted) {
                bottom_to_top[count++] = *entry;
            }
        }
    }

    keep_transients_above_parents(bottom_to_top, count);
    for (index = 0U; index < count; ++index) {
        top_to_bottom[index] = bottom_to_top[count - index - 1U].frame;
    }
    if (count > 1U) {
        XRestackWindows(wm.display, top_to_bottom, (int)count);
    }

    if (children != NULL) {
        XFree(children);
    }
    free(index_by_frame);
    free(bottom_to_top);
    free(top_to_bottom);
    ewmh_update_client_list();
    task_preview_raise();
    switcher_raise();
}

/* No other X connection can observe intermediate stacking inside a server
 * transaction. Desktop switches request this once per changed window: apply
 * the final order once, before releasing the outer grab. */
static bool stacking_pending;

void stacking_flush(void)
{
    if (!stacking_pending) return;
    stacking_pending = false;
    apply_stacking();
}

void stacking_enforce(void)
{
    stacking_pending = true;
    if (!x11_transaction_active()) stacking_flush();
}

void stacking_raise(Client *client)
{
    Client *parent;

    if (client == NULL || client->frame == None) {
        return;
    }
    parent = client_find(client->transient_for);
    if (parent != NULL && parent->visible && parent->frame != None) {
        XRaiseWindow(wm.display, parent->frame);
    }
    XRaiseWindow(wm.display, client->frame);
    stacking_enforce();
}

void stacking_lower(Client *client)
{
    if (client == NULL || client->frame == None) {
        return;
    }
    XLowerWindow(wm.display, client->frame);
    stacking_enforce();
}

void stacking_restack_request(Client *client, Window sibling, int detail)
{
    XWindowChanges changes;
    unsigned int mask = CWStackMode;
    Client *sibling_client;

    if (client == NULL || client->frame == None) {
        return;
    }

    changes.x = 0;
    changes.y = 0;
    changes.width = 1;
    changes.height = 1;
    changes.border_width = 0;
    changes.sibling = sibling;
    changes.stack_mode = detail;

    sibling_client = client_find(sibling);
    if (sibling_client == NULL) {
        sibling_client = client_find_any(sibling);
    }
    if (sibling_client != NULL && sibling_client != client) {
        changes.sibling = sibling_client->frame;
        mask |= CWSibling;
    }
    XConfigureWindow(wm.display, client->frame, mask, &changes);
    stacking_enforce();
}
