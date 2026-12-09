#include "Keyer.hpp"

#include <curl/curl.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <limits>
#include <locale>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>

namespace ck {
namespace {
constexpr std::size_t max_pixels = 4096u * 2304u;

std::string endpoint() {
    const char* value = std::getenv("CORRIDORKEY_PORT");
    const std::string port = value ? value : "9765";
    if (port.empty() || port.size() > 5 || port.find_first_not_of("0123456789") != std::string::npos ||
        std::stoi(port) < 1 || std::stoi(port) > 65535)
        throw std::runtime_error("CORRIDORKEY_PORT must be in 1..65535");
    return "http://127.0.0.1:" + std::to_string(std::stoi(port)) + "/v1/frame";
}

struct CurlRuntime {
    CurlRuntime() { if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) throw std::runtime_error("Cannot initialize libcurl"); }
    ~CurlRuntime() { curl_global_cleanup(); }
};
struct Headers {
    curl_slist* list = nullptr;
    void add(const std::string& header) {
        auto* next = curl_slist_append(list, header.c_str());
        if (!next) throw std::bad_alloc();
        list = next;
    }
    ~Headers() { curl_slist_free_all(list); }
};
struct Transfer {
    CURL* handle;
    std::vector<float>& out;
    const std::function<bool()>& cancelled;
    std::size_t written = 0, message_size = 0;
    std::array<char, 1024> message{};
    bool too_large = false;
};
std::size_t receive(char* ptr, std::size_t size, std::size_t nmemb, void* user) noexcept {
    auto& t = *static_cast<Transfer*>(user);
    const auto bytes = size * nmemb;
    long code = 0;
    curl_easy_getinfo(t.handle, CURLINFO_RESPONSE_CODE, &code);
    if (code != 200) {
        auto take = std::min(bytes, t.message.size() - t.message_size);
        std::memcpy(t.message.data() + t.message_size, ptr, take);
        t.message_size += take;
        return take == bytes ? bytes : 0;
    }
    if (bytes > t.out.size() * sizeof(float) - t.written) { t.too_large = true; return 0; }
    std::memcpy(reinterpret_cast<char*>(t.out.data()) + t.written, ptr, bytes);
    t.written += bytes;
    return bytes;
}
int progress(void* opaque, curl_off_t, curl_off_t, curl_off_t, curl_off_t) noexcept {
    try {
        auto& check = static_cast<Transfer*>(opaque)->cancelled;
        return check && check() ? 1 : 0;
    } catch (...) { return 1; }
}
}

std::vector<float> key_frame(int w, int h, const std::vector<float>& rgb, float despill,
                             const std::function<bool()>& cancelled) {
    static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559, "IEEE float32 required");
    const uint16_t one = 1;
    if (*reinterpret_cast<const unsigned char*>(&one) != 1) throw std::runtime_error("Little-endian host required");
    if (w <= 0 || h <= 0 || w > 8192 || h > 8192 || std::size_t(w) * h > max_pixels ||
        rgb.size() != std::size_t(w) * h * 3 || !std::isfinite(despill) || despill < 0 || despill > 1)
        throw std::runtime_error("Invalid frame dimensions, RGB length or despill strength (max 4096x2304 pixels)");
    if (cancelled && cancelled()) throw Cancelled{};
    const auto url = endpoint();
    static const CurlRuntime runtime;
    Headers headers;
    headers.add("Content-Type: application/octet-stream");
    headers.add("Expect:");
    headers.add("X-CK-Width: " + std::to_string(w));
    headers.add("X-CK-Height: " + std::to_string(h));
    std::ostringstream strength;
    strength.imbue(std::locale::classic());
    strength << std::setprecision(std::numeric_limits<float>::max_digits10) << despill;
    headers.add("X-CK-Despill: " + strength.str());
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(), curl_easy_cleanup);
    if (!curl) throw std::runtime_error("Cannot create worker connection");
    std::vector<float> out(std::size_t(w) * h * 4);
    Transfer transfer{curl.get(), out, cancelled};
    auto set = [&](CURLoption opt, auto val) {
        if (curl_easy_setopt(curl.get(), opt, val) != CURLE_OK) throw std::runtime_error("Cannot configure worker connection");
    };
    set(CURLOPT_URL, url.c_str());
    set(CURLOPT_PROXY, "");
    set(CURLOPT_NOSIGNAL, 1L);
    set(CURLOPT_CONNECTTIMEOUT, 3L);
    set(CURLOPT_TIMEOUT, 600L);
    set(CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(rgb.size() * sizeof(float)));
    set(CURLOPT_POSTFIELDS, reinterpret_cast<const char*>(rgb.data()));
    set(CURLOPT_HTTPHEADER, headers.list);
    set(CURLOPT_WRITEFUNCTION, &receive);
    set(CURLOPT_WRITEDATA, &transfer);
    set(CURLOPT_XFERINFOFUNCTION, &progress);
    set(CURLOPT_XFERINFODATA, &transfer);
    set(CURLOPT_NOPROGRESS, 0L);
    const auto result = curl_easy_perform(curl.get());
    if (result == CURLE_ABORTED_BY_CALLBACK) throw Cancelled{};
    long code = 0;
    curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &code);
    if (code && code != 200) {
        std::string message(transfer.message.data(), transfer.message_size);
        for (char& c : message) if (static_cast<unsigned char>(c) < 32) c = ' ';
        throw std::runtime_error("CorridorKey worker HTTP " + std::to_string(code) + ": " + message);
    }
    if (transfer.too_large) throw std::runtime_error("Worker returned too many RGBA pixels");
    if (result != CURLE_OK) throw std::runtime_error("CorridorKey worker at " + url + ": " + curl_easy_strerror(result) + ". Start the local CorridorKey Mac worker and check its port.");
    char* type = nullptr;
    curl_easy_getinfo(curl.get(), CURLINFO_CONTENT_TYPE, &type);
    if (code != 200 || !type || std::strcmp(type, "application/octet-stream") || transfer.written != out.size() * sizeof(float))
        throw std::runtime_error("Worker did not return a full float32 RGBA frame");
    for (std::size_t i = 0; i < out.size(); ++i)
        if (!std::isfinite(out[i]) || (i % 4 == 3 && (out[i] < 0 || out[i] > 1)))
            throw std::runtime_error("Worker returned invalid RGB or matte values");
    return out;
}
}
