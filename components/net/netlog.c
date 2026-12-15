/* Connection event log: the last few Wi-Fi and MQTT drops and reconnects, kept in RAM for the Diagnostics page.
   The firmware logs these to USB serial too, but that is out of reach once the controller is mounted. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "net.h"

#define NETLOG_LEN  24

static net_log_entry_t s_log[NETLOG_LEN];
static uint32_t s_total;            /* entries ever written; s_log[s_total % NETLOG_LEN] is the next slot */
static uint32_t s_drops[2];         /* NET_LOG_WIFI, NET_LOG_MQTT */
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

void net_log_event(net_log_kind_t kind, bool drop, int8_t rssi, const char *fmt, ...)
{
    net_log_entry_t e = {
        .uptime_ms = (uint32_t)(esp_timer_get_time() / 1000),
        .kind = kind,
        .drop = drop,
        .rssi = rssi,
        .heap_free = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
    };
    if (rssi == NET_LOG_RSSI_NOW) {
        wifi_ap_record_t ap;
        e.rssi = esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? ap.rssi : 0;
    }
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(e.text, sizeof(e.text), fmt, ap);
    va_end(ap);
    portENTER_CRITICAL(&s_mux);
    s_log[s_total % NETLOG_LEN] = e;
    s_total++;
    if (drop && kind <= NET_LOG_MQTT) {
        s_drops[kind]++;
    }
    portEXIT_CRITICAL(&s_mux);
}

int net_log_get(net_log_entry_t *out, int max, uint32_t *wifi_drops, uint32_t *mqtt_drops)
{
    portENTER_CRITICAL(&s_mux);
    uint32_t have = s_total < NETLOG_LEN ? s_total : NETLOG_LEN;
    int n = (int)have < max ? (int)have : max;
    for (int i = 0; i < n; i++) {   /* the newest n, oldest first */
        out[i] = s_log[(s_total - n + i) % NETLOG_LEN];
    }
    if (wifi_drops) {
        *wifi_drops = s_drops[NET_LOG_WIFI];
    }
    if (mqtt_drops) {
        *mqtt_drops = s_drops[NET_LOG_MQTT];
    }
    portEXIT_CRITICAL(&s_mux);
    return n;
}
