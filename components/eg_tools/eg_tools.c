#include "eg_tools.h"

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(eg_tools_t) <= 12, "tool catalog context must remain compact");
_Static_assert(sizeof(eg_tool_descriptor_t) <= 12, "tool descriptor must remain compact");
#endif

bool eg_tools_init(eg_tools_t *m, const eg_tool_descriptor_t *catalog,
                   size_t count, eg_capabilities_t *caps)
{
    if (!m || m->initialized || !caps || !(caps->compiled & EG_CAP_TOOLS) ||
        (caps->ready & EG_CAP_TOOLS) || count > EG_TOOL_LIMIT || (count && !catalog))
        return false;
    for (size_t i = 0; i < count; ++i) {
        const eg_tool_descriptor_t *d = &catalog[i];
        if (!d->id || !d->name || !d->name[0] ||
            d->category >= EG_TOOL_CATEGORY_COUNT || (d->required & ~EG_CAP_KNOWN_MASK))
            return false;
        for (size_t j = 0; j < i; ++j)
            if (catalog[j].id == d->id) return false;
    }
    if (!eg_capabilities_set_ready(caps, EG_CAP_TOOLS, true)) return false;
    *m = (eg_tools_t){.catalog=catalog, .capabilities=caps,
                      .count=(uint8_t)count, .initialized=true};
    return true;
}

bool eg_tools_shutdown(eg_tools_t *m)
{
    if (!m) return false;
    if (!m->initialized) return true;
    if (!eg_capabilities_set_ready(m->capabilities, EG_CAP_TOOLS, false)) return false;
    *m = (eg_tools_t){0};
    return true;
}

size_t eg_tools_count(const eg_tools_t *m)
{
    return m && m->initialized ? m->count : 0;
}

const eg_tool_descriptor_t *eg_tools_at(const eg_tools_t *m, size_t index)
{
    return index < eg_tools_count(m) ? &m->catalog[index] : NULL;
}

const eg_tool_descriptor_t *eg_tools_find(const eg_tools_t *m, uint16_t id)
{
    for (size_t i = 0; i < eg_tools_count(m); ++i)
        if (m->catalog[i].id == id) return &m->catalog[i];
    return NULL;
}

eg_tool_availability_t eg_tools_availability(const eg_tools_t *m, uint16_t id)
{
    if (!m || !m->initialized || !(m->capabilities->ready & EG_CAP_TOOLS))
        return EG_TOOL_UNAVAILABLE;
    const eg_tool_descriptor_t *d = eg_tools_find(m, id);
    if (!d) return EG_TOOL_NOT_COMPILED;
    const eg_capabilities_t *c = m->capabilities;
    const uint32_t hardware = d->required & EG_CAP_HARDWARE_MASK;
    if (hardware & ~c->silicon) return EG_TOOL_UNSUPPORTED;
    if (hardware & ~c->board) return EG_TOOL_NOT_CONFIGURED;
    if (d->required & ~c->compiled) return EG_TOOL_MISSING_PROVIDER;
    if (d->required & ~c->ready) return EG_TOOL_INACTIVE;
    return EG_TOOL_READY;
}
