#include "web_server.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

#include <cJSON.h>
#include <esp_heap_caps.h>
#include <esp_http_server.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_wifi.h>

#include "car_drive.h"
#include "st7789_display.h"
#include "web_ui.h"
#include "xbox_controller.h"

static const char *TAG = "web_srv";

static std::string GetStaSsidString()
{
    wifi_ap_record_t ap_info = {};
    if (esp_wifi_sta_get_ap_info(&ap_info) != ESP_OK) {
        return "";
    }
    return std::string(reinterpret_cast<const char *>(ap_info.ssid));
}

static esp_err_t handle_index(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, INDEX_HTML, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t handle_status(httpd_req_t *req)
{
    DisplayState st = St7789Display::GetInstance().GetState();
    std::string ssid = GetStaSsidString();
    cJSON *root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "width", st.width);
    cJSON_AddNumberToObject(root, "height", st.height);
    cJSON_AddNumberToObject(root, "brightness", st.brightness);
    cJSON_AddNumberToObject(root, "rotation", st.rotation);
    cJSON_AddBoolToObject(root, "invert", st.invert);
    cJSON_AddBoolToObject(root, "power_on", st.power_on);
    cJSON_AddNumberToObject(root, "free_heap", esp_get_free_heap_size());
    cJSON_AddStringToObject(root, "ssid", ssid.c_str());

    CarState car = CarDrive::GetInstance().GetState();
    cJSON *car_obj = cJSON_CreateObject();
    cJSON_AddStringToObject(car_obj, "action", car.action.c_str());
    cJSON_AddNumberToObject(car_obj, "speed", car.speed);
    cJSON_AddBoolToObject(car_obj, "enabled", car.enabled);
    cJSON_AddNumberToObject(car_obj, "fl", car.fl);
    cJSON_AddNumberToObject(car_obj, "fr", car.fr);
    cJSON_AddNumberToObject(car_obj, "rl", car.rl);
    cJSON_AddNumberToObject(car_obj, "rr", car.rr);
    cJSON_AddItemToObject(root, "car", car_obj);

    XboxState xb = XboxController::GetInstance().GetState();
    cJSON *xb_obj = cJSON_CreateObject();
    cJSON_AddBoolToObject(xb_obj, "connected", xb.connected);
    cJSON_AddBoolToObject(xb_obj, "scanning", xb.scanning);
    cJSON_AddStringToObject(xb_obj, "name", xb.device_name.c_str());
    cJSON_AddItemToObject(root, "xbox", xb_obj);

    char *json = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!json) {
        return httpd_resp_send_500(req);
    }
    httpd_resp_set_type(req, "application/json");
    esp_err_t err = httpd_resp_send(req, json, HTTPD_RESP_USE_STRLEN);
    cJSON_free(json);
    return err;
}

