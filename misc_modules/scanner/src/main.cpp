#include <imgui.h>
#include <module.h>
#include <gui/gui.h>
#include <gui/style.h>
#include <signal_path/signal_path.h>
#include <chrono>
#include <algorithm>
#include <cmath>
#include <utils/translation.h>

SDRPP_MOD_INFO{
    /* Name:            */ "scanner",
    /* Description:     */ "Frequency scanner for SDR++",
    /* Author:          */ "Ryzerth",
    /* Version:         */ 0, 1, 0,
    /* Max instances    */ 1
};

class ScannerModule : public ModuleManager::Instance {
public:
    ScannerModule(std::string name) {
        this->name = name;
        gui::menu.registerEntry(name, menuHandler, this, NULL);
    }

    ~ScannerModule() {
        gui::menu.removeEntry(name);
        stop();
    }

    void postInit() {}

    void enable() {
        enabled = true;
    }

    void disable() {
        enabled = false;
    }

    bool isEnabled() {
        return enabled;
    }

private:
    static void menuHandler(void* ctx) {
        ScannerModule* _this = (ScannerModule*)ctx;
        float menuWidth = ImGui::GetContentRegionAvail().x;
        
        if (_this->running) { ImGui::BeginDisabled(); }
        ImGui::LeftLabel(trans::tr("Start Frequency"));
        ImGui::SetNextItemWidth(menuWidth - ImGui::GetCursorPosX());
        double startMHz = _this->startFreq / 1000000.0;
        if (ImGui::InputDouble("##start_freq_scanner", &startMHz, 1.0, 10.0, "%.6f")) {
            _this->startFreq = round(startMHz * 1000000.0);
        }
        ImGui::LeftLabel(trans::tr("Stop Frequency"));
        ImGui::SetNextItemWidth(menuWidth - ImGui::GetCursorPosX());
        double stopMHz = _this->stopFreq / 1000000.0;
        if (ImGui::InputDouble("##stop_freq_scanner", &stopMHz, 1.0, 10.0, "%.6f")) {
            _this->stopFreq = round(stopMHz * 1000000.0);
        }
        ImGui::LeftLabel(trans::tr("Step Size"));
        ImGui::SetNextItemWidth(menuWidth - ImGui::GetCursorPosX());
        double stepMHz = _this->interval / 1000000.0;
        if (ImGui::InputDouble("##interval_scanner", &stepMHz, 0.001, 0.01, "%.6f")) {
            _this->interval = (std::max<double>)(round(stepMHz * 1000000.0), 1000.0);
        }
        ImGui::LeftLabel(trans::tr("Passband Ratio (%)"));
        ImGui::SetNextItemWidth(menuWidth - ImGui::GetCursorPosX());
        if (ImGui::InputDouble("##pb_ratio_scanner", &_this->passbandRatio, 1.0, 10.0, "%0.0f")) {
            _this->passbandRatio = std::clamp<double>(round(_this->passbandRatio), 1.0, 100.0);
        }
        ImGui::LeftLabel(trans::tr("Tuning Time (ms)"));
        ImGui::SetNextItemWidth(menuWidth - ImGui::GetCursorPosX());
        if (ImGui::InputInt("##tuning_time_scanner", &_this->tuningTime, 100, 1000)) {
            _this->tuningTime = std::clamp<int>(_this->tuningTime, 100, 10000.0);
        }
        ImGui::LeftLabel(trans::tr("Linger Time (ms)"));
        ImGui::SetNextItemWidth(menuWidth - ImGui::GetCursorPosX());
        if (ImGui::InputInt("##linger_time_scanner", &_this->lingerTime, 100, 1000)) {
            _this->lingerTime = std::clamp<int>(_this->lingerTime, 100, 10000.0);
        }
        if (_this->running) { ImGui::EndDisabled(); }

        ImGui::Checkbox(trans::tr("Fast Scan##_scanner_fast_"), &_this->fastScan);

        ImGui::LeftLabel(trans::tr("Level"));
        ImGui::SetNextItemWidth(menuWidth - ImGui::GetCursorPosX());
        ImGui::SliderFloat("##scanner_level", &_this->level, -150.0, 0.0);

        ImGui::BeginTable(("scanner_bottom_btn_table" + _this->name).c_str(), 2);
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        if (ImGui::Button(("<<##scanner_back_" + _this->name).c_str(), ImVec2(ImGui::GetContentRegionAvail().x, 0))) {
            std::lock_guard<std::mutex> lck(_this->scanMtx);
            _this->reverseLock = true;
            _this->receiving = false;
            _this->scanUp = false;
        }
        ImGui::TableSetColumnIndex(1);
        if (ImGui::Button((">>##scanner_forw_" + _this->name).c_str(), ImVec2(ImGui::GetContentRegionAvail().x, 0))) {
            std::lock_guard<std::mutex> lck(_this->scanMtx);
            _this->reverseLock = true;
            _this->receiving = false;
            _this->scanUp = true;
        }
        ImGui::EndTable();

        if (!_this->running) {
            if (ImGui::Button(trans::tr("Start##scanner_start"), ImVec2(menuWidth, 0))) {
                _this->start();
            }
            ImGui::Text(trans::tr("Status: Idle"));
        }
        else {
            if (ImGui::Button(trans::tr("Stop##scanner_start"), ImVec2(menuWidth, 0))) {
                _this->stop();
            }
            if (_this->receiving) {
                ImGui::TextColored(ImVec4(0, 1, 0, 1),trans::tr("Status: Receiving"));
            }
            else if (_this->tuning) {
                ImGui::TextColored(ImVec4(0, 1, 1, 1),trans::tr("Status: Tuning"));
            }
            else {
                ImGui::TextColored(ImVec4(1, 1, 0, 1),trans::tr("Status: Scanning"));
            }
        }

        // Signal list
        ImGui::Text(trans::tr("Signal List (%d)"), (int)_this->signals.size());
        ImGui::SameLine();
        ImGui::SetCursorPosX(menuWidth - ImGui::CalcTextSize(trans::tr("Clear List")).x - (10.0f * style::uiScale));
        if (ImGui::Button(trans::tr("Clear List##_scanner_clear_"))) {
            std::lock_guard<std::mutex> lck(_this->scanMtx);
            _this->signals.clear();
        }

        if (ImGui::BeginTable(("scanner_signal_table" + _this->name).c_str(), 2, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(0, 200.0f * style::uiScale))) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn(trans::tr("Frequency"));
            ImGui::TableSetupColumn(trans::tr("Level"));
            ImGui::TableHeadersRow();

            std::lock_guard<std::mutex> lck(_this->scanMtx);
            char txt[64];
            int rowId = 0;
            for (auto& sig : _this->signals) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::PushID(rowId++);
                snprintf(txt, sizeof(txt), "%.3f MHz", sig.freq / 1000000.0);
                if (ImGui::Selectable(txt)) {
                    _this->current = sig.freq;
                    tuner::normalTuning(gui::waterfall.selectedVFO, sig.freq);
                    gui::freqSelect.setFrequency(sig.freq);
                }
                ImGui::PopID();
                ImGui::TableSetColumnIndex(1);
                snprintf(txt, sizeof(txt), "%.0f dB", sig.level);
                ImGui::TextUnformatted(txt);
            }
            ImGui::EndTable();
        }
    }

    // Must be called with scanMtx held
    void recordSignal(double freq, float sigLevel) {
        double vfoWidth = sigpath::vfoManager.getBandwidth(gui::waterfall.selectedVFO);
        double tolerance = (std::max<double>)(interval, (vfoWidth * (passbandRatio * 0.01f)) / 2.0);
        for (Signal_t& sig : signals) {
            if (std::abs(sig.freq - freq) <= tolerance) {
                sig.level = (std::max)(sig.level, sigLevel);
                return;
            }
        }
        signals.push_back({ freq, sigLevel });
        std::sort(signals.begin(), signals.end(), [](const Signal_t& a, const Signal_t& b) { return a.freq < b.freq; });
    }

    void start() {
        if (running) { return; }
        current = startFreq;
        running = true;
        workerThread = std::thread(&ScannerModule::worker, this);
    }

    void stop() {
        if (!running) { return; }
        running = false;
        if (workerThread.joinable()) {
            workerThread.join();
        }
    }

    void worker() {
        // 10Hz scan loop
        while (running) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            {
                std::lock_guard<std::mutex> lck(scanMtx);
                auto now = std::chrono::high_resolution_clock::now();

                // Enforce tuning
                if (gui::waterfall.selectedVFO.empty()) {
                    running = false;
                    return;
                }
                tuner::normalTuning(gui::waterfall.selectedVFO, current);

                // Check if we are waiting for a tune
                if (tuning) {
                    if ((std::chrono::duration_cast<std::chrono::milliseconds>(now - lastTuneTime)).count() > tuningTime) {
                        tuning = false;
                    }
                    continue;
                }

                // Get FFT data
                int dataWidth = 0;
                float* data = gui::waterfall.acquireLatestFFT(dataWidth);
                if (!data) { continue; }

                // Get gather waterfall data
                double wfCenter = gui::waterfall.getViewOffset() + gui::waterfall.getCenterFrequency();
                double wfWidth = gui::waterfall.getViewBandwidth();
                double wfStart = wfCenter - (wfWidth / 2.0);
                double wfEnd = wfCenter + (wfWidth / 2.0);

                // Gather VFO data
                double vfoWidth = sigpath::vfoManager.getBandwidth(gui::waterfall.selectedVFO);

                if (receiving) {
                
                    float maxLevel = getMaxLevel(data, current, vfoWidth, dataWidth, wfStart, wfWidth);
                    if (maxLevel >= level) {
                        lastSignalTime = now;
                    }
                    else if ((std::chrono::duration_cast<std::chrono::milliseconds>(now - lastSignalTime)).count() > lingerTime) {
                        receiving = false;
                    }
                }
                else {
                    // Fast scan: record every signal on the visible spectrum,
                    // then jump straight to the next chunk
                    if (fastScan) {
                        double detectWidth = vfoWidth * (passbandRatio * 0.01f);
                        double viewLow = (std::max)(startFreq, wfStart + (detectWidth / 2.0));
                        double viewHigh = (std::min)(stopFreq, wfEnd - (detectWidth / 2.0));
                        for (double f = viewLow; f <= viewHigh; f += interval) {
                            float sigLevel = getMaxLevel(data, f, detectWidth, dataWidth, wfStart, wfWidth);
                            if (sigLevel >= level) { recordSignal(f, sigLevel); }
                        }

                        // Jump to the next chunk in the scan direction
                        if (scanUp) {
                            current = wfEnd + interval;
                            if (current > stopFreq) { current = startFreq; }
                        }
                        else {
                            current = wfStart - interval;
                            if (current < startFreq) { current = stopFreq; }
                        }
                        lastTuneTime = now;
                        tuning = true;
                        gui::waterfall.releaseLatestFFT();
                        continue;
                    }

                    double bottomLimit = current;
                    double topLimit = current;
                    
                    // Search for a signal in scan direction
                    if (findSignal(scanUp, bottomLimit, topLimit, wfStart, wfEnd, wfWidth, vfoWidth, data, dataWidth)) {
                        gui::waterfall.releaseLatestFFT();
                        continue;
                    }
                    
                    // Search for signal in the inverse scan direction if direction isn't enforced
                    if (!reverseLock) {
                        if (findSignal(!scanUp, bottomLimit, topLimit, wfStart, wfEnd, wfWidth, vfoWidth, data, dataWidth)) {
                            gui::waterfall.releaseLatestFFT();
                            continue;
                        }
                    }
                    else { reverseLock = false; }
                    

                    // There is no signal on the visible spectrum, tune in scan direction and retry
                    if (scanUp) {
                        current = topLimit + interval;
                        if (current > stopFreq) { current = startFreq; }
                    }
                    else {
                        current = bottomLimit - interval;
                        if (current < startFreq) { current = stopFreq; }
                    }

                    // If the new current frequency is outside the visible bandwidth, wait for retune
                    if (current - (vfoWidth/2.0) < wfStart || current + (vfoWidth/2.0) > wfEnd) {
                        lastTuneTime = now;
                        tuning = true;
                    }
                }

                // Release FFT Data
                gui::waterfall.releaseLatestFFT();
            }
        }
    }

    bool findSignal(bool scanDir, double& bottomLimit, double& topLimit, double wfStart, double wfEnd, double wfWidth, double vfoWidth, float* data, int dataWidth) {
        bool found = false;
        double freq = current;
        for (freq += scanDir ? interval : -interval;
            scanDir ? (freq <= stopFreq) : (freq >= startFreq);
            freq += scanDir ? interval : -interval) {

            // Check if signal is within bounds
            if (freq - (vfoWidth/2.0) < wfStart) { break; }
            if (freq + (vfoWidth/2.0) > wfEnd) { break; }

            if (freq < bottomLimit) { bottomLimit = freq; }
            if (freq > topLimit) { topLimit = freq; }
            
            // Check signal level
            float maxLevel = getMaxLevel(data, freq, vfoWidth * (passbandRatio * 0.01f), dataWidth, wfStart, wfWidth);
            if (maxLevel >= level) {
                found = true;
                receiving = true;
                current = freq;
                break;
            }
        }
        return found;
    }

    float getMaxLevel(float* data, double freq, double width, int dataWidth, double wfStart, double wfWidth) {
        double low = freq - (width/2.0);
        double high = freq + (width/2.0);
        int lowId = std::clamp<int>((low - wfStart) * (double)dataWidth / wfWidth, 0, dataWidth - 1);
        int highId = std::clamp<int>((high - wfStart) * (double)dataWidth / wfWidth, 0, dataWidth - 1);
        float max = -INFINITY;
        for (int i = lowId; i <= highId; i++) {
            if (data[i] > max) { max = data[i]; }
        }
        return max;
    }

    std::string name;
    bool enabled = true;
    
    bool running = false;
    //std::string selectedVFO = "Radio";
    double startFreq = 88000000.0;
    double stopFreq = 108000000.0;
    double interval = 100000.0;
    double current = 88000000.0;
    double passbandRatio = 10.0;
    int tuningTime = 250;
    int lingerTime = 1000.0;
    float level = -50.0;
    bool receiving = false;
    bool tuning = false;
    bool scanUp = true;
    bool reverseLock = false;
    bool fastScan = true;

    // Signals found by the fast scan, sorted by frequency
    struct Signal_t {
        double freq;
        float level;
    };
    std::vector<Signal_t> signals;
    std::chrono::time_point<std::chrono::high_resolution_clock> lastSignalTime;
    std::chrono::time_point<std::chrono::high_resolution_clock> lastTuneTime;
    std::thread workerThread;
    std::mutex scanMtx;
};

MOD_EXPORT void _INIT_() {
    // Nothing here
}

MOD_EXPORT ModuleManager::Instance* _CREATE_INSTANCE_(std::string name) {
    return new ScannerModule(name);
}

MOD_EXPORT void _DELETE_INSTANCE_(void* instance) {
    delete (ScannerModule*)instance;
}

MOD_EXPORT void _END_() {
    // Nothing here
}