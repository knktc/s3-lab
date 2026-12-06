#include "xbox_controller.h"

#include <algorithm>
#include <cctype>
#include <cstring>

#include <esp_bt.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <host/ble_hs.h>
#include <host/ble_uuid.h>
#include <nimble/nimble_port.h>
#include <nimble/nimble_port_freertos.h>

extern "C" void ble_store_config_init(void);

#include "car_drive.h"
#include "st7789_display.h"

static const char *TAG = "xbox_ble";

static constexpr uint16_t kUuidHidService = 0x1812;
static constexpr uint16_t kUuidHidReport = 0x2A4D;
static constexpr uint16_t kUuidCccd = 0x2902;

static constexpr int kStickDeadzone = 15;
static constexpr int64_t kScreenRefreshIntervalUs = 120 * 1000;

static bool ContainsXboxIgnoreCase(const uint8_t *name, uint8_t len)
{
    if (!name || len < 4) {
        return false;
    }
    for (int i = 0; i <= static_cast<int>(len) - 4; ++i) {
        if ((name[i] == 'X' || name[i] == 'x') &&
            (name[i + 1] == 'B' || name[i + 1] == 'b') &&
            (name[i + 2] == 'O' || name[i + 2] == 'o') &&
            (name[i + 3] == 'X' || name[i + 3] == 'x')) {
            return true;
        }
    }
    return false;
}

static int NormalizeStick(uint16_t raw, bool invert)
{
    int centered = static_cast<int>(raw) - 32768;
    int pct = (centered * 100) / 32768;
    if (invert) {
        pct = -pct;
    }
    pct = std::max(-100, std::min(100, pct));
    return (std::abs(pct) < kStickDeadzone) ? 0 : pct;
}

XboxController &XboxController::GetInstance()
{
    static XboxController instance;
    return instance;
}

void XboxController::BleHostTask(void *param)
{
    ESP_LOGI(TAG, "NimBLE Host 任务启动");
    nimble_port_run();
    nimble_port_freertos_deinit();
}

void XboxController::OnBleReset(int reason)
{
    ESP_LOGW(TAG, "NimBLE reset, reason=%d", reason);
}

void XboxController::OnBleSync()
{
    auto &self = GetInstance();
    int rc = ble_hs_id_infer_auto(0, &self.own_addr_type_);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_hs_id_infer_auto failed: %d", rc);
        return;
    }
    ESP_LOGI(TAG, "BLE 协议栈同步完成，开始扫描 Xbox 手柄");
    self.StartScan();
}

esp_err_t XboxController::Init()
{
    ESP_LOGI(TAG, "初始化 NimBLE 直连 Xbox 手柄...");
    ESP_ERROR_CHECK(nimble_port_init());

    ble_hs_cfg.reset_cb = OnBleReset;
    ble_hs_cfg.sync_cb = OnBleSync;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;

    // Xbox BLE 手柄必须开启 Bonding + Secure Connections (Just Works)
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_NO_IO;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 0;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;

    ble_store_config_init();
    nimble_port_freertos_init(BleHostTask);
    return ESP_OK;
}

void XboxController::StartScan()
{
    if (connected_ || connecting_) {
        return;
    }
    struct ble_gap_disc_params params = {};
    params.filter_duplicates = 0;
    params.passive = 0;
    params.itvl = 0x50;
    params.window = 0x30;

    int rc = ble_gap_disc(own_addr_type_, BLE_HS_FOREVER, &params, GapEventCb, this);
    if (rc == 0) {
        scanning_ = true;
        ESP_LOGI(TAG, "BLE 持续扫描中，请长按 Xbox 配对键使其快闪...");
    } else if (rc != BLE_HS_EALREADY) {
        ESP_LOGW(TAG, "ble_gap_disc 失败: rc=%d", rc);
    }
}