static esp_err_t handle_control(httpd_req_t *req)
{
    if (req->content_len <= 0 || req->content_len > 1024) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "invalid body size");
        return ESP_FAIL;
    }

    std::string body(req->content_len, '\0');
    int received = 0;
    while (received < req->content_len) {
        int r = httpd_req_recv(req, &body[received], req->content_len - received);
        if (r <= 0) {
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "recv failed");
            return ESP_FAIL;
        }
        received += r;
    }

    cJSON *root = cJSON_Parse(body.c_str());
    if (!root) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "invalid json");
        return ESP_FAIL;
    }

    cJSON *action_item = cJSON_GetObjectItem(root, "action");
    if (!cJSON_IsString(action_item)) {
        cJSON_Delete(root);
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "missing action");
        return ESP_FAIL;
    }

    std::string action = action_item->valuestring;
    auto &disp = St7789Display::GetInstance();

    if (action == "clear") {
        disp.FillColor(0x0000);
    } else if (action == "home") {
        std::string url = "Ready";
        esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
        esp_netif_ip_info_t ip_info = {};
        if (netif && esp_netif_get_ip_info(netif, &ip_info) == ESP_OK) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "http://" IPSTR, IP2STR(&ip_info.ip));
            url = buf;
        }
        std::string ssid = GetStaSsidString();
        std::string ssid_line = ssid.empty() ? "Wi-Fi Ready" : ("SSID: " + ssid);
        disp.ShowStatusScreen("CONNECTED", ssid_line, url, 0x07E0);
    } else if (action == "fill") {
        cJSON *c = cJSON_GetObjectItem(root, "color");
        uint16_t color = cJSON_IsString(c) ? St7789Display::ParseHexColor(c->valuestring) : 0x0000;
        disp.FillColor(color);
    } else if (action == "pattern") {
        cJSON *n = cJSON_GetObjectItem(root, "name");
        std::string name = cJSON_IsString(n) ? n->valuestring : "bars";
        if (name == "grid") {
            disp.DrawTestPattern(TestPattern::Grid);
        } else if (name == "checker") {
            disp.DrawTestPattern(TestPattern::Checkerboard);
        } else if (name == "gradient") {
            disp.DrawTestPattern(TestPattern::Gradient);
        } else if (name == "border") {
            disp.DrawTestPattern(TestPattern::Border);
        } else {
            disp.DrawTestPattern(TestPattern::ColorBars);
        }
    } else if (action == "backlight") {
        cJSON *v = cJSON_GetObjectItem(root, "value");
        if (cJSON_IsNumber(v)) {
            int val = std::max(0, std::min(100, v->valueint));
            disp.SetBacklight(static_cast<uint8_t>(val));
        }
    } else if (action == "power") {
        cJSON *v = cJSON_GetObjectItem(root, "value");
        if (cJSON_IsBool(v)) {
            disp.SetPower(cJSON_IsTrue(v));
        }
    } else if (action == "invert") {
        cJSON *v = cJSON_GetObjectItem(root, "value");
        if (cJSON_IsBool(v)) {
            disp.SetInvert(cJSON_IsTrue(v));
        }
    } else if (action == "rotation") {
        cJSON *v = cJSON_GetObjectItem(root, "value");
        if (cJSON_IsNumber(v)) {
            int rot = ((v->valueint % 4) + 4) % 4;
            disp.SetRotation(static_cast<uint8_t>(rot));
            DisplayState st = disp.GetState();
            disp.ShowStatusScreen("ROTATION",
                                  std::to_string(rot * 90) + " deg",
                                  std::to_string(st.width) + " x " + std::to_string(st.height),
                                  0x38BF);
        }
    } else if (action == "text") {
        cJSON *t = cJSON_GetObjectItem(root, "text");
        cJSON *x = cJSON_GetObjectItem(root, "x");
        cJSON *y = cJSON_GetObjectItem(root, "y");
        cJSON *s = cJSON_GetObjectItem(root, "scale");
        cJSON *fg = cJSON_GetObjectItem(root, "fg");
        cJSON *bg = cJSON_GetObjectItem(root, "bg");
        std::string text = cJSON_IsString(t) ? t->valuestring : "";
        int px = cJSON_IsNumber(x) ? x->valueint : 16;
        int py = cJSON_IsNumber(y) ? y->valueint : 40;
        uint8_t scale = cJSON_IsNumber(s) ? static_cast<uint8_t>(s->valueint) : 2;
        uint16_t fg_c = cJSON_IsString(fg) ? St7789Display::ParseHexColor(fg->valuestring, 0xFFFF) : 0xFFFF;
        uint16_t bg_c = cJSON_IsString(bg) ? St7789Display::ParseHexColor(bg->valuestring, 0x0000) : 0x0000;
        disp.DrawText(px, py, text, fg_c, bg_c, scale);
    } else if (action == "rect") {
        cJSON *x = cJSON_GetObjectItem(root, "x");
        cJSON *y = cJSON_GetObjectItem(root, "y");
        cJSON *w = cJSON_GetObjectItem(root, "w");
        cJSON *h = cJSON_GetObjectItem(root, "h");
        cJSON *c = cJSON_GetObjectItem(root, "color");
        int rx = cJSON_IsNumber(x) ? x->valueint : 0;
        int ry = cJSON_IsNumber(y) ? y->valueint : 0;
        int rw = cJSON_IsNumber(w) ? w->valueint : 50;
        int rh = cJSON_IsNumber(h) ? h->valueint : 50;
        uint16_t color = cJSON_IsString(c) ? St7789Display::ParseHexColor(c->valuestring, 0x07E0) : 0x07E0;
        disp.FillRect(rx, ry, rw, rh, color);
    } else {
        cJSON_Delete(root);
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "unknown action");
        return ESP_FAIL;
    }

    cJSON_Delete(root);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static esp_err_t handle_car(httpd_req_t *req)
{
    if (req->content_len <= 0 || req->content_len > 512) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "invalid body size");
        return ESP_FAIL;
    }

    std::string body(req->content_len, '\0');
    int received = 0;
    while (received < req->content_len) {
        int r = httpd_req_recv(req, &body[received], req->content_len - received);
        if (r <= 0) {
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "recv failed");
            return ESP_FAIL;
        }
        received += r;
    }

    cJSON *root = cJSON_Parse(body.c_str());
    if (!root) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "invalid json");
        return ESP_FAIL;
    }

    cJSON *action_item = cJSON_GetObjectItem(root, "action");
    if (!cJSON_IsString(action_item)) {
        cJSON_Delete(root);
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "missing action");
        return ESP_FAIL;
    }

    std::string action = action_item->valuestring;
    auto &car = CarDrive::GetInstance();

    if (action == "move") {
        cJSON *c = cJSON_GetObjectItem(root, "cmd");
        cJSON *s = cJSON_GetObjectItem(root, "speed");
        std::string cmd = cJSON_IsString(c) ? c->valuestring : "stop";
        int speed = cJSON_IsNumber(s) ? s->valueint : -1;
        car.ExecuteCommand(cmd, speed);
    } else if (action == "speed") {
        cJSON *v = cJSON_GetObjectItem(root, "value");
        if (cJSON_IsNumber(v)) {
            car.SetSpeed(v->valueint);
        }
    } else if (action == "enable") {
        cJSON *v = cJSON_GetObjectItem(root, "value");
        if (cJSON_IsBool(v)) {
            car.SetEnabled(cJSON_IsTrue(v));
        }
    } else if (action == "motor") {
        cJSON *id = cJSON_GetObjectItem(root, "id");
        cJSON *s = cJSON_GetObjectItem(root, "speed");
        if (cJSON_IsNumber(id) && cJSON_IsNumber(s)) {
            car.SetMotor(static_cast<MotorId>(id->valueint), s->valueint);
        }
    } else {
        cJSON_Delete(root);
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "unknown car action");
        return ESP_FAIL;
    }

    cJSON_Delete(root);

    // 同步将四驱状态刷新到 ST7789 屏幕
    CarState st = car.GetState();
    St7789Display::GetInstance().ShowCarStatus(st.action, st.speed, st.enabled,
                                               st.fl, st.fr, st.rl, st.rr);

    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

