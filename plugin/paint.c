#include "paint.h"
#include <string.h>

static int register_module(Paint *p) {
    ModuleInit *m = p->module;
    int version = 0;
    if (!m || !m->version || !m->set_id || !m->set_kind ||
        m->version(&version, p->host) || version < 1) return -1;
    void *id = NULL;
    if (p->strings->ascii(&id, "FE7A7551-12DC-4DA7-B097-67115ABDEBA5", 36) || !id) return -1;
    int failed = m->set_id(p->host, id) || m->set_kind(p->host, 0x4380);
    p->strings->release(id);
    return failed ? -1 : 0;
}

static int label(Paint *p, int (*set)(void *, void *, char), const char *text) {
    void *s = NULL;
    if (!set || p->strings->ascii(&s, text, (int)strlen(text)) || !s) return -1;
    int result = set(p->host, s, 0);
    p->strings->release(s);
    return result;
}

static int register_filter(Paint *p) {
    const int raster[] = {0x0101, 0x0102, 0x0106};
    FilterInit *f = p->filter;
    if (!f || !f->preview || !f->blank || !f->targets ||
        label(p, f->category, "Drawing Sounds") || label(p, f->name, "Stroke Sound") ||
        f->preview(p->host, 0) || f->blank(p->host, 1) ||
        f->targets(p->host, raster, 3)) return -1;
    return 0;
}

#ifdef _WIN32
__declspec(dllexport)
#endif
void TriglavPluginCall(int *result, void **data, int selector, Paint *p, void *reserved) {
    (void)reserved;
    if (!result) return;
    *result = -1;
    if (!data) return;
    Session *session = selector == 0x0101 ? NULL : *data;
    if (selector == 0x0102) { // Module terminate
        shutdown_sound(&session);
        *data = NULL;
        *result = 0;
    } else if (p && selector == 0x0202) {
        // This is a settings command. Never request a destination image,
        // submit a rectangle or mark any pixels as modified.
        *result = configure(&session);
        *data = session;
    } else if (selector == 0x0203) {
        // Filter termination ends the menu invocation, not the module.
        *result = 0;
    } else if (p && p->strings && p->strings->ascii && p->strings->release) {
        if (selector == 0x0101) {
            *data = NULL;
            *result = register_module(p);
        } else if (selector == 0x0201) {
            *result = register_filter(p);
        }
    }
}