int XboxController::OnServiceDisc(uint16_t conn_handle, const struct ble_gatt_error *error,
                                  const struct ble_gatt_svc *service, void *arg)
{
    auto *self = static_cast<XboxController *>(arg);
    if (error->status == 0 && service != nullptr) {
        self->hid_svc_start_ = service->start_handle;
        self->hid_svc_end_ = service->end_handle;
        ESP_LOGI(TAG, "发现 HID 服务 0x1812: handles [%u .. %u]",
                 service->start_handle, service->end_handle);
    } else if (error->status == BLE_HS_EDONE) {
        if (self->hid_svc_start_ != 0) {
            self->notify_chrs_.clear();
            self->cccd_handles_.clear();
            int rc = ble_gattc_disc_all_chrs(conn_handle, self->hid_svc_start_, self->hid_svc_end_,
                                             OnChrDisc, self);
            if (rc != 0) {
                ESP_LOGE(TAG, "发现 HID 特征失败: rc=%d", rc);
            }
        } else {
            ESP_LOGW(TAG, "未发现 HID 服务 0x1812");
        }
    } else {
        ESP_LOGE(TAG, "服务发现错误: status=%d", error->status);
    }
    return 0;
}

int XboxController::OnChrDisc(uint16_t conn_handle, const struct ble_gatt_error *error,
                              const struct ble_gatt_chr *chr, void *arg)
{
    auto *self = static_cast<XboxController *>(arg);
    if (error->status == 0 && chr != nullptr) {
        uint16_t uuid16 = ble_uuid_u16(&chr->uuid.u);
        if (uuid16 == kUuidHidReport && (chr->properties & BLE_GATT_CHR_PROP_NOTIFY)) {
            ESP_LOGI(TAG, "发现 HID Input Report 0x2A4D: val_handle=%u", chr->val_handle);
            self->notify_chrs_.push_back({chr->val_handle, self->hid_svc_end_});
        }
    } else if (error->status == BLE_HS_EDONE) {
        // 修正每个特征的描述符扫描结束 handle
        for (size_t i = 0; i + 1 < self->notify_chrs_.size(); ++i) {
            self->notify_chrs_[i].second = self->notify_chrs_[i + 1].first - 1;
        }
        self->dsc_chr_idx_ = 0;
        if (!self->notify_chrs_.empty()) {
            auto [vh, eh] = self->notify_chrs_[0];
            ble_gattc_disc_all_dscs(conn_handle, vh, eh, OnDscDisc, self);
        } else {
            ESP_LOGW(TAG, "未发现支持 Notify 的 0x2A4D 特征");
        }
    } else {
        ESP_LOGE(TAG, "特征发现错误: status=%d", error->status);
    }
    return 0;
}

int XboxController::OnDscDisc(uint16_t conn_handle, const struct ble_gatt_error *error,
                              uint16_t chr_val_handle, const struct ble_gatt_dsc *dsc, void *arg)
{
    auto *self = static_cast<XboxController *>(arg);
    if (error->status == 0 && dsc != nullptr) {
        if (ble_uuid_u16(&dsc->uuid.u) == kUuidCccd) {
            ESP_LOGI(TAG, "发现 CCCD (0x2902): handle=%u (for val=%u)", dsc->handle, chr_val_handle);
            self->cccd_handles_.push_back(dsc->handle);
        }
    } else if (error->status == BLE_HS_EDONE) {
        self->dsc_chr_idx_++;
        if (self->dsc_chr_idx_ < self->notify_chrs_.size()) {
            auto [vh, eh] = self->notify_chrs_[self->dsc_chr_idx_];
            ble_gattc_disc_all_dscs(conn_handle, vh, eh, OnDscDisc, self);
        } else {
            self->sub_idx_ = 0;
            self->SubscribeNextCccd();
        }
    }
    return 0;
}

