#include "gui.hpp"

#ifdef SDR_GUI

#include "file.hpp"
#include "monitor.hpp"
#include "options.hpp"
#include "radio.hpp"

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "implot.h"
#include <GLFW/glfw3.h>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <thread>

namespace sdr {
namespace {

constexpr ImVec4 TEXT{0.87f, 0.92f, 0.97f, 1};
constexpr ImVec4 MUTED{0.54f, 0.64f, 0.73f, 1};
constexpr ImVec4 MINT{0.29f, 0.88f, 0.72f, 1};
constexpr ImVec4 BLUE{0.36f, 0.65f, 1.0f, 1};
constexpr ImVec4 AMBER{1.0f, 0.73f, 0.36f, 1};
constexpr ImVec4 ERROR_COLOR{1.0f, 0.44f, 0.46f, 1};

void setup_panel_style() {
    ImGui::StyleColorsDark();
    auto &style = ImGui::GetStyle();
    style.WindowPadding = ImVec2(18, 14);
    style.FramePadding = ImVec2(10, 7);
    style.ItemSpacing = ImVec2(10, 9);
    style.WindowRounding = 0;
    style.ChildRounding = 10;
    style.FrameRounding = 6;
    style.GrabRounding = 5;
    style.ScrollbarRounding = 5;
    auto *c = style.Colors;
    c[ImGuiCol_Text] = TEXT;
    c[ImGuiCol_TextDisabled] = MUTED;
    c[ImGuiCol_WindowBg] = ImVec4(0.040f, 0.063f, 0.088f, 1);
    c[ImGuiCol_ChildBg] = ImVec4(0.065f, 0.092f, 0.125f, 1);
    c[ImGuiCol_Border] = ImVec4(0.15f, 0.21f, 0.27f, 1);
    c[ImGuiCol_FrameBg] = ImVec4(0.09f, 0.14f, 0.19f, 1);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.13f, 0.20f, 0.28f, 1);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.17f, 0.27f, 0.36f, 1);
    c[ImGuiCol_Button] = ImVec4(0.14f, 0.32f, 0.44f, 1);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.17f, 0.43f, 0.55f, 1);
    c[ImGuiCol_ButtonActive] = ImVec4(0.17f, 0.49f, 0.59f, 1);
    c[ImGuiCol_Header] = ImVec4(0.12f, 0.29f, 0.40f, 1);
    c[ImGuiCol_HeaderHovered] = c[ImGuiCol_ButtonHovered];
    c[ImGuiCol_CheckMark] = MINT;
    c[ImGuiCol_SliderGrab] = BLUE;
    c[ImGuiCol_SliderGrabActive] = MINT;

    auto &plot = ImPlot::GetStyle();
    plot.Colors[ImPlotCol_PlotBg] = ImVec4(0.046f, 0.071f, 0.098f, 1);
    plot.Colors[ImPlotCol_AxisGrid] = ImVec4(0.24f, 0.34f, 0.43f, 0.35f);
    plot.Colors[ImPlotCol_AxisText] = MUTED;
    plot.LineWeight = 1.6f;
    plot.MarkerSize = 2.4f;
}

ImFont *load_panel_fonts() {
    auto &io = ImGui::GetIO();
    const char *paths[] = {
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation2/LiberationSans-Regular.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf"
    };
    for (const char *path : paths) {
        File font(std::fopen(path, "rb"));
        if (!font) continue;
        const auto *cyrillic = io.Fonts->GetGlyphRangesCyrillic();
        io.FontDefault = io.Fonts->AddFontFromFileTTF(path, 16, nullptr, cyrillic);
        return io.Fonts->AddFontFromFileTTF(path, 27, nullptr, cyrillic);
    }
    return nullptr;
}

