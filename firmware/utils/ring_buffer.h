/**
 * @file ring_buffer.h
 * @brief Lock-free single-producer single-consumer ring buffer
 *
 * Optimized for ESP32-S3 sensor → storage data pipeline.
 * Producer: sensor_task (Core 0), Consumer: storage_task (Core 1)
 */

#ifndef RING_BUFFER_H
#define RING_BUFFER_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t *buffer;
    size_t   item_size;
    size_t   capacity;
    volatile size_t head;   /* Producer index */
    volatile size_t tail;   /* Consumer index */
} ring_buffer_t;

/**
 * @brief Initialize a ring buffer
 * @param rb    Pointer to ring_buffer_t
 * @param buf   Pre-allocated memory buffer
 * @param item_size Size of each element
 * @param capacity  Max number of elements (must be power of 2)
 */
static inline void ring_buffer_init(ring_buffer_t *rb, void *buf,
                                     size_t item_size, size_t capacity) {
    rb->buffer = (uint8_t *)buf;
    rb->item_size = item_size;
    rb->capacity = capacity;
    rb->head = 0;
    rb->tail = 0;
}

static inline bool ring_buffer_is_empty(const ring_buffer_t *rb) {
    return rb->head == rb->tail;
}

static inline bool ring_buffer_is_full(const ring_buffer_t *rb) {
    return ((rb->head + 1) & (rb->capacity - 1)) == rb->tail;
}

static inline size_t ring_buffer_count(const ring_buffer_t *rb) {
    return (rb->head - rb->tail) & (rb->capacity - 1);
}

static inline size_t ring_buffer_free(const ring_buffer_t *rb) {
    return rb->capacity - 1 - ring_buffer_count(rb);
}

/**
 * @brief Push one item (caller must check !full first)
 * @return true on success
 */
static inline bool ring_buffer_push(ring_buffer_t *rb, const void *item) {
    if (ring_buffer_is_full(rb)) return false;
    size_t offset = rb->head * rb->item_size;
    memcpy(rb->buffer + offset, item, rb->item_size);
    rb->head = (rb->head + 1) & (rb->capacity - 1);
    return true;
}

/**
 * @brief Pop one item (caller must check !empty first)
 * @return true on success
 */
static inline bool ring_buffer_pop(ring_buffer_t *rb, void *item) {
    if (ring_buffer_is_empty(rb)) return false;
    size_t offset = rb->tail * rb->item_size;
    memcpy(item, rb->buffer + offset, rb->item_size);
    rb->tail = (rb->tail + 1) & (rb->capacity - 1);
    return true;
}

/**
 * @brief Pop multiple items in one call (batch read)
 * @param items Destination array
 * @param count Number of items to pop
 * @return Actual number of items popped
 */
static inline size_t ring_buffer_pop_batch(ring_buffer_t *rb, void *items,
                                            size_t count) {
    size_t available = ring_buffer_count(rb);
    if (count > available) count = available;
    if (count == 0) return 0;

    uint8_t *dst = (uint8_t *)items;
    for (size_t i = 0; i < count; i++) {
        size_t offset = rb->tail * rb->item_size;
        memcpy(dst + i * rb->item_size, rb->buffer + offset, rb->item_size);
        rb->tail = (rb->tail + 1) & (rb->capacity - 1);
    }
    return count;
}

/**
 * @brief Peek without removing
 */
static inline bool ring_buffer_peek(const ring_buffer_t *rb, void *item) {
    if (ring_buffer_is_empty(rb)) return false;
    size_t offset = rb->tail * rb->item_size;
    memcpy(item, rb->buffer + offset, rb->item_size);
    return true;
}

#ifdef __cplusplus
}
#endif

#endif /* RING_BUFFER_H */