void XboxController::SubscribeNextCccd()
{
    if (sub_idx_ >= cccd_handles_.size()) {
        subscribed_ = true;
        ESP_LOGI(TAG, "全部 %u 个 HID Report 通知订阅完成，Xbox 手柄就绪！",
                 static_cast<unsigned>(cccd_handles_.size()));
        St7789Display::GetInstance().ShowStatusScreen(
            "XBOX READY", device_name_, "Stick/DPad Active", 0x07E0);
        return;
    }

    uint16_t handle = cccd_handles_[sub_idx_++];
    uint8_t val[2] = {0x01, 0x00}; // Enable Notify
    int rc = ble_gattc_write_flat(
        conn_handle_, handle, val, sizeof(val),
        [](uint16_t ch, const struct ble_gatt_error *err, struct ble_gatt_attr *attr, void *arg) -> int {
            auto *s = static_cast<XboxController *>(arg);
            if (err->status != 0) {
                ESP_LOGW(TAG, "写 CCCD handle=%u 失败: status=%d", attr ? attr->handle : 0, err->status);
            } else {
                ESP_LOGI(TAG, "已订阅 CCCD handle=%u", attr ? attr->handle : 0);
            }
            s->SubscribeNextCccd();
            return 0;
        },
        this);
    if (rc != 0) {
        ESP_LOGW(TAG, "ble_gattc_write_flat 失败: rc=%d", rc);
        SubscribeNextCccd();
    }
}

