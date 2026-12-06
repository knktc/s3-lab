#include <cstdio>
#include <cstring>
#include <string>

#include <esp_err.h>
#include <esp_event.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <nvs_flash.h>

#include <ssid_manager.h>
#include <wifi_manager.h>

#include "car_drive.h"
#include "st7789_display.h"
#include "web_server.h"
#include "xbox_controller.h"

static const char *TAG = "s3_lab";

struct WifiUiMessage {
    WifiEvent event;
    char data[64];
};

static QueueHandle_t s_ui_queue = nullptr;

static std::string GetStaIpString()
{
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (!netif) {
        return "";
    }
    esp_netif_ip_info_t ip_info = {};
    if (esp_netif_get_ip_info(netif, &ip_info) != ESP_OK) {
        return "";
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), IPSTR, IP2STR(&ip_info.ip));
    return std::string(buf);
}

static std::string GetStaSsidString()
{
    wifi_ap_record_t ap_info = {};
    if (esp_wifi_sta_get_ap_info(&ap_info) != ESP_OK) {
        return "";
    }
    return std::string(reinterpret_cast<const char *>(ap_info.ssid));
}

static void UiEventTask(void *arg)
{
    WifiUiMessage msg = {};
    auto &disp = St7789Display::GetInstance();

    while (xQueueReceive(s_ui_queue, &msg, portMAX_DELAY) == pdTRUE) {
        std::string data(msg.data);
        switch (msg.event) {
            case WifiEvent::Scanning:
                ESP_LOGI(TAG, "正在扫描 Wi-Fi...");
                disp.ShowStatusScreen("Wi-Fi", "Scanning...", "", 0xFFE0);
                break;
            case WifiEvent::Connecting:
                ESP_LOGI(TAG, "正在连接 Wi-Fi...");
                disp.ShowStatusScreen("Wi-Fi", "Connecting...", data, 0xFFE0);
                break;
            case WifiEvent::Connected: {
                std::string ip = GetStaIpString();
                std::string ssid = GetStaSsidString();
                std::string url = ip.empty() ? "Ready" : ("http://" + ip);
                std::string ssid_line = ssid.empty() ? "Wi-Fi Ready" : ("SSID: " + ssid);
                ESP_LOGI(TAG, "Wi-Fi 已连接 (%s)，Web 调试台地址: %s", ssid.c_str(), url.c_str());
                WebServer::GetInstance().Start();
                disp.ShowStatusScreen("CONNECTED", ssid_line, url, 0x07E0);
                break;
            }
            case WifiEvent::Disconnected:
                ESP_LOGW(TAG, "Wi-Fi 已断开: %s", data.c_str());
                disp.ShowStatusScreen("Wi-Fi", "Disconnected", data, 0xF800);
                break;
            case WifiEvent::ConfigModeEnter:
                ESP_LOGI(TAG, "已进入配网模式，请连接热点并访问 http://192.168.4.1");
                disp.ShowStatusScreen("CONFIG", "Join S3-Lab AP", "192.168.4.1", 0x07FF);
                break;
            case WifiEvent::ConfigModeExit:
                ESP_LOGI(TAG, "已退出配网模式");
                break;
        }
    }
}

extern "C" void app_main(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    CarDrive::GetInstance().Init();

    auto &display = St7789Display::GetInstance();
    if (display.Init() == ESP_OK) {
        display.ShowStatusScreen("S3-LAB", "ST7789 Ready", "Starting Wi-Fi/BLE...", 0x38BF);
    }

    XboxController::GetInstance().Init();

    s_ui_queue = xQueueCreate(8, sizeof(WifiUiMessage));
    xTaskCreate(UiEventTask, "ui_evt", 6144, nullptr, 5, nullptr);

    auto &wifi_manager = WifiManager::GetInstance();
    WifiManagerConfig config;
    config.ssid_prefix = "S3-Lab";
    config.language = "zh-CN";
    wifi_manager.Initialize(config);

    wifi_manager.SetEventCallback([](WifiEvent event, const std::string &data) {
        if (!s_ui_queue) {
            return;
        }
        WifiUiMessage msg = {};
        msg.event = event;
        std::strncpy(msg.data, data.c_str(), sizeof(msg.data) - 1);
        xQueueSend(s_ui_queue, &msg, 0);
    });

    auto &ssid_list = SsidManager::GetInstance().GetSsidList();
    if (ssid_list.empty()) {
        ESP_LOGI(TAG, "未检测到已保存的 Wi-Fi 凭据，启动配网热点");
        wifi_manager.StartConfigAp();
    } else {
        ESP_LOGI(TAG, "检测到已保存的 Wi-Fi 凭据，开始连接");
        wifi_manager.StartStation();
    }
}
