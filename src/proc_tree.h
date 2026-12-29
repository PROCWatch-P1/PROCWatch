/*
 * proc_tree.h - PID->index lookup and parent/child links for a snapshot.
 */
#ifndef PROCWATCH_PROC_TREE_H
#define PROCWATCH_PROC_TREE_H

#include "proc_scan.h"

typedef struct {
    pid_t *keys;      /* open-addressing hash table: PID -> snapshot index */
    size_t *vals;
    size_t cap;       /* power of two */
} pid_index;

typedef struct {
    const proc_snapshot *snap;
    pid_index index;
    size_t *child_start; /* children of record i are child_list[child_start[i] .. +child_count[i]] */
    size_t *child_count;
    size_t *child_list;
    size_t *roots;       /* records whose parent is 0 or missing from the snapshot */
    size_t root_count;
} proc_tree;

int pid_index_build(pid_index *idx, const proc_snapshot *snap);
/* Returns the snapshot index or (size_t)-1 when absent. */
size_t pid_index_get(const pid_index *idx, pid_t pid);
void pid_index_free(pid_index *idx);

int proc_tree_build(proc_tree *tree, const proc_snapshot *snap);
void proc_tree_free(proc_tree *tree);

#endif
