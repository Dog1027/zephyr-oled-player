/*
 * RC touch keys: each key is SEND --[1 MΩ]--+-- SENSE, with the electrode on
 * SENSE. A reading is the time for SENSE to follow SEND up and then down,
 * summed over CONFIG_APP_TOUCH_SAMPLES cycles; a finger adds capacitance and
 * makes it longer. A background thread scans every CONFIG_APP_TOUCH_SCAN_PERIOD_MS
 * and feeds the readings through touch_filter.
 */
#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/time_units.h>

#include "touch_filter.h"
#include "touch_rc.h"

LOG_MODULE_REGISTER(touch_rc, LOG_LEVEL_INF);

BUILD_ASSERT(CONFIG_APP_TOUCH_RELEASE_PCT < CONFIG_APP_TOUCH_PRESS_PCT,
             "release threshold must be below the press threshold");

#define USER_NODE DT_PATH(zephyr_user)

/* Longest a single edge may take before the key is considered miswired. */
#define EDGE_TIMEOUT_US 1000
/* Readings averaged for the initial baseline (keys must not be touched at boot). */
#define CALIB_READINGS 32
/* Raw log interval in scans when CONFIG_APP_TOUCH_LOG_RAW=y. */
#define LOG_EVERY_SCANS (200 / CONFIG_APP_TOUCH_SCAN_PERIOD_MS)

struct key_pins {
    struct gpio_dt_spec send;
    struct gpio_dt_spec sense;
};

struct key_state {
    struct touch_filter filter;
    uint32_t raw;
    int64_t pressed_since;
    bool faulty;
};

static const struct key_pins pins[TOUCH_KEY_COUNT] = {
    [TOUCH_KEY_A] = {
        .send = GPIO_DT_SPEC_GET(USER_NODE, touch_fwd_send_gpios),
        .sense = GPIO_DT_SPEC_GET(USER_NODE, touch_fwd_sense_gpios),
    },
    [TOUCH_KEY_B] = {
        .send = GPIO_DT_SPEC_GET(USER_NODE, touch_rev_send_gpios),
        .sense = GPIO_DT_SPEC_GET(USER_NODE, touch_rev_sense_gpios),
    },
};

static const char key_name[TOUCH_KEY_COUNT] = { 'A', 'B' };

static const struct touch_filter_cfg filter_cfg = {
    .press_pct = CONFIG_APP_TOUCH_PRESS_PCT,
    .release_pct = CONFIG_APP_TOUCH_RELEASE_PCT,
    .debounce = CONFIG_APP_TOUCH_DEBOUNCE,
};

static struct key_state keys[TOUCH_KEY_COUNT];
static atomic_t pressed_bits;

/*
 * Time (hw cycles) for SENSE to reach `level` after SEND switches to `level`.
 * SEND must already be at !level. SENSE is first forced to !level so every
 * edge starts from a full swing, then released to float on the RC node.
 */
static uint32_t measure_edge(const struct key_pins *k, int level, uint32_t timeout_cyc)
{
    unsigned int irq_key;
    uint32_t start, elapsed;
    uint32_t polls = 0;

    gpio_pin_configure_dt(&k->sense, level ? GPIO_OUTPUT_INACTIVE : GPIO_OUTPUT_ACTIVE);
    gpio_pin_configure_dt(&k->sense, GPIO_INPUT);

    irq_key = irq_lock();
    start = k_cycle_get_32();
    gpio_pin_set_dt(&k->send, level);
    while (gpio_pin_get_dt(&k->sense) != level) {
        /* Reading the cycle counter is slow; check the timeout only now and then. */
        if ((++polls % 64U) == 0U && k_cycle_get_32() - start > timeout_cyc) {
            break;
        }
    }
    elapsed = k_cycle_get_32() - start;
    irq_unlock(irq_key);

    return elapsed;
}

/* One reading: rise + fall time summed over CONFIG_APP_TOUCH_SAMPLES cycles. Leaves SEND low. */
static int read_key(const struct key_pins *k, uint32_t *raw)
{
    const uint32_t timeout_cyc = k_us_to_cyc_ceil32(EDGE_TIMEOUT_US);
    uint32_t sum = 0;

    for (int i = 0; i < CONFIG_APP_TOUCH_SAMPLES; i++) {
        uint32_t rise = measure_edge(k, 1, timeout_cyc);
        uint32_t fall = measure_edge(k, 0, timeout_cyc);

        if (rise > timeout_cyc || fall > timeout_cyc) {
            gpio_pin_set_dt(&k->send, 0);
            return -ETIMEDOUT;
        }
        sum += rise + fall;
    }

    *raw = sum;
    return 0;
}

static void set_pressed(enum touch_key key, bool pressed)
{
    if (pressed) {
        atomic_set_bit(&pressed_bits, key);
    } else {
        atomic_clear_bit(&pressed_bits, key);
    }
}

