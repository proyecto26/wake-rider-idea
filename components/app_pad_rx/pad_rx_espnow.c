// SPDX-License-Identifier: MIT
/* ESP-NOW receiver for Virtual Joystick packets (v1, Wi-Fi channel 1).
 *
 * Threads: pad_rx_set_enabled/pad_rx_read run on the game loop; the radio
 * comes up in a one-shot low-priority task so the game never waits on it; the
 * receive callback runs in the Wi-Fi task. Shared state lives in s_rx and is
 * guarded by s_lock (a spinlock: every critical section is a few copies).
 *
 * Ownership follows the BSP's mosaico_peer_link: services that already exist
 * (NVS, netif, the default event loop, Wi-Fi) are borrowed; only what this
 * file creates is released if a later step fails. NVS is never erased. */
#include <string.h>
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "include/pad_packet.h"
#include "include/pad_rx.h"

#define PAD_CHANNEL          1
#define CONNECTED_US         250000   /* Younger packets mean "connected". */
#define RESYNC_US            500000   /* After this silence any sequence is accepted. */
#define SWITCH_US            3000000  /* Another controller may take over after this. */
#define START_TASK_STACK     4096
#define START_TASK_PRIORITY  (tskIDLE_PRIORITY + 1)

static const char *TAG = "pad_rx";
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;

static struct {
    /* Game loop only. */
    bool start_requested;
    /* Shared, under s_lock. */
    bool enabled;
    pad_rx_status_t radio;      /* OFF, STARTING, WAITING (= radio up) or NO_RADIO. */
    bool have_sender;
    uint8_t sender[ESP_NOW_ETH_ALEN];
    uint16_t sequence;
    int64_t last_us;
    int16_t x, y;
    uint16_t buttons;
    uint16_t pressed;
} s_rx;

/* Start-task bookkeeping: written only by the start task. */
static struct {
    esp_netif_t *netif;
    bool netif_owned, wifi_owned, wifi_started, espnow_started;
} s_own;

static void on_receive(const esp_now_recv_info_t *info, const uint8_t *data, int length)
{
    pad_packet_state_t pad;
    if (!info || !info->src_addr || length <= 0 ||
            pad_packet_decode(data, (size_t)length, &pad) != PAD_PACKET_OK) {
        return;
    }
    const int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&s_lock);
    const int64_t silence = now - s_rx.last_us;
    const bool same = s_rx.have_sender && memcmp(s_rx.sender, info->src_addr, ESP_NOW_ETH_ALEN) == 0;
    bool accept = s_rx.enabled;
    if (accept && s_rx.have_sender && !same && silence < SWITCH_US) {
        accept = false;                              /* Follow one controller at a time. */
    }
    if (accept && same && silence < RESYNC_US && (int16_t)(pad.sequence - s_rx.sequence) <= 0) {
        accept = false;                              /* Duplicate or late packet (wrap-safe). */
    }
    if (accept) {
        if (!same) {
            memcpy(s_rx.sender, info->src_addr, ESP_NOW_ETH_ALEN);
            s_rx.have_sender = true;
            s_rx.buttons = 0;
        }
        s_rx.pressed |= (uint16_t)(pad.buttons & ~s_rx.buttons);
        s_rx.buttons = pad.buttons;
        s_rx.x = pad.x;
        s_rx.y = pad.y;
        s_rx.sequence = pad.sequence;
        s_rx.last_us = now;
    }
    portEXIT_CRITICAL(&s_lock);
}

static void release_owned(void)
{
    if (s_own.espnow_started) {
        (void)esp_now_unregister_recv_cb();
        (void)esp_now_deinit();
        s_own.espnow_started = false;
    }
    if (s_own.wifi_started) {
        (void)esp_wifi_stop();
        s_own.wifi_started = false;
    }
    if (s_own.wifi_owned) {
        (void)esp_wifi_deinit();
        s_own.wifi_owned = false;
    }
    if (s_own.netif_owned && s_own.netif) {
        esp_netif_destroy_default_wifi(s_own.netif);
        s_own.netif_owned = false;
    }
    s_own.netif = NULL;
}