void signal_plot(const Plots &p, bool show_filter) {
    if (!ImPlot::BeginPlot("##iq", ImVec2(-1, -1), ImPlotFlags_NoTitle)) return;
    ImPlot::SetupAxes("Время (мс)", "Отсчёт АЦП");
    ImPlot::SetupAxisLimits(ImAxis_X1, 0, (p.i.empty() ? 1.0 : p.i.size() * 1000 / FS),
                           ImGuiCond_Always);
    ImPlot::SetupAxisLimits(ImAxis_Y1, -2100, 2100, ImGuiCond_Once);
    if (!p.i.empty()) {
        const double ms = 1000 / FS;
        ImPlot::SetNextLineStyle(MINT);
        ImPlot::PlotLine("I", p.i.data(), static_cast<int>(p.i.size()), ms);
        ImPlot::SetNextLineStyle(BLUE);
        ImPlot::PlotLine("Q", p.q.data(), static_cast<int>(p.q.size()), ms);
        if (show_filter && !p.filtered_i.empty()) {
            ImPlot::SetNextLineStyle(AMBER);
            ImPlot::PlotLine("I фильтр", p.filtered_i.data(),
                             static_cast<int>(p.filtered_i.size()), ms);
            ImPlot::SetNextLineStyle(ImVec4(0.78f, 0.59f, 0.99f, 1));
            ImPlot::PlotLine("Q фильтр", p.filtered_q.data(),
                             static_cast<int>(p.filtered_q.size()), ms);
        }
    }
    ImPlot::EndPlot();
}

void constellation_plot(const Plots &p, float radius) {
    if (!ImPlot::BeginPlot("##symbols", ImVec2(-1, -1), ImPlotFlags_Equal)) return;
    ImPlot::SetupAxes("I", "Q");
    ImPlot::SetupAxesLimits(-radius, radius, -radius, radius, ImGuiCond_Always);
    if (!p.symbol_i.empty()) {
        ImPlot::SetNextMarkerStyle(ImPlotMarker_Circle, 2.5f, MINT, 0, MINT);
        ImPlot::PlotScatter("Символы", p.symbol_i.data(), p.symbol_q.data(),
                            static_cast<int>(p.symbol_i.size()));
    }
    ImPlot::EndPlot();
}

void waterfall_plot(const Plots &p, float bottom, float top) {
    ImPlot::PushColormap(ImPlotColormap_Viridis);
    if (ImPlot::BeginPlot("##waterfall", ImVec2(-1, -1), ImPlotFlags_NoLegend)) {
        ImPlot::SetupAxes("Относительно центральной частоты (МГц)", "История");
        ImPlot::SetupAxesLimits(-0.5, 0.5, 0, WATERFALL_ROWS, ImGuiCond_Always);
        if (p.buffers > 0) {
            ImPlot::PlotHeatmap("##bins", p.waterfall.data(), WATERFALL_ROWS,
                                FFT_SIZE, bottom, std::max(top, bottom + 1), nullptr,
                                ImPlotPoint(-0.5, 0), ImPlotPoint(0.5, WATERFALL_ROWS));
        }
        ImPlot::EndPlot();
    }
    ImPlot::PopColormap();
}

} // namespace