static void mark_faulty(enum touch_key key)
{
    keys[key].faulty = true;
    set_pressed(key, false);
    LOG_ERR("Key %c: SENSE (GPIO%u) does not follow SEND (GPIO%u), check the wiring; key disabled",
            key_name[key], pins[key].sense.pin, pins[key].send.pin);
}

static void scan_key(enum touch_key key)
{
    struct key_state *ks = &keys[key];
    bool was_pressed = ks->filter.pressed;
    bool pressed;

    if (ks->faulty) {
        return;
    }

    if (read_key(&pins[key], &ks->raw) < 0) {
        mark_faulty(key);
        return;
    }

    pressed = touch_filter_update(&ks->filter, &filter_cfg, ks->raw);

    if (pressed && !was_pressed) {
        ks->pressed_since = k_uptime_get();
    } else if (pressed && CONFIG_APP_TOUCH_STUCK_MS > 0 &&
               k_uptime_get() - ks->pressed_since > CONFIG_APP_TOUCH_STUCK_MS) {
        /* Held far longer than any real touch: assume drift and recalibrate. */
        LOG_WRN("Key %c pressed for over %d ms, recalibrating (raw %u)", key_name[key],
                CONFIG_APP_TOUCH_STUCK_MS, ks->raw);
        touch_filter_init(&ks->filter, ks->raw);
        pressed = false;
    }

    if (pressed != was_pressed) {
        LOG_DBG("Key %c %s (raw %u, baseline %u)", key_name[key], pressed ? "down" : "up",
                ks->raw, touch_filter_baseline(&ks->filter));
    }
    set_pressed(key, pressed);
}

static void log_raw(void)
{
    char line[2][48];

    for (int key = 0; key < TOUCH_KEY_COUNT; key++) {
        const struct key_state *ks = &keys[key];
        uint32_t base = touch_filter_baseline(&ks->filter);

        if (ks->faulty) {
            snprintk(line[key], sizeof(line[key]), "%c: faulty", key_name[key]);
            continue;
        }
        snprintk(line[key], sizeof(line[key]), "%c raw %5u base %5u %+4d%% %s", key_name[key],
                 ks->raw, base, base ? (int)(((int64_t)ks->raw - base) * 100 / base) : 0,
                 ks->filter.pressed ? "DOWN" : "up");
    }
    LOG_INF("%s | %s", line[0], line[1]);
}

static void touch_thread(void *p1, void *p2, void *p3)
{
    uint32_t scans = 0;

    ARG_UNUSED(p1);
    ARG_UNUSED(p2);
    ARG_UNUSED(p3);

    while (true) {
        for (int key = 0; key < TOUCH_KEY_COUNT; key++) {
            scan_key(key);
        }

        if (IS_ENABLED(CONFIG_APP_TOUCH_LOG_RAW) && ++scans % LOG_EVERY_SCANS == 0) {
            log_raw();
        }

        k_msleep(CONFIG_APP_TOUCH_SCAN_PERIOD_MS);
    }
}

/* Lower priority than main so a scan never delays a frame. */
K_THREAD_DEFINE(touch_tid, 1536, touch_thread, NULL, NULL, NULL, 5, 0, SYS_FOREVER_MS);

static int calibrate(enum touch_key key)
{
    uint64_t sum = 0;
    uint32_t raw;

    for (int i = 0; i < CALIB_READINGS; i++) {
        if (read_key(&pins[key], &raw) < 0) {
            return -ETIMEDOUT;
        }
        sum += raw;
        k_msleep(1);
    }

    touch_filter_init(&keys[key].filter, (uint32_t)(sum / CALIB_READINGS));
    return 0;
}

int touch_rc_init(void)
{
    int working = 0;

    for (int key = 0; key < TOUCH_KEY_COUNT; key++) {
        const struct key_pins *k = &pins[key];
        int ret;

        if (!gpio_is_ready_dt(&k->send) || !gpio_is_ready_dt(&k->sense)) {
            return -ENODEV;
        }

        ret = gpio_pin_configure_dt(&k->send, GPIO_OUTPUT_INACTIVE);
        if (ret == 0) {
            ret = gpio_pin_configure_dt(&k->sense, GPIO_INPUT);
        }
        if (ret < 0) {
            return ret;
        }
    }

    for (int key = 0; key < TOUCH_KEY_COUNT; key++) {
        if (calibrate(key) < 0) {
            mark_faulty(key);
            continue;
        }
        working++;
        LOG_INF("Key %c: SEND GPIO%u, SENSE GPIO%u, baseline %u", key_name[key],
                pins[key].send.pin, pins[key].sense.pin, touch_filter_baseline(&keys[key].filter));
    }

    if (working == 0) {
        return -EIO;
    }

    k_thread_start(touch_tid);
    return 0;
}

bool touch_rc_is_pressed(enum touch_key key)
{
    return key < TOUCH_KEY_COUNT && atomic_test_bit(&pressed_bits, key);
}
