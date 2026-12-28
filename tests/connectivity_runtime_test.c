#include <assert.h>
#include <string.h>
#include "eg_connectivity.h"

typedef struct {
    eg_connectivity_t *m;
    unsigned kind, starts, stops;
    uint32_t token;
    esp_err_t start_error, stop_error;
    bool limit;
} fake_t;

static unsigned stop_order[16], stop_count;

static bool admission(void *ctx, uint8_t proposed)
{
    fake_t *f = ctx;
    assert(eg_conn_set_mode(f->m, f->kind, EG_CONN_OFF) == ESP_ERR_INVALID_STATE);
    /* All pairs may coexist individually, but forbid this aggregate. */
    return !f->limit || proposed != (EG_CONN_BIT(EG_CONN_STA) |
                                     EG_CONN_BIT(EG_CONN_AP) | EG_CONN_BIT(EG_CONN_BLE));
}
static esp_err_t start(void *ctx, uint32_t token)
{
    fake_t *f = ctx;
    assert(!eg_conn_sleep_quiescent(f->m));
    ++f->starts;
    f->token = token;
    assert(eg_conn_report(f->m, f->kind, token, EG_CONN_READY, ESP_OK) == ESP_ERR_INVALID_STATE);
    return f->start_error;
}
static esp_err_t stop(void *ctx)
{
    fake_t *f = ctx;
    assert(!eg_conn_sleep_quiescent(f->m));
    ++f->stops;
    stop_order[stop_count++] = f->kind;
    assert(!(f->m->ready & EG_CONN_BIT(f->kind)));
    assert(eg_conn_shutdown(f->m) == ESP_ERR_INVALID_STATE);
    return f->stop_error;
}
static const eg_conn_ops_t ops = {.admit=admission, .start=start, .stop=stop};
static void observe(const eg_event_t *ev, void *ctx)
{
    eg_connectivity_t *m = ctx;
    assert(ev->type == EG_EVENT_CONNECTION_STATE);
    eg_conn_status_t out;
    assert(eg_conn_status(m, ev->source, &out) == ESP_OK);
    assert(eg_conn_request(m, ev->source, 1) == ESP_ERR_INVALID_STATE);
}
static eg_conn_status_t status(eg_connectivity_t *m, unsigned kind)
{
    eg_conn_status_t result;
    assert(eg_conn_status(m, kind, &result) == ESP_OK);
    return result;
}
static void setup(eg_connectivity_t *m, eg_capabilities_t *caps, eg_event_bus_t *events,
                  fake_t f[4], eg_conn_provider_t p[4], uint8_t board, bool restrict_eth)
{
    *m = (eg_connectivity_t){0};
    assert(eg_capabilities_init(caps, 0, 0, EG_CAP_CONNECTIVITY));
    eg_events_init(events);
    for (unsigned i = 0; i < 4; ++i) {
        f[i] = (fake_t){.m=m, .kind=i};
        p[i] = (eg_conn_provider_t){&ops, &f[i], (uint8_t)i, EG_CONN_MASK & ~EG_CONN_BIT(i)};
    }
    if (restrict_eth) p[3].coexist &= ~EG_CONN_BIT(0);
    stop_count = 0;
    assert(eg_conn_init(m, p, 4, board, caps, events) == ESP_OK);
    assert(eg_events_subscribe(events, EG_EVENT_CONNECTION_STATE, observe, m));
}