bool run_gui(Options settings, bool autostart) {
    if (!glfwInit()) { std::fprintf(stderr, "Ошибка glfwInit\n"); return false; }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    GLFWwindow *window = glfwCreateWindow(1340, 880, "PlutoSDR | Панель управления", nullptr, nullptr);
    if (!window) { glfwTerminate(); return false; }
    glfwSetWindowSizeLimits(window, 830, 620, GLFW_DONT_CARE, GLFW_DONT_CARE);
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImPlot::CreateContext();
    ImFont *title_font = load_panel_fonts();
    setup_panel_style();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 130");

    char uri[128];
    char message[128];
    std::snprintf(uri, sizeof(uri), "%s", settings.uri.c_str());
    std::snprintf(message, sizeof(message), "%s", settings.message.c_str());
    float tx_gain = -10, rx_gain = 40, amplitude = 2000;
    bool use_gardner = true, show_filter = true;
    float radius = 0.30f, min_db = -110, max_db = -25;

    std::thread worker;
    std::unique_ptr<Monitor> monitor;
    auto start = [&] {
        settings.uri = uri;
        settings.message = message;
        stop = false;
        monitor = std::make_unique<Monitor>(settings.tx);
        monitor->gain = settings.tx ? tx_gain : rx_gain;
        monitor->amplitude = amplitude;
        monitor->gardner = use_gardner;
        worker = std::thread([options = settings, session = monitor.get()] {
            if (!run_radio(options, *session) && session->error.empty())
                session->error = "Ошибка потока. Подробности в терминале.";
            session->finished = true;
        });
    };
    if (autostart) start();

    while (!glfwWindowShouldClose(window) && !interrupted.load()) {
        glfwPollEvents();
        if (worker.joinable() && monitor->finished.load()) worker.join();
        const bool busy = worker.joinable();
        const bool active = busy && monitor->connected.load();
        const bool stopping = busy && stop.load();
        const bool failed = !busy && monitor && !monitor->error.empty();
        const Plots plot = monitor ? monitor->snapshot() : Plots{};

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        const auto *view = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(view->WorkPos);
        ImGui::SetNextWindowSize(view->WorkSize);
        ImGui::Begin("##panel", nullptr, ImGuiWindowFlags_NoDecoration);

        if (title_font) ImGui::PushFont(title_font);
        ImGui::TextUnformatted("PlutoSDR");
        if (title_font) ImGui::PopFont();
        ImGui::SameLine(0, 18);
        ImGui::TextDisabled("CS16  /  1 Мвыб/с  /  %d отсчётов на символ", SPS);

        ImGui::BeginChild("##connection", ImVec2(0, 63), true,
                          ImGuiWindowFlags_AlwaysUseWindowPadding);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("URI");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(190);
        ImGui::BeginDisabled(busy);
        ImGui::InputText("##uri", uri, sizeof(uri));
        ImGui::EndDisabled();
        ImGui::SameLine();
        bool launch = false;
        if (busy) {
            ImGui::BeginDisabled(stopping);
            if (ImGui::Button("Остановить", ImVec2(126, 0))) stop = true;
            ImGui::EndDisabled();
        } else {
            ImGui::BeginDisabled(!uri[0] || (settings.tx && !settings.pattern && !message[0]));
            launch = ImGui::Button(settings.tx ? "Запустить TX" : "Запустить RX", ImVec2(126, 0));
            ImGui::EndDisabled();
        }
        ImGui::SameLine(0, 20);
        const char *status = stopping ? "Остановка…" :
            active ? (settings.tx ? "Передача" : "Приём") :
            busy ? "Подключение…" : failed ? "Ошибка" : monitor ? "Остановлено" : "Отключено";
        ImGui::TextColored(failed ? ERROR_COLOR : active ? MINT : busy ? AMBER : MUTED,
                           "%s", status);
        ImGui::EndChild();

        if (failed) ImGui::TextColored(ERROR_COLOR, "%s", monitor->error.c_str());
        const float side = 275;
        ImGui::BeginChild("##controls", ImVec2(side, 0), true,
                          ImGuiWindowFlags_AlwaysUseWindowPadding);
        ImGui::TextColored(BLUE, "Режим");
        ImGui::BeginDisabled(busy);
        if (ImGui::RadioButton("Приём", !settings.tx)) settings.tx = false;
        ImGui::SameLine();
        if (ImGui::RadioButton("Передача", settings.tx)) settings.tx = true;

        int frequency = settings.frequency == 850e6 ? 1 : settings.frequency == 840e6 ? 2 : 0;
        const char *frequencies[] = {"800 МГц", "850 МГц", "840 МГц"};
        constexpr double values[] = {800e6, 850e6, 840e6};
        ImGui::TextUnformatted("Частота");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::Combo("##frequency", &frequency, frequencies, IM_ARRAYSIZE(frequencies)))
            settings.frequency = values[frequency];

        if (settings.tx) {
            ImGui::Checkbox("Тестовая последовательность", &settings.pattern);
            if (settings.pattern) settings.qpsk = false;
            ImGui::BeginDisabled(settings.pattern);
            if (ImGui::RadioButton("BPSK", !settings.qpsk)) settings.qpsk = false;
            ImGui::SameLine();
            if (ImGui::RadioButton("QPSK", settings.qpsk)) settings.qpsk = true;
            ImGui::SetNextItemWidth(-1);
            ImGui::InputTextWithHint("##message", "Сообщение", message, sizeof(message));
            ImGui::EndDisabled();
            if (settings.pattern) ImGui::TextDisabled("1001100111");
        }
        ImGui::EndDisabled();

        ImGui::Separator();
        ImGui::TextColored(BLUE, "Уровни");
        float &gain = settings.tx ? tx_gain : rx_gain;
        if (busy) gain = static_cast<float>(monitor->gain.load());
        ImGui::TextUnformatted("Усиление, дБ");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::SliderFloat("##gain", &gain, settings.tx ? -89 : 0,
                               settings.tx ? 0 : 70, "%.1f") && busy) monitor->gain = gain;

        if (settings.tx) {
            ImGui::TextUnformatted("Амплитуда TX");
            ImGui::SetNextItemWidth(-1);
            if (ImGui::SliderFloat("##amp", &amplitude, 0, 3200, "%.0f") && busy)
                monitor->amplitude = amplitude;
        } else {
            ImGui::Separator();
            ImGui::TextColored(BLUE, "Обработка RX");
            if (ImGui::Checkbox("Синхронизация Гарднера", &use_gardner) && busy)
                monitor->gardner = use_gardner;
            ImGui::Checkbox("Показать фильтр", &show_filter);
            ImGui::TextDisabled("Фаза: %.2f отсчёта", plot.phase);
            ImGui::TextDisabled("Ошибка: %+.5f", plot.timing_error);
        }

        ImGui::Separator();
        ImGui::TextColored(BLUE, "Поток");
        ImGui::Text("Буферы: %zu", plot.buffers);
        ImGui::Text("I/Q отсчёты: %zu", plot.samples);
        ImGui::Text("Пик: %.0f   RMS: %.1f", plot.peak, plot.rms);
        ImGui::EndChild();

        if (launch) start();

        ImGui::SameLine();
        ImGui::BeginChild("##charts", ImVec2(0, 0));
        const auto available = ImGui::GetContentRegionAvail();
        const float top_height = std::max(210.0f, available.y * 0.51f);
        const float iq_width = std::max(270.0f, available.x * 0.59f - 6.0f);
        ImGui::BeginChild("##signal_card", ImVec2(iq_width, top_height), true,
                          ImGuiWindowFlags_AlwaysUseWindowPadding);
        ImGui::TextUnformatted("Сигнал I/Q");
        signal_plot(plot, show_filter);
        ImGui::EndChild();

        ImGui::SameLine();
        ImGui::BeginChild("##constellation_card", ImVec2(0, top_height), true,
                          ImGuiWindowFlags_AlwaysUseWindowPadding);
        ImGui::TextUnformatted("Созвездие");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(std::min(104.0f, ImGui::GetContentRegionAvail().x));
        ImGui::SliderFloat("##radius", &radius, 0.02f, 4.0f, "%.2f",
                           ImGuiSliderFlags_Logarithmic);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Масштаб осей I и Q");
        constellation_plot(plot, radius);
        ImGui::EndChild();

        ImGui::BeginChild("##waterfall_card", ImVec2(0, 0), true,
                          ImGuiWindowFlags_AlwaysUseWindowPadding);
        ImGui::TextUnformatted("Спектральный водопад");
        ImGui::SameLine(0, 25);
        ImGui::SetNextItemWidth(170);
        ImGui::DragFloatRange2("дБ", &min_db, &max_db, 1, -150, 0, "%.0f");
        waterfall_plot(plot, min_db, max_db);
        ImGui::EndChild();
        ImGui::EndChild();
        ImGui::End();

        ImGui::Render();
        int w, h;
        glfwGetFramebufferSize(window, &w, &h);
        glViewport(0, 0, w, h);
        glClearColor(0.04f, 0.063f, 0.088f, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    stop = true;
    if (worker.joinable()) worker.join();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImPlot::DestroyContext();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return true;
}

}

#endif
