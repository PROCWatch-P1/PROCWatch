/*
 * proc_tree.c - link each PID to its PPID.
 *
 * Algorithm (O(n)):
 *   1. build a hash table PID -> index into the snapshot array;
 *   2. count children per parent, prefix-sum into child_start[] (CSR layout);
 *   3. fill child_list[]; a record whose parent is absent becomes a root.
 * A parent that exited during the scan therefore just turns its children
 * into roots/orphans instead of breaking the tree.
 */
#include "proc_tree.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#define EMPTY_KEY ((pid_t)0) /* PID 0 is never stored (it is the kernel's idle task) */

static size_t hash_pid(pid_t pid, size_t cap)
{
    /* Knuth multiplicative hash, cap is a power of two */
    return ((size_t)(unsigned int)pid * 2654435761u) & (cap - 1);
}

int pid_index_build(pid_index *idx, const proc_snapshot *snap)
{
    size_t cap = 16;
    while (cap < snap->count * 2)
        cap <<= 1;

    idx->cap = cap;
    idx->keys = calloc(cap, sizeof(*idx->keys));
    idx->vals = calloc(cap, sizeof(*idx->vals));
    if (!idx->keys || !idx->vals) {
        pid_index_free(idx);
        errno = ENOMEM;
        return -1;
    }
    for (size_t i = 0; i < snap->count; i++) {
        pid_t pid = snap->items[i].pid;
        size_t h = hash_pid(pid, cap);
        while (idx->keys[h] != EMPTY_KEY && idx->keys[h] != pid)
            h = (h + 1) & (cap - 1);
        idx->keys[h] = pid;
        idx->vals[h] = i;
    }
    return 0;
}

size_t pid_index_get(const pid_index *idx, pid_t pid)
{
    if (pid == EMPTY_KEY || idx->cap == 0)
        return (size_t)-1;
    size_t h = hash_pid(pid, idx->cap);
    while (idx->keys[h] != EMPTY_KEY) {
        if (idx->keys[h] == pid)
            return idx->vals[h];
        h = (h + 1) & (idx->cap - 1);
    }
    return (size_t)-1;
}

void pid_index_free(pid_index *idx)
{
    free(idx->keys);
    free(idx->vals);
    idx->keys = NULL;
    idx->vals = NULL;
    idx->cap = 0;
}

int proc_tree_build(proc_tree *tree, const proc_snapshot *snap)
{
    size_t n = snap->count;
    size_t *parent_of = NULL;
    size_t *fill = NULL;

    memset(tree, 0, sizeof(*tree));
    tree->snap = snap;
    if (pid_index_build(&tree->index, snap) < 0)
        return -1;

    /* +1 so that n == 0 still gives valid (non-NULL) allocations */
    tree->child_start = calloc(n + 1, sizeof(size_t));
    tree->child_count = calloc(n + 1, sizeof(size_t));
    tree->child_list = calloc(n + 1, sizeof(size_t));
    tree->roots = calloc(n + 1, sizeof(size_t));
    parent_of = calloc(n + 1, sizeof(size_t));
    fill = calloc(n + 1, sizeof(size_t));
    if (!tree->child_start || !tree->child_count || !tree->child_list ||
        !tree->roots || !parent_of || !fill)
        goto oom;

    for (size_t i = 0; i < n; i++) {
        const proc_record *r = &snap->items[i];
        size_t p = (r->ppid == r->pid) ? (size_t)-1 : pid_index_get(&tree->index, r->ppid);
        parent_of[i] = p;
        if (p == (size_t)-1)
            tree->roots[tree->root_count++] = i;
        else
            tree->child_count[p]++;
    }
    for (size_t i = 1; i < n; i++)
        tree->child_start[i] = tree->child_start[i - 1] + tree->child_count[i - 1];
    for (size_t i = 0; i < n; i++) {
        size_t p = parent_of[i];
        if (p != (size_t)-1)
            tree->child_list[tree->child_start[p] + fill[p]++] = i;
    }
    free(parent_of);
    free(fill);
    return 0;

oom:
    free(parent_of);
    free(fill);
    proc_tree_free(tree);
    errno = ENOMEM;
    return -1;
}

void proc_tree_free(proc_tree *tree)
{
    pid_index_free(&tree->index);
    free(tree->child_start);
    free(tree->child_count);
    free(tree->child_list);
    free(tree->roots);
    memset(tree, 0, sizeof(*tree));
}
