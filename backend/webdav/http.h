#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

struct HttpRequest {
    std::string method, url;
    std::string user, password;
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;
    std::string uploadFile;                      // sent instead of the body
    std::string downloadFile;                    // the answer goes here instead of into the response
    std::size_t bodyLimit = 0;                   // break off an answer longer than this; 0 is no limit
    bool freshLogin = false;                     // forget what it logged in with before
    int silenceMs = 0;                           // give up after this long without anything arriving
    std::function<void(std::uint64_t)> progress; // bytes so far
    std::function<bool()> cancelled;
};

enum class HttpFailure { None, Cancelled, NoServer, Refused, Silence, Certificate, LocalFile, Other };

struct HttpResponse {
    int status = 0;                              // 0 if no answer came
    std::string body;
    HttpFailure failure = HttpFailure::None;     // why there was none, or why it broke off
};

// Sends a request and waits for the answer. The app gives one that works on its system.
using HttpTransport = std::function<HttpResponse(const HttpRequest&)>;
