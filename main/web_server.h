#pragma once

#include <esp_err.h>

class WebServer {
public:
    static WebServer &GetInstance();
    esp_err_t Start();

private:
    WebServer() = default;
    bool started_ = false;
};
