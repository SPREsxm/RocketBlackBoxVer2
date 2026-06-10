/**
 * @file wifi_task.c
 * @brief WiFi AP + TCP command server
 *
 * Protocol:
 *   LIST\n          → list flight files
 *   GET N\n         → download file N (binary stream)
 *   DEL N\n         → delete file N
 *   INFO\n          → device status
 *   CONFIG KEY VAL\n → set configuration
 */

#include "wifi_task.h"
#include "config.h"
#include "state_machine.h"
#include "storage_task.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "lwip/sockets.h"
#include "lwip/netdb.h"
#include <string.h>
#include <stdio.h>

static const char *TAG = "wifi_task";

static int g_listen_sock = -1;
static volatile int g_client_count = 0;
static volatile bool g_running = false;

/*===========================================================================
 * WiFi AP Initialization
 *===========================================================================*/

bool wifi_task_init(void) {
    esp_netif_t *ap_netif = esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    /* AP configuration */
    char ssid[32];
    snprintf(ssid, sizeof(ssid), "%s%04X", WIFI_AP_SSID_BASE, 0x0001);

    wifi_config_t wifi_cfg = {
        .ap = {
            .ssid_len = strlen(ssid),
            .channel   = 1,
            .max_connection = WIFI_AP_MAX_CLIENTS,
            .authmode  = WIFI_AUTH_OPEN,
            .pmf_cfg   = { .required = false },
        },
    };
    strcpy((char *)wifi_cfg.ap.ssid, ssid);
    strcpy((char *)wifi_cfg.ap.password, "");

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());

    /* Set static IP */
    esp_netif_ip_info_t ip_info;
    memset(&ip_info, 0, sizeof(ip_info));
    IP4_ADDR(&ip_info.ip, 192, 168, 4, 1);
    IP4_ADDR(&ip_info.gw, 192, 168, 4, 1);
    IP4_ADDR(&ip_info.netmask, 255, 255, 255, 0);
    esp_netif_dhcps_stop(ap_netif);
    esp_netif_set_ip_info(ap_netif, &ip_info);
    esp_netif_dhcps_start(ap_netif);

    ESP_LOGI(TAG, "AP started: SSID=%s IP=192.168.4.1", ssid);
    return true;
}

void wifi_task_stop(void) {
    g_running = false;
    if (g_listen_sock >= 0) {
        close(g_listen_sock);
        g_listen_sock = -1;
    }
    esp_wifi_stop();
    ESP_LOGI(TAG, "WiFi stopped");
}

bool wifi_task_has_client(void) {
    return g_client_count > 0;
}

int wifi_task_client_count(void) {
    return g_client_count;
}

/*===========================================================================
 * TCP Command Processing
 *===========================================================================*/

static void wifi_send_str(int sock, const char *str) {
    send(sock, str, strlen(str), 0);
}

