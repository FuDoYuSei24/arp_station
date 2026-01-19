#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "nvs_flash.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_log.h"
#include "esp_system.h"
#include "lwip/sockets.h"
#include "lwip/etharp.h"
#include "lwip/ip4_addr.h"
#include "lwip/netif.h"
#include "lwip/prot/ethernet.h"
#include "lwip/ip.h"
#include "lwip/udp.h"

#define WIFI_SSID        "RobotNet"
#define WIFI_PASS        "12345678"

#define DEVICE_ROLE 1   // 或1

#if DEVICE_ROLE == 1
    #define OWN_MAC     {0x98, 0x88, 0xe0, 0x11, 0x84, 0x28}
    #define PEER_IP_A   192
    #define PEER_IP_B   168
    #define PEER_IP_C   4
    #define PEER_IP_D   3
    #define PEER_MAC    {0x98, 0x88, 0xe0, 0x11, 0xf7, 0xd8}
#elif DEVICE_ROLE == 2
    #define OWN_MAC     {0x98, 0x88, 0xe0, 0x11, 0xf7, 0xd8}
    #define PEER_IP_A   192
    #define PEER_IP_B   168
    #define PEER_IP_C   4
    #define PEER_IP_D   2
    #define PEER_MAC    {0x98, 0x88, 0xe0, 0x11, 0x84, 0x28}
#endif

static const char *TAG = "STATION";
static esp_netif_t *sta_netif = NULL;
static EventGroupHandle_t s_wifi_event_group;
const int WIFI_CONNECTED_BIT = BIT0;

static ip4_addr_t s_local_ip;
static ip4_addr_t s_peer_ip;
static struct eth_addr s_peer_mac = { .addr = PEER_MAC };
static uint8_t s_local_mac_addr[6];

// ================== 注意：etharp_output 是库函数，无法直接挂钩 ==================
// ESP-IDF 的 lwIP 不允许直接修改 etharp_output 函数指针
// 我们使用静态 ARP 表来替代

void setup_static_arp(void)
{
    ESP_LOGI(TAG, "设置静态ARP条目...");
    
    // 先尝试移除旧条目
    etharp_remove_static_entry(&s_peer_ip);
    
    // 添加静态ARP条目
    err_t err = etharp_add_static_entry(&s_peer_ip, &s_peer_mac);
    if (err == ERR_OK) {
        ESP_LOGI(TAG, "静态ARP添加成功");
    } else {
        ESP_LOGW(TAG, "静态ARP添加失败 (err=%d)", err);
    }
}

// ================== 简化的ARP维护 ==================
void maintain_arp_cache(void *pvParameters)
{
    vTaskDelay(pdMS_TO_TICKS(5000));  // 等待网络稳定
    
    ESP_LOGI(TAG, "ARP维护任务开始");
    
    while (1) {
        // 每30秒维护一次ARP缓存
        vTaskDelay(pdMS_TO_TICKS(30000));
        
        // 重新添加静态ARP条目以确保其有效
        etharp_remove_static_entry(&s_peer_ip);
        err_t err = etharp_add_static_entry(&s_peer_ip, &s_peer_mac);
        
        if (err == ERR_OK) {
            ESP_LOGD(TAG, "ARP缓存维护成功");
        } else {
            ESP_LOGW(TAG, "ARP缓存维护失败 (err=%d)", err);
        }
    }
}

// ================== UDP发送 ==================
void send_test_packet(void)
{
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) {
        ESP_LOGE(TAG, "Socket创建失败");
        return;
    }
    
    struct sockaddr_in dest_addr = {
        .sin_family = AF_INET,
        .sin_port = htons(12345),
        .sin_addr.s_addr = s_peer_ip.addr
    };
    
    char msg[64];
    snprintf(msg, sizeof(msg), "Device %d to %d at %lu", 
             DEVICE_ROLE, DEVICE_ROLE == 1 ? 2 : 1, 
             (unsigned long)(xTaskGetTickCount() * portTICK_PERIOD_MS / 1000));
    
    // 设置发送超时
    struct timeval tv = {.tv_sec = 1, .tv_usec = 0};
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    
    int err = sendto(sock, msg, strlen(msg), 0, 
                     (struct sockaddr *)&dest_addr, sizeof(dest_addr));
    
    if (err < 0) {
        ESP_LOGE(TAG, "发送失败 (errno=%d)", errno);
    } else {
        ESP_LOGI(TAG, "发送成功: %s", msg);
    }
    
    close(sock);
}