int XboxController::GapEventCb(struct ble_gap_event *event, void *arg)
{
    auto *self = static_cast<XboxController *>(arg);

    switch (event->type) {
        case BLE_GAP_EVENT_DISC: {
            if (self->connected_ || self->connecting_) {
                return 0;
            }
            struct ble_hs_adv_fields fields = {};
            if (ble_hs_adv_parse_fields(&fields, event->disc.data, event->disc.length_data) != 0) {
                return 0;
            }
            bool has_hid = false;
            for (int i = 0; i < fields.num_uuids16; ++i) {
                if (ble_uuid_u16(&fields.uuids16[i].u) == kUuidHidService) {
                    has_hid = true;
                    break;
                }
            }
            bool is_gamepad = fields.appearance_is_present &&
                              (fields.appearance == 0x03C4 || fields.appearance == 0x03C3);
            bool is_xbox = ContainsXboxIgnoreCase(fields.name, fields.name_len);

            // 仅匹配 Xbox 名称或 Gamepad/Joystick 外观码 (0x03C4/0x03C3)，
            // 避免误连周围的蓝牙键盘、鼠标或其他普通 HID 设备
            if (is_xbox || is_gamepad) {
                std::string name = (fields.name && fields.name_len > 0)
                                       ? std::string(reinterpret_cast<const char *>(fields.name), fields.name_len)
                                       : "Xbox Gamepad";
                ESP_LOGI(TAG, "发现目标手柄: '%s' addr=%02x:%02x:%02x:%02x:%02x:%02x (rssi=%d, app=0x%04x, hid=%d)，正在连接...",
                         name.c_str(),
                         event->disc.addr.val[5], event->disc.addr.val[4], event->disc.addr.val[3],
                         event->disc.addr.val[2], event->disc.addr.val[1], event->disc.addr.val[0],
                         event->disc.rssi, fields.appearance_is_present ? fields.appearance : 0, has_hid);

                self->device_name_ = name;
                self->connecting_ = true;
                self->scanning_ = false;
                ble_gap_disc_cancel();

                int rc = ble_gap_connect(self->own_addr_type_, &event->disc.addr, 15000,
                                         nullptr, GapEventCb, self);
                if (rc != 0) {
                    ESP_LOGW(TAG, "ble_gap_connect 失败: rc=%d", rc);
                    self->connecting_ = false;
                    self->StartScan();
                }
            }
            return 0;
        }

        case BLE_GAP_EVENT_CONNECT: {
            self->connecting_ = false;
            if (event->connect.status == 0) {
                self->conn_handle_ = event->connect.conn_handle;
                self->connected_ = true;
                self->subscribed_ = false;
                ESP_LOGI(TAG, "BLE 已连接 (handle=%u)，正在发起加密配对...", self->conn_handle_);
                St7789Display::GetInstance().ShowStatusScreen(
                    "XBOX PAIR", self->device_name_, "Encrypting...", 0xFFE0);

                // 关键：先加密配对，等 ENC_CHANGE 成功后再去发现服务和订阅通知！
                int rc = ble_gap_security_initiate(self->conn_handle_);
                if (rc != 0) {
                    ESP_LOGW(TAG, "ble_gap_security_initiate 失败: rc=%d", rc);
                }
            } else {
                ESP_LOGW(TAG, "BLE 连接失败: status=%d，重新扫描", event->connect.status);
                self->connected_ = false;
                self->StartScan();
            }
            return 0;
        }

        case BLE_GAP_EVENT_ENC_CHANGE: {
            struct ble_gap_conn_desc desc = {};
            ble_gap_conn_find(event->enc_change.conn_handle, &desc);
            ESP_LOGI(TAG, "加密状态变更: status=%d encrypted=%d bonded=%d",
                     event->enc_change.status, desc.sec_state.encrypted, desc.sec_state.bonded);

            if (event->enc_change.status == 0 && desc.sec_state.encrypted && !self->subscribed_) {
                // 加密完成！现在才发现 HID 服务并订阅 0x2A4D
                self->hid_svc_start_ = 0;
                self->hid_svc_end_ = 0;
                const ble_uuid16_t hid_uuid = BLE_UUID16_INIT(kUuidHidService);
                int rc = ble_gattc_disc_svc_by_uuid(event->enc_change.conn_handle, &hid_uuid.u,
                                                    OnServiceDisc, self);
                if (rc != 0) {
                    ESP_LOGE(TAG, "发现 HID 服务启动失败: rc=%d", rc);
                }
            }
            return 0;
        }

        case BLE_GAP_EVENT_REPEAT_PAIRING: {
            struct ble_gap_conn_desc desc = {};
            ble_gap_conn_find(event->repeat_pairing.conn_handle, &desc);
            ble_store_util_delete_peer(&desc.peer_id_addr);
            ESP_LOGW(TAG, "清除旧配对密钥并重试配对");
            return BLE_GAP_REPEAT_PAIRING_RETRY;
        }

        case BLE_GAP_EVENT_NOTIFY_RX: {
            uint16_t len = OS_MBUF_PKTLEN(event->notify_rx.om);
            if (len > 0 && len <= 64) {
                uint8_t buf[64];
                if (ble_hs_mbuf_to_flat(event->notify_rx.om, buf, len, nullptr) == 0) {
                    self->HandleInputReport(buf, len);
                }
            }
            return 0;
        }

        case BLE_GAP_EVENT_DISCONNECT: {
            ESP_LOGW(TAG, "Xbox 手柄断开 (reason=%d)，立即停车保护！", event->disconnect.reason);
            self->conn_handle_ = BLE_HS_CONN_HANDLE_NONE;
            self->connected_ = false;
            self->connecting_ = false;
            self->subscribed_ = false;
            self->device_name_.clear();
            self->lx_ = self->ly_ = self->lt_ = self->rt_ = 0;
            CarDrive::GetInstance().ExecuteCommand("stop");
            St7789Display::GetInstance().ShowStatusScreen(
                "XBOX LOST", "Motors Stopped", "Scanning BLE...", 0xF800);
            self->StartScan();
            return 0;
        }

        default:
            return 0;
    }
}