static void ownership(void)
{
    eg_connectivity_t m;
    eg_capabilities_t c;
    eg_event_bus_t ev;
    fake_t f[4]; eg_conn_provider_t p[4];
    setup(&m, &c, &ev, f, p, EG_CONN_MASK, false);
    assert(!m.ready && !m.occupied && !c.ready && f[0].starts == 0);
    assert(eg_conn_sleep_quiescent(&m));
    assert(eg_conn_request(&m, EG_CONN_STA, 1) == ESP_ERR_INVALID_STATE);
    assert(eg_conn_set_mode(&m, EG_CONN_USB, EG_CONN_AUTO) == ESP_ERR_NOT_SUPPORTED);
    assert(eg_conn_set_mode(&m, EG_CONN_STA, EG_CONN_AUTO) == ESP_OK);
    assert(eg_conn_request(&m, EG_CONN_STA, 0) == ESP_OK);
    assert(eg_conn_request(&m, EG_CONN_STA, 0) == ESP_OK);
    assert(eg_conn_request(&m, EG_CONN_STA, 15) == ESP_OK);
    assert(eg_conn_request(&m, EG_CONN_STA, EG_CONN_OWNER_LIMIT) == ESP_ERR_INVALID_ARG);
    assert(eg_conn_request(&m, EG_CONN_STA, 23) == ESP_OK);
    assert(f[0].starts == 1 && status(&m, 0).owners == 0x808001);
    assert(eg_conn_release(&m, EG_CONN_STA, 23) == ESP_OK);
    assert(f[0].starts == 1 && status(&m, 0).owners == 0x8001);
    assert(status(&m, 0).state == EG_CONN_STARTING && !c.ready);
    assert(!eg_conn_sleep_quiescent(&m));
    assert(eg_conn_report(&m, 0, f[0].token, EG_CONN_CONNECTING, ESP_OK) == ESP_OK);
    assert(eg_conn_report(&m, 0, f[0].token, EG_CONN_LINK_UP, ESP_OK) == ESP_OK && !c.ready);
    assert(eg_conn_report(&m, 0, f[0].token, EG_CONN_READY, ESP_OK) == ESP_OK);
    assert(c.ready == EG_CAP_CONNECTIVITY);
    assert(eg_conn_set_mode(&m, 0, EG_CONN_OFF) == ESP_ERR_INVALID_STATE);
    assert(eg_conn_release(&m, 0, 7) == ESP_OK && f[0].stops == 0);
    assert(eg_conn_release(&m, 0, 0) == ESP_OK && f[0].stops == 0);
    assert(eg_conn_set_mode(&m, 0, EG_CONN_ON) == ESP_OK);
    assert(eg_conn_release(&m, 0, 15) == ESP_OK && f[0].stops == 0);
    assert(eg_conn_set_mode(&m, 0, EG_CONN_AUTO) == ESP_OK && f[0].stops == 1 && !c.ready);
    assert(eg_conn_sleep_quiescent(&m));
    const uint32_t old = f[0].token;
    assert(eg_conn_request(&m, 0, 1) == ESP_OK && f[0].token != old);
    assert(eg_conn_report(&m, 0, old, EG_CONN_READY, ESP_OK) == ESP_ERR_INVALID_STATE);
    assert(eg_conn_report(&m, 0, f[0].token, EG_CONN_READY, ESP_OK) == ESP_OK);
    assert(eg_conn_report(&m, 0, f[0].token, EG_CONN_CONNECTING, ESP_OK) == ESP_OK && !c.ready);
    assert(eg_conn_report(&m, 0, f[0].token, EG_CONN_LINK_UP, ESP_OK) == ESP_OK);
    assert(ev.dropped > 0);
    assert(eg_events_dispatch(&ev, EG_EVENT_CAPACITY) > 0);
    assert(eg_conn_shutdown(&m) == ESP_OK && f[0].stops == 2);
    assert(eg_conn_shutdown(&m) == ESP_OK && f[0].stops == 2);
    assert(eg_conn_request(&m, 0, 1) == ESP_ERR_INVALID_STATE);
}

