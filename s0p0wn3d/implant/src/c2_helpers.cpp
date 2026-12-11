#include "c2_helpers.h"
#include "config.h"
#include "json.h"
#include "log.h"
#include "service.h"
#include <windows.h>
#include <chrono>
#include <random>
#include <thread>

namespace {

std::mt19937& rng() {
    static std::mt19937 generator(std::random_device{}());
    return generator;
}

std::string random_padding() {
    static const char alphabet[] =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";

    std::uniform_int_distribution<int> length(PadMinBytes, PadMaxBytes);
    std::uniform_int_distribution<size_t> pick(0, sizeof(alphabet) - 2);

    std::string pad;
    pad.reserve(PadMaxBytes);
    const int size = length(rng());
    for (int i = 0; i < size; ++i) {
        pad += alphabet[pick(rng())];
    }
    return pad;
}

std::string build_register_body() {
    JsonObject body;
    body.add("client_id", AGENT_ID)
        .add("shared_key", AGENT_SHARED_KEY)
        .add("ip_private", local_ipv4());
    return body.dump();
}

int backoff_delay_ms(int step) {
    std::uniform_int_distribution<int> percent(100 - BackoffJitterPct,
        100 + BackoffJitterPct);
    const int clamped = step < BackoffSteps ? step : BackoffSteps - 1;
    return BackoffMs[clamped] * percent(rng()) / 100;
}

}  // namespace

bool stop_requested() {
    HANDLE event = stop_event();
    return event != nullptr && WaitForSingleObject(event, 0) == WAIT_OBJECT_0;
}

bool interruptible_sleep(int delay) {
    HANDLE event = stop_event();
    if (!event) {
        std::this_thread::sleep_for(std::chrono::milliseconds(delay));
        return true;
    }
    return WaitForSingleObject(event, static_cast<DWORD>(delay)) == WAIT_TIMEOUT;
}

bool wait_backoff(const HttpReply& reply, int& failures) {
    const int delay = backoff_delay_ms(failures);
    ++failures;

    const std::string detail = (reply.result == SendResult::NetworkError)
        ? "reseau " + std::to_string(reply.error)
        : "HTTP " + std::to_string(reply.status);

    log_line("echec " + detail + ", retry dans " + std::to_string(delay / 1000) +
        " s [tentative " + std::to_string(failures) + "]");
    return interruptible_sleep(delay);
}

bool register_session(std::string& session_token) {
    const HttpReply reply = post_json(RegisterPath, build_register_body());

    if (reply.result != SendResult::Ok) {
        log_line("enregistrement : echec reseau (" +
                 std::to_string(reply.error) + ")");
        return false;
    }

    const auto token = json_get_string(reply.body, "session_token");
    if (reply.status != 200 || !token || token->empty()) {
        log_line("enregistrement refuse (HTTP " + std::to_string(reply.status) +
                 ") : verifier AGENT_ID et AGENT_SHARED_KEY");
        return false;
    }

    session_token = *token;
    log_line("enregistre aupres du controleur");
    return true;
}