static void wifi_process_command(int sock, const char *cmd) {
    char response[512];

    /* Forward declarations */
    extern uint16_t sensor_task_get_rate(void);
    extern float ui_battery_voltage(void);

    if (strncmp(cmd, "LIST", 4) == 0) {
        wifi_send_str(sock, "+OK\n");
        char filelist[1024];
        int count = storage_task_list_files(filelist, sizeof(filelist));
        if (count > 0) {
            wifi_send_str(sock, filelist);
        }
        wifi_send_str(sock, ".\n");

    } else if (strncmp(cmd, "GET ", 4) == 0) {
        int index = atoi(cmd + 4);
        /* Read header first to get file size */
        uint8_t header[RBF_HEADER_SIZE];
        size_t br = storage_task_read_file(index, header, 0, sizeof(header));
        if (br == 0) {
            wifi_send_str(sock, "-ERR\n");
            return;
        }
        rbf_header_t *hdr = (rbf_header_t *)header;
        uint32_t total = RBF_HEADER_SIZE + hdr->frame_count * RBF_FRAME_SIZE;

        char buf[64];
        snprintf(buf, sizeof(buf), "+OK %lu\n", (unsigned long)total);
        wifi_send_str(sock, buf);

        /* Stream file in chunks */
        uint8_t chunk[4096];
        size_t offset = 0;
        while (offset < total) {
            size_t to_read = (total - offset > sizeof(chunk))
                             ? sizeof(chunk) : (total - offset);
            br = storage_task_read_file(index, chunk, offset, to_read);
            if (br == 0) break;
            send(sock, chunk, br, 0);
            offset += br;
        }
        wifi_send_str(sock, "+DONE\n");

    } else if (strncmp(cmd, "DEL ", 4) == 0) {
        int index = atoi(cmd + 4);
        if (storage_task_delete_file(index)) {
            wifi_send_str(sock, "+OK\n");
        } else {
            wifi_send_str(sock, "-ERR\n");
        }

    } else if (strncmp(cmd, "INFO", 4) == 0) {
        snprintf(response, sizeof(response),
                 "+OK\n"
                 "DEVICE:" DEVICE_NAME "\n"
                 "VERSION:" DEVICE_VERSION "\n"
                 "STATUS:%s\n"
                 "RATE:%u\n"
                 "BATTERY:%.2f\n"
                 "FREE_SPACE:%llu\n",
                 state_machine_name(state_machine_get()),
                 sensor_task_get_rate(),
                 ui_battery_voltage(),
                 (unsigned long long)storage_task_free_space());
        wifi_send_str(sock, response);

    } else if (strncmp(cmd, "CONFIG RATE ", 12) == 0) {
        int rate = atoi(cmd + 12);
        extern bool sensor_task_set_rate(uint16_t);
        extern bool config_set_sample_rate(uint16_t);
        if (sensor_task_set_rate((uint16_t)rate) && config_set_sample_rate((uint16_t)rate))
            wifi_send_str(sock, "+OK\n");
        else
            wifi_send_str(sock, "-ERR Invalid rate\n");

    } else if (strncmp(cmd, "CONFIG ALT ", 11) == 0) {
        float hpa = atof(cmd + 11);
        if (config_set_alt_ref(hpa))
            wifi_send_str(sock, "+OK\n");
        else
            wifi_send_str(sock, "-ERR\n");

    } else if (strncmp(cmd, "ARM", 3) == 0) {
        if (state_is_idle())
            state_machine_post(EVENT_BTN_UP_SHORT);  /* ARM via UP short press */
        wifi_send_str(sock, state_is_idle() ? "+OK\n" : "-ERR Not idle\n");

    } else if (strncmp(cmd, "CONFIG TRIGGER ", 15) == 0) {
        if (strstr(cmd, "AUTO"))
            config_set_trigger_mode(TRIGGER_AUTO);
        else
            config_set_trigger_mode(TRIGGER_MANUAL);
        wifi_send_str(sock, "+OK\n");

    } else {
        wifi_send_str(sock, "-ERR Unknown command\n");
    }
}

/*===========================================================================
 * WiFi Task
 *===========================================================================*/

void wifi_task_func(void *arg) {
    ESP_LOGI(TAG, "Running on core %d", xPortGetCoreID());

    /* Create listening socket */
    g_listen_sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (g_listen_sock < 0) {
        ESP_LOGE(TAG, "Socket create failed");
        vTaskDelete(NULL);
        return;
    }

    int opt = 1;
    setsockopt(g_listen_sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(WIFI_AP_PORT);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    bind(g_listen_sock, (struct sockaddr *)&addr, sizeof(addr));
    listen(g_listen_sock, 1);

    g_running = true;
    ESP_LOGI(TAG, "TCP server listening on port %d", WIFI_AP_PORT);

    while (g_running) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        int client_sock = accept(g_listen_sock,
                                  (struct sockaddr *)&client_addr,
                                  &client_len);
        if (client_sock < 0) continue;

        g_client_count++;
        ESP_LOGI(TAG, "Client connected (%d total)", g_client_count);

        /* Set recv timeout */
        struct timeval tv = { .tv_sec = 5, .tv_usec = 0 };
        setsockopt(client_sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

        /* Command loop */
        char cmd_buf[256];
        while (g_running) {
            int len = recv(client_sock, cmd_buf, sizeof(cmd_buf) - 1, 0);
            if (len <= 0) break;
            cmd_buf[len] = '\0';

            /* Handle commands (each line) */
            char *line = strtok(cmd_buf, "\n");
            while (line) {
                while (*line == ' ' || *line == '\r') line++;
                if (strlen(line) > 0) {
                    wifi_process_command(client_sock, line);
                }
                line = strtok(NULL, "\n");
            }
        }

        close(client_sock);
        g_client_count--;
        ESP_LOGI(TAG, "Client disconnected (%d remaining)", g_client_count);
    }

    vTaskDelete(NULL);
}