static void coexistence(void)
{
    eg_connectivity_t m; eg_capabilities_t c; eg_event_bus_t ev;
    fake_t f[4]; eg_conn_provider_t p[4];
    setup(&m, &c, &ev, f, p, EG_CONN_MASK, true);
    eg_conn_policy_t policy = eg_conn_default_policy();
    policy.coexist[0] &= ~EG_CONN_BIT(2);
    assert(eg_conn_set_policy(&m, &policy) == ESP_ERR_INVALID_ARG);
    policy.coexist[2] &= ~EG_CONN_BIT(0);
    policy.priority[0] = policy.priority[1];
    assert(eg_conn_set_policy(&m, &policy) == ESP_ERR_INVALID_ARG);
    policy.priority[0] = 0;
    assert(eg_conn_set_policy(&m, &policy) == ESP_OK);
    assert(eg_conn_set_mode(&m, 0, EG_CONN_ON) == ESP_OK);
    eg_conn_diag_t d;
    assert(!eg_conn_diagnostic(&m,EG_CONN_STA,&d)&&d.occupied&&!d.ready);
    assert(!(d.pairwise&EG_CONN_BIT(EG_CONN_BLE))&&!(d.pairwise&EG_CONN_BIT(EG_CONN_ETHERNET)));
    assert(eg_conn_set_mode(&m, 2, EG_CONN_ON) == ESP_ERR_INVALID_STATE);
    assert(!f[2].starts && f[0].stops == 0 && status(&m, 2).mode == EG_CONN_OFF);
    policy = eg_conn_default_policy();
    assert(eg_conn_set_policy(&m, &policy) == ESP_OK);
    assert(eg_conn_set_mode(&m, 2, EG_CONN_ON) == ESP_OK);
    policy.coexist[0] &= ~EG_CONN_BIT(2);
    policy.coexist[2] &= ~EG_CONN_BIT(0);
    assert(eg_conn_set_policy(&m, &policy) == ESP_ERR_INVALID_STATE);
    assert(m.policy.coexist[0] & EG_CONN_BIT(2));
    f[0].limit = true;
    assert(eg_conn_set_mode(&m, 1, EG_CONN_ON) == ESP_ERR_INVALID_STATE);
    assert(!f[1].starts && !f[0].stops && !f[2].stops);
    /* Immutable provider-level restriction overrides permissive policy. */
    assert(eg_conn_set_mode(&m, 2, EG_CONN_OFF) == ESP_OK);
    assert(eg_conn_set_mode(&m, 3, EG_CONN_ON) == ESP_ERR_INVALID_STATE);
    assert(eg_conn_set_mode(&m, 0, EG_CONN_OFF) == ESP_OK);
    assert(eg_conn_set_mode(&m, 3, EG_CONN_ON) == ESP_OK);
    assert(eg_conn_set_mode(&m, 2, EG_CONN_ON) == ESP_OK);
    assert(eg_conn_shutdown(&m) == ESP_OK);
    assert(stop_count == 4 && stop_order[0] == 2 && stop_order[1] == 0 && stop_order[2] == 2 && stop_order[3] == 3);
}

static void failures(void)
{
    eg_connectivity_t m; eg_capabilities_t c; eg_event_bus_t ev;
    fake_t f[4]; eg_conn_provider_t p[4];
    setup(&m, &c, &ev, f, p, EG_CONN_MASK, false);
    f[0].start_error = ESP_FAIL;
    assert(eg_conn_set_mode(&m, 0, EG_CONN_AUTO) == ESP_OK);
    assert(eg_conn_request(&m, 0, 1) == ESP_FAIL);
    assert(status(&m, 0).state == EG_CONN_FAILED && !status(&m, 0).owners);
    assert(!m.occupied && f[0].stops == 1);
    assert(eg_conn_sleep_quiescent(&m));
    f[0].start_error = ESP_OK;
    assert(eg_conn_request(&m, 0, 1) == ESP_OK);
    assert(eg_conn_report(&m, 0, f[0].token, EG_CONN_READY, ESP_OK) == ESP_OK);
    assert(eg_conn_set_mode(&m, 3, EG_CONN_ON) == ESP_OK);
    assert(eg_conn_report(&m, 3, f[3].token, EG_CONN_READY, ESP_OK) == ESP_OK);
    f[0].stop_error = ESP_ERR_INVALID_STATE;
    assert(eg_conn_report(&m, 0, f[0].token, EG_CONN_FAILED, ESP_FAIL) == ESP_FAIL);
    eg_conn_status_t s = status(&m, 0);
    assert(!eg_conn_sleep_quiescent(&m));
    assert(s.state == EG_CONN_QUARANTINED && s.error == ESP_FAIL && s.cleanup_error == ESP_ERR_INVALID_STATE);
    assert(m.ready == EG_CONN_BIT(3) && m.occupied == (EG_CONN_BIT(0)|EG_CONN_BIT(3)));
    assert(c.ready == EG_CAP_CONNECTIVITY);
    assert(eg_conn_request(&m, 0, 2) == ESP_ERR_INVALID_STATE);
    assert(eg_conn_report(&m, 0, f[0].token, EG_CONN_READY, ESP_OK) == ESP_ERR_INVALID_STATE);
    assert(eg_conn_release(&m, 0, 1) == ESP_ERR_INVALID_STATE);
    assert(eg_conn_shutdown(&m) == ESP_ERR_INVALID_STATE);
    assert(eg_conn_shutdown(&m) == ESP_ERR_INVALID_STATE);
    assert(f[0].stops == 2 && f[3].stops == 1 && !c.ready && m.occupied == EG_CONN_BIT(0));
}

