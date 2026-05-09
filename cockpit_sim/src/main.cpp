#include "sim_core/config.hpp"
#include "sim_core/logging.hpp"
#include "sim_core/types.hpp"

#include <arpa/inet.h>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstring>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

namespace {

std::atomic<bool> g_running{true};

void handleSignal(int) {
    g_running.store(false, std::memory_order_relaxed);
}

class SocketGuard {
public:
    SocketGuard() = default;
    explicit SocketGuard(int fd) : fd_(fd) {}
    ~SocketGuard() { reset(); }

    SocketGuard(const SocketGuard&)            = delete;
    SocketGuard& operator=(const SocketGuard&) = delete;

    SocketGuard(SocketGuard&& other) noexcept : fd_(other.fd_) { other.fd_ = -1; }
    SocketGuard& operator=(SocketGuard&& other) noexcept {
        if (this != &other) {
            reset();
            fd_ = other.fd_;
            other.fd_ = -1;
        }
        return *this;
    }

    int  fd() const { return fd_; }
    bool valid() const { return fd_ >= 0; }

private:
    void reset() {
        if (fd_ >= 0) ::close(fd_);
        fd_ = -1;
    }
    int fd_ = -1;
};

bool makeAddr(const std::string& host, int port, sockaddr_in& out, std::string& err) {
    std::memset(&out, 0, sizeof(out));
    out.sin_family = AF_INET;
    out.sin_port   = htons(static_cast<uint16_t>(port));
    if (::inet_pton(AF_INET, host.c_str(), &out.sin_addr) != 1) {
        err = "Invalid IPv4 address: " + host;
        return false;
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
    std::string config_path = "configs/cockpit_config.ini";
    if (argc > 1) config_path = argv[1];

    sim::Config config;
    const bool config_loaded = config.load(config_path);

    const std::string log_file = config.getString("log_file", "cockpit_sim.log");
    const sim::LogLevel level  = sim::parseLogLevel(config.getString("log_level", "INFO"));
    sim::Logger logger(log_file, level);

    if (!config_loaded) {
        logger.warn("Could not load config '" + config_path + "' (using defaults)");
    } else {
        logger.info("Loaded config: " + config_path);
    }

    sim::AircraftState state;
    state.x        = config.getDouble("initial_x",        0.0);
    state.y        = config.getDouble("initial_y",        0.0);
    state.altitude = config.getDouble("initial_altitude", 1000.0);
    state.speed    = config.getDouble("initial_speed",    250.0);
    state.heading  = config.getDouble("initial_heading",  0.0);

    const int rate_hz = config.getInt("update_rate_hz", 20);
    if (rate_hz <= 0) {
        logger.error("update_rate_hz must be > 0; got " + std::to_string(rate_hz));
        return 1;
    }
    const int duration_seconds = config.getInt("duration_seconds", 0); // 0 = forever

    const std::string threat_host    = config.getString("threat_host",    "127.0.0.1");
    const int         threat_port    = config.getInt   ("threat_port",    9100);
    const std::string validator_host = config.getString("validator_host", "127.0.0.1");
    const int         validator_port = config.getInt   ("validator_port", 9200);

    SocketGuard sock(::socket(AF_INET, SOCK_DGRAM, 0));
    if (!sock.valid()) {
        logger.error(std::string("socket() failed: ") + std::strerror(errno));
        return 1;
    }

    sockaddr_in threat_addr{};
    sockaddr_in validator_addr{};
    std::string err;
    if (!makeAddr(threat_host, threat_port, threat_addr, err)) {
        logger.error(err);
        return 1;
    }
    if (!makeAddr(validator_host, validator_port, validator_addr, err)) {
        logger.error(err);
        return 1;
    }

    std::signal(SIGINT,  handleSignal);
    std::signal(SIGTERM, handleSignal);

    using clock = std::chrono::steady_clock;
    const auto period   = std::chrono::nanoseconds(1'000'000'000LL / rate_hz);
    const auto start    = clock::now();
    auto       next_tick = start;
    auto       prev_tick = start;

    logger.info("cockpit_sim starting; rate=" + std::to_string(rate_hz) + " Hz"
                + ", duration=" + (duration_seconds > 0
                                    ? std::to_string(duration_seconds) + "s"
                                    : std::string("unbounded"))
                + ", threat=" + threat_host + ":" + std::to_string(threat_port)
                + ", validator=" + validator_host + ":" + std::to_string(validator_port));

    uint64_t seq = 0;

    while (g_running.load(std::memory_order_relaxed)) {
        const auto now = clock::now();
        const double sim_time = std::chrono::duration<double>(now - start).count();
        const double dt       = std::chrono::duration<double>(now - prev_tick).count();
        prev_tick = now;

        state.x       += state.speed * dt * std::cos(state.heading);
        state.y       += state.speed * dt * std::sin(state.heading);
        state.time     = sim_time;
        state.sequence = seq++;

        const ssize_t sent_t = ::sendto(
            sock.fd(), &state, sizeof(state), 0,
            reinterpret_cast<sockaddr*>(&threat_addr), sizeof(threat_addr));
        if (sent_t < 0) {
            logger.warn(std::string("sendto(threat) failed: ") + std::strerror(errno));
        }

        const ssize_t sent_v = ::sendto(
            sock.fd(), &state, sizeof(state), 0,
            reinterpret_cast<sockaddr*>(&validator_addr), sizeof(validator_addr));
        if (sent_v < 0) {
            logger.warn(std::string("sendto(validator) failed: ") + std::strerror(errno));
        }

        logger.debug("seq=" + std::to_string(state.sequence)
                     + " t="   + std::to_string(state.time)
                     + " x="   + std::to_string(state.x)
                     + " y="   + std::to_string(state.y)
                     + " alt=" + std::to_string(state.altitude)
                     + " spd=" + std::to_string(state.speed)
                     + " hdg=" + std::to_string(state.heading));

        if (duration_seconds > 0 && sim_time >= duration_seconds) {
            logger.info("Reached configured duration; stopping");
            break;
        }

        next_tick += period;
        std::this_thread::sleep_until(next_tick);
        if (clock::now() - next_tick > period) {
            next_tick = clock::now();
        }
    }

    logger.info("cockpit_sim shutdown (sent " + std::to_string(seq) + " packets)");
    return 0;
}