void XboxController::HandleInputReport(const uint8_t *data, size_t len)
{
    if (!data || len < 14) {
        return;
    }

    int64_t now_us = esp_timer_get_time();
    if (now_us - last_raw_log_us_ > 1500 * 1000) {
        last_raw_log_us_ = now_us;
        ESP_LOGI(TAG, "HID len=%u: %02x %02x %02x %02x | lt=%02x%02x rt=%02x%02x | dpad=%02x btn=%02x%02x",
                 static_cast<unsigned>(len),
                 data[0], data[1], data[2], data[3],
                 data[8], data[9], data[10], data[11],
                 data[12], data[13], len > 14 ? data[14] : 0);
    }

    uint16_t raw_lx = static_cast<uint16_t>(data[0] | (data[1] << 8));
    uint16_t raw_ly = static_cast<uint16_t>(data[2] | (data[3] << 8));
    uint16_t raw_lt = static_cast<uint16_t>((data[8] | (data[9] << 8)) & 0x03FF);
    uint16_t raw_rt = static_cast<uint16_t>((data[10] | (data[11] << 8)) & 0x03FF);
    uint8_t dpad = data[12] & 0x0F;
    uint16_t btns = static_cast<uint16_t>(data[13] | ((len > 14 ? data[14] : 0) << 8));

    lx_ = NormalizeStick(raw_lx, false);
    ly_ = NormalizeStick(raw_ly, true);
    lt_ = static_cast<int>((raw_lt * 100) / 1023);
    rt_ = static_cast<int>((raw_rt * 100) / 1023);

    uint16_t newly_pressed = btns & ~prev_btns_;
    prev_btns_ = btns;

    auto &car = CarDrive::GetInstance();

    // LB (0x0040) / RB (0x0080): 调整 D-Pad 速度档位 ±10%
    if (newly_pressed & 0x0040) {
        int spd = std::max(30, car.GetState().speed - 10);
        car.SetSpeed(spd);
        MaybeRefreshScreen(true);
    } else if (newly_pressed & 0x0080) {
        int spd = std::min(100, car.GetState().speed + 10);
        car.SetSpeed(spd);
        MaybeRefreshScreen(true);
    }

    // B 键 (0x0002): 紧急刹车；A 键 (0x0001): 滑行停止
    if (btns & 0x0002) {
        car.ExecuteCommand("brake");
        MaybeRefreshScreen();
        return;
    }
    if (btns & 0x0001) {
        car.ExecuteCommand("stop");
        MaybeRefreshScreen();
        return;
    }

    // 赛车游戏模式：RT 前进油门 / LT 后退油门，左摇杆仅控制左右转向（忽略 LY 防止误触）
    int rt_val = (rt_ >= 8) ? rt_ : 0;
    int lt_val = (lt_ >= 8) ? lt_ : 0;
    int throttle = rt_val - lt_val;
    int steer = lx_;

    if (throttle != 0 || steer != 0) {
        int left = std::max(-100, std::min(100, throttle + steer));
        int right = std::max(-100, std::min(100, throttle - steer));
        std::string label = "DRIVE";
        if (throttle > 15 && std::abs(steer) < 20) label = "FORWARD";
        else if (throttle < -15 && std::abs(steer) < 20) label = "BACKWARD";
        else if (steer < -20) label = "LEFT";
        else if (steer > 20) label = "RIGHT";
        car.SetDifferential(left, right, label);
        MaybeRefreshScreen();
        return;
    }

    // 摇杆回中时响应十字键
    switch (dpad) {
        case 1: car.ExecuteCommand("forward"); break;
        case 5: car.ExecuteCommand("backward"); break;
        case 7: car.ExecuteCommand("left"); break;
        case 3: car.ExecuteCommand("right"); break;
        default: car.ExecuteCommand("stop"); break;
    }
    MaybeRefreshScreen();
}

void XboxController::MaybeRefreshScreen(bool force)
{
    CarState st = CarDrive::GetInstance().GetState();
    bool changed = (st.fl != last_fl_) || (st.fr != last_fr_) || (st.action != last_action_);
    int64_t now_us = esp_timer_get_time();

    if (!force && (!changed || (now_us - last_screen_us_ < kScreenRefreshIntervalUs))) {
        return;
    }
    last_fl_ = st.fl;
    last_fr_ = st.fr;
    last_action_ = st.action;
    last_screen_us_ = now_us;

    St7789Display::GetInstance().ShowCarStatus(
        st.action, st.speed, st.enabled, st.fl, st.fr, st.rl, st.rr);
}

XboxState XboxController::GetState() const
{
    return XboxState{connected_ && subscribed_, scanning_, device_name_, lx_, ly_, lt_, rt_};
}