static esp_err_t start_radio(void)
{
    esp_err_t err = nvs_flash_init();          /* Wi-Fi keeps PHY calibration here. */
    if (err != ESP_OK) {
        return err;                            /* Never erase: the radio just stays off. */
    }
    err = esp_netif_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }
    s_own.netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (!s_own.netif) {
        s_own.netif = esp_netif_create_default_wifi_sta();
        if (!s_own.netif) {
            return ESP_ERR_NO_MEM;
        }
        s_own.netif_owned = true;
    }
    const wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&config);
    if (err == ESP_OK) {
        s_own.wifi_owned = true;
    } else if (err != ESP_ERR_WIFI_INIT_STATE) {
        return err;
    }
    if ((err = esp_wifi_set_storage(WIFI_STORAGE_RAM)) != ESP_OK ||
            (err = esp_wifi_set_mode(WIFI_MODE_STA)) != ESP_OK) {
        return err;
    }
    err = esp_wifi_start();
    if (err == ESP_OK) {
        s_own.wifi_started = true;
    } else if (err != ESP_ERR_WIFI_NOT_STOPPED) {
        return err;
    }
    (void)esp_wifi_set_ps(WIFI_PS_NONE);       /* Power save adds latency to every packet. */
    if ((err = esp_wifi_set_channel(PAD_CHANNEL, WIFI_SECOND_CHAN_NONE)) != ESP_OK) {
        return err;
    }
    if ((err = esp_now_init()) != ESP_OK) {
        return err;
    }
    s_own.espnow_started = true;
    return esp_now_register_recv_cb(on_receive);
}

static void start_task(void *arg)
{
    (void)arg;
    ESP_LOGI(TAG, "starting radio, internal heap free %u",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    const esp_err_t err = start_radio();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "radio unavailable: %s", esp_err_to_name(err));
        release_owned();
    } else {
        ESP_LOGI(TAG, "listening on channel %d, internal heap free %u (min %u), stack left %u",
                 PAD_CHANNEL, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)uxTaskGetStackHighWaterMark(NULL));
    }
    portENTER_CRITICAL(&s_lock);
    s_rx.radio = err == ESP_OK ? PAD_RX_WAITING : PAD_RX_NO_RADIO;
    portEXIT_CRITICAL(&s_lock);
    vTaskDelete(NULL);
}

void pad_rx_set_enabled(bool enabled)
{
    portENTER_CRITICAL(&s_lock);
    s_rx.enabled = enabled;
    if (!enabled) {
        s_rx.pressed = 0;
    }
    portEXIT_CRITICAL(&s_lock);
    if (!enabled || s_rx.start_requested) {
        return;
    }
    /* First enable: bring the radio up in the background, once per boot. */
    s_rx.start_requested = true;
    portENTER_CRITICAL(&s_lock);
    s_rx.radio = PAD_RX_STARTING;
    portEXIT_CRITICAL(&s_lock);
    if (xTaskCreate(start_task, "pad_rx_start", START_TASK_STACK, NULL, START_TASK_PRIORITY, NULL) != pdPASS) {
        ESP_LOGE(TAG, "no memory for the radio start task");
        portENTER_CRITICAL(&s_lock);
        s_rx.radio = PAD_RX_NO_RADIO;
        portEXIT_CRITICAL(&s_lock);
    }
}

pad_rx_state_t pad_rx_read(void)
{
    pad_rx_state_t out = {0};
    const int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&s_lock);
    if (!s_rx.enabled) {
        out.status = PAD_RX_OFF;
    } else if (s_rx.radio != PAD_RX_WAITING) {
        out.status = s_rx.radio;               /* STARTING or NO_RADIO. */
    } else if (s_rx.have_sender && now - s_rx.last_us < CONNECTED_US) {
        out.status = PAD_RX_CONNECTED;
        out.x = s_rx.x;
        out.y = s_rx.y;
        out.buttons = s_rx.buttons;
        out.pressed = s_rx.pressed;
    } else {
        out.status = PAD_RX_WAITING;
    }
    s_rx.pressed = 0;
    portEXIT_CRITICAL(&s_lock);
    return out;
}
