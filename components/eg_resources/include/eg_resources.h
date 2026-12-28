#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EG_RESOURCE_LIMIT 32
#define EG_RESOURCE_OWNER_LIMIT 24
#define EG_RESOURCE_NO_OWNER UINT8_MAX

typedef enum {
    EG_RESOURCE_GPIO, EG_RESOURCE_SPI, EG_RESOURCE_I2C, EG_RESOURCE_UART,
    EG_RESOURCE_SDMMC, EG_RESOURCE_USB_OTG, EG_RESOURCE_ETHERNET,
    EG_RESOURCE_MIPI_DSI, EG_RESOURCE_MIPI_CSI, EG_RESOURCE_LCD_RGB, EG_RESOURCE_LDO, EG_RESOURCE_ADC, EG_RESOURCE_PWM, EG_RESOURCE_KIND_COUNT
} eg_resource_kind_t;

typedef struct { uint8_t kind, index; } eg_resource_key_t;
typedef struct {
    uint64_t gpio;
    uint16_t controllers[EG_RESOURCE_KIND_COUNT - 1];
} eg_resource_policy_t;
typedef struct {
    eg_resource_key_t key;
    uint8_t owner;
} eg_resource_claim_t;
typedef struct {
    eg_resource_policy_t policy;
    eg_resource_claim_t claims[EG_RESOURCE_LIMIT];
    uint8_t count;
} eg_resources_t;

/* Single owner task; no actual peripheral configuration or SDK calls.
 * Initialize only an unused registry. Controller masks are explicit
 * board-approved instance allowlists (0..15); zero denies all. */
uint64_t eg_resources_gpio_policy(uint64_t silicon, uint64_t assignable,
                                  uint64_t reserved, bool verified);
void eg_resources_init(eg_resources_t *r, const eg_resource_policy_t *policy);
uint8_t eg_resources_owner(const eg_resources_t *r, eg_resource_key_t key);
/* Atomic all-or-nothing batches; same-owner claims are idempotent.
 * Duplicate keys within a batch are rejected. */
bool eg_resources_claim(eg_resources_t *r, uint8_t owner,
                        const eg_resource_key_t *keys, size_t count);
bool eg_resources_release(eg_resources_t *r, uint8_t owner,
                          const eg_resource_key_t *keys, size_t count);
/* Read-only scope retirement check; does not release physical resources. */
bool eg_resources_owner_has_claims(const eg_resources_t *r, uint8_t owner);
/* Release only after hardware has been stopped successfully. */
unsigned eg_resources_release_all(eg_resources_t *r, uint8_t owner);

#ifdef __cplusplus
}
#endif