// ================== Wi-Fi初始化 ==================
static void wifi_event_handler(void* arg, esp_event_base_t event_base,
                                int32_t event_id, void* event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        ESP_LOGW(TAG, "WiFi断开，重连中...");
        esp_wifi_connect();
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        s_local_ip.addr = event->ip_info.ip.addr;
        ESP_LOGI(TAG, "获得IP: " IPSTR, IP2STR(&s_local_ip));
        
        // 获取本地MAC地址
        esp_wifi_get_mac(WIFI_IF_STA, s_local_mac_addr);
        ESP_LOGI(TAG, "本地MAC: %02x:%02x:%02x:%02x:%02x:%02x",
                s_local_mac_addr[0], s_local_mac_addr[1], s_local_mac_addr[2],
                s_local_mac_addr[3], s_local_mac_addr[4], s_local_mac_addr[5]);
        
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

void wifi_init_sta(void)
{
    s_wifi_event_group = xEventGroupCreate();
    
    sta_netif = esp_netif_create_default_wifi_sta();
    assert(sta_netif);
    
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
                                                        ESP_EVENT_ANY_ID,
                                                        &wifi_event_handler,
                                                        NULL,
                                                        NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT,
                                                        IP_EVENT_STA_GOT_IP,
                                                        &wifi_event_handler,
                                                        NULL,
                                                        NULL));
    
    wifi_config_t wifi_config = {
        .sta = {
            .ssid = WIFI_SSID,
            .password = WIFI_PASS,
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
        },
    };
    
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    ESP_ERROR_CHECK(esp_wifi_start());
    
    ESP_LOGI(TAG, "等待WiFi连接...");
    xEventGroupWaitBits(s_wifi_event_group, WIFI_CONNECTED_BIT, 
                       pdFALSE, pdTRUE, portMAX_DELAY);
}

// ================== 主函数 ==================
void app_main(void)
{
    ESP_LOGI(TAG, "========== 设备 %d 启动 ==========", DEVICE_ROLE);
    
    // 初始化对端IP
    IP4_ADDR(&s_peer_ip, PEER_IP_A, PEER_IP_B, PEER_IP_C, PEER_IP_D);
    
    ESP_LOGI(TAG, "配置信息:");
    ESP_LOGI(TAG, "  对端IP: " IPSTR, IP2STR(&s_peer_ip));
    ESP_LOGI(TAG, "  对端MAC: %02x:%02x:%02x:%02x:%02x:%02x",
            s_peer_mac.addr[0], s_peer_mac.addr[1], s_peer_mac.addr[2],
            s_peer_mac.addr[3], s_peer_mac.addr[4], s_peer_mac.addr[5]);
    
    // NVS初始化
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NEW_VERSION_FOUND || ret == ESP_ERR_NVS_NO_FREE_PAGES) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
    
    // 网络初始化
    esp_netif_init();
    esp_event_loop_create_default();
    
    // 连接WiFi
    wifi_init_sta();
    
    // 等待网络完全稳定
    ESP_LOGI(TAG, "等待网络稳定...");
    vTaskDelay(pdMS_TO_TICKS(5000));
    
    // 设置静态ARP条目
    setup_static_arp();
    
    // 创建ARP维护任务
    xTaskCreate(maintain_arp_cache, "arp_maintain", 4096, NULL, 5, NULL);
    
    // 发送初始测试包
    ESP_LOGI(TAG, "发送初始测试包...");
    for (int i = 0; i < 5; i++) {
        send_test_packet();
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    
    ESP_LOGI(TAG, "ARP已配置，开始正式通信");
    
    // 主通信循环
    int packet_counter = 0;
    uint32_t start_time = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS / 1000);
    
    while (1) {
        send_test_packet();
        packet_counter++;
        
        // 每10个包报告一次
        if (packet_counter % 10 == 0) {
            uint32_t current_time = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS / 1000);
            uint32_t elapsed = current_time - start_time;
            ESP_LOGI(TAG, "已发送 %d 个包，运行时间: %lu 秒", packet_counter, (unsigned long)elapsed);
        }
        
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}