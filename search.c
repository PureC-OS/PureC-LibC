#include "include/hosted/search.h"
#include "include/hosted/errno.h"
#include "include/hosted/stdlib.h"
#include "include/hosted/string.h"

struct tree_node {
    const void *key;
    struct tree_node *child[2];
    int height;
};

static int tree_height(const struct tree_node *node)
{
    return node ? node->height : 0;
}

static void tree_update(struct tree_node *node)
{
    int left = tree_height(node->child[0]), right = tree_height(node->child[1]);
    node->height = (left > right ? left : right) + 1;
}

static struct tree_node *tree_rotate(struct tree_node *node, int side)
{
    struct tree_node *up = node->child[side];
    node->child[side] = up->child[!side];
    up->child[!side] = node;
    tree_update(node);
    tree_update(up);
    return up;
}

static struct tree_node *tree_balance(struct tree_node *node)
{
    tree_update(node);
    for (int side = 0; side < 2; side++) {
        if (tree_height(node->child[side]) - tree_height(node->child[!side]) < 2) continue;
        struct tree_node *tall = node->child[side];
        if (tree_height(tall->child[!side]) > tree_height(tall->child[side]))
            node->child[side] = tree_rotate(tall, !side);
        return tree_rotate(node, side);
    }
    return node;
}

static struct tree_node *tree_insert(struct tree_node *node, struct tree_node *fresh,
                                     int (*compare)(const void *, const void *))
{
    if (!node) return fresh;
    int side = compare(fresh->key, node->key) > 0;
    node->child[side] = tree_insert(node->child[side], fresh, compare);
    return tree_balance(node);
}

static struct tree_node *tree_take_first(struct tree_node *node, struct tree_node **first)
{
    if (!node->child[0]) {
        *first = node;
        return node->child[1];
    }
    node->child[0] = tree_take_first(node->child[0], first);
    return tree_balance(node);
}

static struct tree_node *tree_remove(struct tree_node *node, const void *key,
                                     int (*compare)(const void *, const void *))
{
    int order = compare(key, node->key);
    if (order) {
        int side = order > 0;
        node->child[side] = tree_remove(node->child[side], key, compare);
        return tree_balance(node);
    }
    struct tree_node *left = node->child[0], *right = node->child[1], *next;
    free(node);
    if (!left) return right;
    if (!right) return left;
    right = tree_take_first(right, &next);
    next->child[0] = left;
    next->child[1] = right;
    return tree_balance(next);
}

void *tfind(const void *key, void *const *root, int (*compare)(const void *, const void *))
{
    struct tree_node *node = root ? *root : 0;
    while (node) {
        int order = compare(key, node->key);
        if (!order) break;
        node = node->child[order > 0];
    }
    return node;
}

void *tsearch(const void *key, void **root, int (*compare)(const void *, const void *))
{
    if (!root) return 0;
    struct tree_node *node = tfind(key, root, compare);
    if (node) return node;
    node = malloc(sizeof *node);
    if (!node) return 0;
    *node = (struct tree_node){.key = key, .height = 1};
    *root = tree_insert(*root, node, compare);
    return node;
}

void *tdelete(const void *__restrict key, void **__restrict root, int (*compare)(const void *, const void *))
{
    if (!root) return 0;
    struct tree_node *parent = *root, *node = *root;
    while (node) {
        int order = compare(key, node->key);
        if (!order) break;
        parent = node;
        node = node->child[order > 0];
    }
    if (!node) return 0;
    int was_root = parent == node;
    *root = tree_remove(*root, key, compare);
    return was_root ? (void *)root : parent;
}

static void tree_walk(const struct tree_node *node, void (*action)(const void *, VISIT, int), int level)
{
    if (!node->child[0] && !node->child[1]) {
        action(node, leaf, level);
        return;
    }
    action(node, preorder, level);
    if (node->child[0]) tree_walk(node->child[0], action, level + 1);
    action(node, postorder, level);
    if (node->child[1]) tree_walk(node->child[1], action, level + 1);
    action(node, endorder, level);
}

void twalk(const void *root, void (*action)(const void *node, VISIT visit, int level))
{
    if (root && action) tree_walk(root, action, 0);
}

void tdestroy(void *root, void (*free_key)(void *key))
{
    struct tree_node *node = root;
    if (!node) return;
    tdestroy(node->child[0], free_key);
    tdestroy(node->child[1], free_key);
    if (free_key) free_key((void *)node->key);
    free(node);
}

