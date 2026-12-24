#pragma once
#include <chrono>
#include <vector>

// WASAPI: системный звук (loopback) + микрофон, смесь 48 кГц float стерео
class AudioCapture {
public:
    AudioCapture() = default;
    AudioCapture(const AudioCapture&) = delete;
    ~AudioCapture() { stop(); }
    void start(bool system, bool mic);
    void stop();
    void set(bool system, bool mic) { // без перезапуска записи
        sys_.enabled = system; mic_.enabled = mic;
        if (!system) close(sys_);
        if (!mic) close(mic_);
    }
    std::vector<float> pull(); // звук за время с прошлого вызова (тишина, если данных нет)
private:
    struct Source {
        bool enabled = false, loopback = false;
        void* client = nullptr;
        void* capture = nullptr;
        std::vector<float> fifo;
        std::chrono::steady_clock::time_point retry{};
    };
    static void open(Source& s);
    static void close(Source& s);
    static void read(Source& s);
    Source sys_, mic_;
    std::chrono::steady_clock::time_point begin_{};
    long long sent_ = 0;
    bool com_ = false;
};
