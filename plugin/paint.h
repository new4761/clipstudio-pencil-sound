#pragma once
#include <stdint.h>
#include <stddef.h>

// Minimal Windows x64 registration surface. Layout and constants from the
// public CSPBridge bindings (see CSPBridge-LICENSE.txt and README).
typedef struct {
    int (*version)(int *, void *);
    int (*set_id)(void *, void *);
    int (*set_kind)(void *, int);
} ModuleInit;

typedef struct {
    int (*category)(void *, void *, char);
    int (*name)(void *, void *, char);
    int (*preview)(void *, uint8_t);
    int (*blank)(void *, uint8_t);
    int (*targets)(void *, const int *, int);
} FilterInit;

typedef struct {
    int (*ascii)(void **, const char *, int);
    void *unused[4];
    int (*release)(void *);
} Strings;

typedef struct {
    ModuleInit *module;
    void *unused[4];
    FilterInit *filter;
    void *other_records[250];
    Strings *strings;
    void *other_services[255];
    void *host;
} Paint;
_Static_assert(sizeof(void *) == 8 && sizeof(int) == 4, "x64 required");
_Static_assert(offsetof(Paint, filter) == 40 && offsetof(Paint, strings) == 2048 &&
               offsetof(Paint, host) == 4096, "unexpected Paint layout");

typedef struct Session Session;
int configure(Session **state);
void shutdown_sound(Session **state);