struct hash_link {
    ENTRY entry;
    struct hash_link *next;
};

struct hsearch_table {
    size_t used;
    size_t size;
    struct hash_link **slots;
};

static struct hsearch_data hash_global;

static size_t hash_text(const char *text)
{
    size_t hash = 5381;
    while (*text) hash = hash * 33 + (unsigned char)*text++;
    return hash;
}

static void hash_grow(struct hsearch_table *table)
{
    size_t size = table->size * 2;
    struct hash_link **slots = calloc(size, sizeof *slots);
    if (!slots) return;
    for (size_t i = 0; i < table->size; i++)
        for (struct hash_link *link = table->slots[i], *next; link; link = next) {
            next = link->next;
            size_t slot = hash_text(link->entry.key) & (size - 1);
            link->next = slots[slot];
            slots[slot] = link;
        }
    free(table->slots);
    table->slots = slots;
    table->size = size;
}

int hcreate_r(size_t count, struct hsearch_data *data)
{
    size_t size = 16;
    while (size < count && size <= (size_t)-1 / 4 / sizeof(void *)) size *= 2;
    struct hsearch_table *table = malloc(sizeof *table);
    struct hash_link **slots = calloc(size, sizeof *slots);
    if (!table || !slots) {
        free(table);
        free(slots);
        errno = ENOMEM;
        return 0;
    }
    *table = (struct hsearch_table){.size = size, .slots = slots};
    data->table = table;
    return 1;
}

void hdestroy_r(struct hsearch_data *data)
{
    struct hsearch_table *table = data->table;
    data->table = 0;
    if (!table) return;
    for (size_t i = 0; i < table->size; i++)
        for (struct hash_link *link = table->slots[i], *next; link; link = next) {
            next = link->next;
            free(link);
        }
    free(table->slots);
    free(table);
}

int hsearch_r(ENTRY item, ACTION action, ENTRY **result, struct hsearch_data *data)
{
    struct hsearch_table *table = data->table;
    *result = 0;
    if (!table) {
        errno = EINVAL;
        return 0;
    }
    size_t hash = hash_text(item.key);
    for (struct hash_link *link = table->slots[hash & (table->size - 1)]; link; link = link->next)
        if (!strcmp(link->entry.key, item.key)) {
            *result = &link->entry;
            return 1;
        }
    if (action == FIND) {
        errno = ESRCH;
        return 0;
    }
    struct hash_link *link = malloc(sizeof *link);
    if (!link) {
        errno = ENOMEM;
        return 0;
    }
    if (table->used >= table->size) hash_grow(table);
    size_t slot = hash & (table->size - 1);
    *link = (struct hash_link){.entry = item, .next = table->slots[slot]};
    table->slots[slot] = link;
    table->used++;
    *result = &link->entry;
    return 1;
}

int hcreate(size_t count)
{
    if (hash_global.table) {
        errno = EINVAL;
        return 0;
    }
    return hcreate_r(count, &hash_global);
}

void hdestroy(void)
{
    hdestroy_r(&hash_global);
}

ENTRY *hsearch(ENTRY item, ACTION action)
{
    ENTRY *result;
    hsearch_r(item, action, &result, &hash_global);
    return result;
}

void *lfind(const void *key, const void *base, size_t *count, size_t size, int (*compare)(const void *, const void *))
{
    const char *item = base;
    for (size_t i = 0; i < *count; i++, item += size)
        if (!compare(key, item)) return (void *)item;
    return 0;
}

void *lsearch(const void *key, void *base, size_t *count, size_t size, int (*compare)(const void *, const void *))
{
    void *found = lfind(key, base, count, size, compare);
    if (found) return found;
    return memcpy((char *)base + (*count)++ * size, key, size);
}

struct queue_link {
    struct queue_link *next;
    struct queue_link *previous;
};

void insque(void *element, void *after)
{
    struct queue_link *link = element, *before = after;
    link->previous = before;
    link->next = before ? before->next : 0;
    if (link->next) link->next->previous = link;
    if (before) before->next = link;
}

void remque(void *element)
{
    struct queue_link *link = element;
    if (link->next) link->next->previous = link->previous;
    if (link->previous) link->previous->next = link->next;
}
