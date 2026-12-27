#pragma once
#include "eg_driver.h"
#include "driver/spi_master.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EG_SPI_MAX_TRANSFER 64u /* native non-DMA FIFO ceiling on S3/P4 */
#define EG_SPI_MAX_TIMEOUT_MS 1000u

/* Caller-owned, initially zeroed. Keep objects and all their implementation
 * storage alive until successful close; never copy/move/reinitialize a live
 * object, even after timeout. SDK fields are private implementation state.
 * Use internal RAM for the bus object (SDK interrupt accesses the transaction).
 * All calls belong to the single resource-owner task. */
typedef struct {
    eg_driver_t driver;
    spi_transaction_t descriptor;
    uint32_t tx_words[EG_SPI_MAX_TRANSFER / sizeof(uint32_t)];
    uint32_t rx_words[EG_SPI_MAX_TRANSFER / sizeof(uint32_t)];
    bool installed, pending;
} eg_spi_bus_t;

typedef struct {
    eg_driver_t driver;
    spi_device_handle_t native;
    bool registration_attempted;
} eg_spi_device_t;

/* Open an explicitly declared general-purpose SPI interface. No DMA,
 * automatic activation, raw pin access, or background ESPGeneric task. */
esp_err_t eg_spi_bus_open(eg_spi_bus_t *bus, eg_resources_t *resources,
                          uint8_t owner, const char *interface_id);
esp_err_t eg_spi_bus_close(eg_spi_bus_t *bus);

/* Each device owns its declared chip select and uses its board clock, mode
 * and CS polarity; native hardware handles CS during the transfer.
 * driver_id must match the board device (use "spi" for generic transport). */
esp_err_t eg_spi_device_open(eg_spi_device_t *device, eg_spi_bus_t *bus,
                             uint8_t owner, const char *device_id, const char *driver_id);
esp_err_t eg_spi_device_close(eg_spi_device_t *device);

/* One synchronous, single-line transaction of 1..64 bytes. Both buffers
 * may be present for full duplex, or one may be NULL for read/write only.
 * Read-only clocks send zero dummy bytes if MOSI is wired. Reject absent
 * required data signals. Read buffer changes only on successful completion.
 * The caller need not preserve its buffers after timeout: the native SDK
 * only references persistent bus storage. No implicit retry or splitting.
 * Timeout 1..1000 ms, rounded to at least one SDK tick; not a hard deadline.
 * A result wait timeout retains the guard and blocks all further traffic
 * and device teardown until the same device explicitly drains completion. */
esp_err_t eg_spi_transfer(eg_spi_device_t *device, const uint8_t *tx,
                          uint8_t *rx, size_t bytes, unsigned timeout_ms);

/* Reap a pending timed-out transfer (discard result without retransmitting).
 * Only the original device can drain. If still timed out, retain all state.
 * Unexpected completion failure quarantines the bus and retains ownership. */
esp_err_t eg_spi_drain(eg_spi_device_t *device, unsigned timeout_ms);

#ifdef __cplusplus
}
#endif