WebServer &WebServer::GetInstance()
{
    static WebServer instance;
    return instance;
}

esp_err_t WebServer::Start()
{
    if (started_) {
        return ESP_OK;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 8192;

    httpd_handle_t server = nullptr;
    esp_err_t err = httpd_start(&server, &config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "HTTP 服务器启动失败: %s", esp_err_to_name(err));
        return err;
    }

    httpd_uri_t uri_index = {};
    uri_index.uri = "/";
    uri_index.method = HTTP_GET;
    uri_index.handler = handle_index;
    httpd_register_uri_handler(server, &uri_index);

    httpd_uri_t uri_status = {};
    uri_status.uri = "/api/status";
    uri_status.method = HTTP_GET;
    uri_status.handler = handle_status;
    httpd_register_uri_handler(server, &uri_status);

    httpd_uri_t uri_control = {};
    uri_control.uri = "/api/control";
    uri_control.method = HTTP_POST;
    uri_control.handler = handle_control;
    httpd_register_uri_handler(server, &uri_control);

    httpd_uri_t uri_car = {};
    uri_car.uri = "/api/car";
    uri_car.method = HTTP_POST;
    uri_car.handler = handle_car;
    httpd_register_uri_handler(server, &uri_car);

    started_ = true;
    ESP_LOGI(TAG, "Web 管理工具已启动");
    return ESP_OK;
}