static void declarations(void)
{
    assert(eg_conn_native_board_mask(EG_CAP_WIFI | EG_CAP_BLE)==7);
    assert(!eg_conn_native_board_mask(EG_CAP_ETHERNET_MAC | EG_CAP_USB_OTG));
    eg_connectivity_t m = {0}; eg_capabilities_t c; eg_event_bus_t ev;
    fake_t f[4]; eg_conn_provider_t p[4];
    setup(&m, &c, &ev, f, p, EG_CONN_BIT(EG_CONN_BLE), false);
    assert(m.compiled == 15 && m.board == EG_CONN_BIT(EG_CONN_BLE));
    eg_conn_diag_t d;
    assert(!eg_conn_diagnostic(&m,EG_CONN_STA,&d)&&d.compiled&&!d.board&&!d.pairwise);
    assert(!eg_conn_diagnostic(&m,EG_CONN_USB,&d)&&!d.compiled&&!d.board);
    assert(!eg_conn_diagnostic(&m,EG_CONN_BLE,&d)&&d.compiled&&d.board&&!d.occupied&&!d.ready);
    assert(eg_conn_diagnostic(&m,EG_CONN_KIND_COUNT,&d)==ESP_ERR_INVALID_ARG);
    assert(eg_conn_set_mode(&m, 0, EG_CONN_ON) == ESP_ERR_NOT_SUPPORTED);
    assert(eg_conn_set_mode(&m, 2, EG_CONN_ON) == ESP_OK);
    assert(eg_conn_shutdown(&m) == ESP_OK);
    assert(eg_conn_init(&m, NULL, 0, 0, &c, NULL) == ESP_ERR_INVALID_STATE);
    eg_connectivity_t empty = {0};
    assert(eg_conn_init(&empty, p, 5, 0, &c, NULL) == ESP_ERR_INVALID_ARG);
    p[1].kind = 0;
    assert(eg_conn_init(&empty, p, 4, 0, &c, NULL) == ESP_ERR_INVALID_ARG);
    assert(eg_conn_init(&empty, NULL, 0, 0, &c, NULL) == ESP_OK && !c.ready);
    assert(eg_conn_shutdown(&empty) == ESP_OK);
}

/* Full four-provider admission, independent leases, and no wraparound. */
static void full_composition(void)
{
    eg_connectivity_t m;eg_capabilities_t c;eg_event_bus_t ev;
    fake_t f[4];eg_conn_provider_t p[4];
    setup(&m,&c,&ev,f,p,EG_CONN_MASK,false);
    for(unsigned k=0;k<4;++k){
        assert(!eg_conn_set_mode(&m,k,EG_CONN_AUTO));
        assert(!eg_conn_request(&m,k,0)&&!eg_conn_request(&m,k,15));
        assert(!eg_conn_report(&m,k,f[k].token,EG_CONN_READY,ESP_OK));
    }
    assert(m.ready==15&&m.occupied==15&&c.ready==EG_CAP_CONNECTIVITY);
    for(unsigned k=0;k<4;++k){
        eg_conn_diag_t d;
        assert(!eg_conn_diagnostic(&m,k,&d)&&d.pairwise==(15&~EG_CONN_BIT(k))&&d.status.owners==0x8001);
    }
    assert(!eg_conn_release(&m,EG_CONN_BLE,0)&&!f[EG_CONN_BLE].stops);
    assert(!eg_conn_release(&m,EG_CONN_BLE,15)&&f[EG_CONN_BLE].stops==1);
    assert(m.ready==(15&~EG_CONN_BIT(EG_CONN_BLE)));
    uint32_t old=f[EG_CONN_BLE].token;
    m.sequence=UINT32_MAX-1;
    assert(!eg_conn_request(&m,EG_CONN_BLE,1)&&f[EG_CONN_BLE].token==UINT32_MAX);
    assert(eg_conn_report(&m,EG_CONN_BLE,old,EG_CONN_READY,ESP_OK)==ESP_ERR_INVALID_STATE);
    assert(!eg_conn_release(&m,EG_CONN_BLE,1));
    assert(eg_conn_request(&m,EG_CONN_BLE,1)==ESP_ERR_INVALID_STATE&&!status(&m,EG_CONN_BLE).owners);
    assert(!eg_conn_shutdown(&m)&&!m.ready&&!m.occupied&&!m.running);
    assert(stop_count==5&&stop_order[2]==EG_CONN_ETHERNET&&stop_order[3]==EG_CONN_AP&&stop_order[4]==EG_CONN_STA);
}

int main(void)
{
    ownership();
    coexistence();
    failures();
    declarations();
    full_composition();
    return 0;
}
