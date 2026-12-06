#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <esp_err.h>
#include <host/ble_gap.h>
#include <host/ble_gatt.h>

struct XboxState {
    bool connected;
    bool scanning;
    std::string device_name;
    int lx;
    int ly;
    int lt;
    int rt;
};

class XboxController {
public:
    static XboxController &GetInstance();

    esp_err_t Init();
    XboxState GetState() const;

private:
    XboxController() = default;

    static void BleHostTask(void *param);
    static void OnBleSync();
    static void OnBleReset(int reason);
    static int GapEventCb(struct ble_gap_event *event, void *arg);
    static int OnServiceDisc(uint16_t conn_handle, const struct ble_gatt_error *error,
                             const struct ble_gatt_svc *service, void *arg);
    static int OnChrDisc(uint16_t conn_handle, const struct ble_gatt_error *error,
                         const struct ble_gatt_chr *chr, void *arg);
    static int OnDscDisc(uint16_t conn_handle, const struct ble_gatt_error *error,
                         uint16_t chr_val_handle, const struct ble_gatt_dsc *dsc, void *arg);

    void StartScan();
    void SubscribeNextCccd();
    void HandleInputReport(const uint8_t *data, size_t len);
    void MaybeRefreshScreen(bool force = false);

    uint8_t own_addr_type_ = 0;
    uint16_t conn_handle_ = BLE_HS_CONN_HANDLE_NONE;
    bool connected_ = false;
    bool connecting_ = false;
    bool scanning_ = false;
    bool subscribed_ = false;
    std::string device_name_;

    // HID Service (0x1812) 发现结果
    uint16_t hid_svc_start_ = 0;
    uint16_t hid_svc_end_ = 0;
    std::vector<std::pair<uint16_t, uint16_t>> notify_chrs_; // (val_handle, end_handle)
    std::vector<uint16_t> cccd_handles_;
    size_t dsc_chr_idx_ = 0;
    size_t sub_idx_ = 0;

    int lx_ = 0;
    int ly_ = 0;
    int lt_ = 0;
    int rt_ = 0;
    uint16_t prev_btns_ = 0;
    int last_fl_ = 0;
    int last_fr_ = 0;
    std::string last_action_;
    int64_t last_screen_us_ = 0;
    int64_t last_raw_log_us_ = 0;
};
