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
#include <sys/time.h>
#include <unistd.h>
#include <vector>

namespace {

std::atomic<bool> g_running{true};

void handleSignal(int) {
    g_running.store(false, std::memory_order_relaxed);
}

class SocketGuard {
public:
    SocketGuard() = default;
    explicit SocketGuard(int fd) : fd_(fd) {}
    ~SocketGuard() { if (fd_ >= 0) ::close(fd_); }

    SocketGuard(const SocketGuard&)            = delete;
    SocketGuard& operator=(const SocketGuard&) = delete;

    int  fd() const { return fd_; }
    bool valid() const { return fd_ >= 0; }

private:
    int fd_ = -1;
};

std::vector<sim::Threat> loadThreats(const sim::Config& cfg) {
    std::vector<sim::Threat> threats;
    const int n = cfg.getInt("threat_count", 0);
    threats.reserve(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        const std::string p = "threat" + std::to_string(i) + "_";
        sim::Threat t;
        t.name          = cfg.getString(p + "name",          "threat_" + std::to_string(i));
        t.x             = cfg.getDouble(p + "x",             0.0);
        t.y             = cfg.getDouble(p + "y",             0.0);
        t.detect_radius = cfg.getDouble(p + "detect_radius", 5000.0);
        t.lock_radius   = cfg.getDouble(p + "lock_radius",   2000.0);
        threats.push_back(std::move(t));
    }
    return threats;
}

} // namespace

int main(int argc, char** argv) {
    std::string config_path = "configs/threat_config.ini";
    if (argc > 1) config_path = argv[1];

    sim::Config config;
    const bool config_loaded = config.load(config_path);

    const std::string log_file = config.getString("log_file", "threat_sim.log");
    const sim::LogLevel level  = sim::parseLogLevel(config.getString("log_level", "INFO"));
    sim::Logger logger(log_file, level);

    if (!config_loaded) {
        logger.warn("Could not load config '" + config_path + "' (using defaults)");
    } else {
        logger.info("Loaded config: " + config_path);
    }

    const int    listen_port  = config.getInt   ("listen_port",  9100);
    const double tick_warn_us = config.getDouble("tick_warn_us", 1000.0);
    const std::vector<sim::Threat> threats = loadThreats(config);

    if (threats.empty()) {
        logger.warn("No threats configured; threat_sim will report SAFE for every tick");
    } else {
        for (const auto& t : threats) {
            logger.info("Threat: " + t.name
                        + " at (" + std::to_string(t.x) + ", " + std::to_string(t.y) + ")"
                        + " detect=" + std::to_string(t.detect_radius)
                        + " lock="   + std::to_string(t.lock_radius));
        }
    }

    SocketGuard sock(::socket(AF_INET, SOCK_DGRAM, 0));
    if (!sock.valid()) {
        logger.error(std::string("socket() failed: ") + std::strerror(errno));
        return 1;
    }

    sockaddr_in addr{};
    addr.sin_family      = AF_INET;
    addr.sin_port        = htons(static_cast<uint16_t>(listen_port));
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (::bind(sock.fd(), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        logger.error(std::string("bind() failed on port ") + std::to_string(listen_port)
                     + ": " + std::strerror(errno));
        return 1;
    }

    timeval rcv_to{};
    rcv_to.tv_sec  = 1;
    rcv_to.tv_usec = 0;
    ::setsockopt(sock.fd(), SOL_SOCKET, SO_RCVTIMEO, &rcv_to, sizeof(rcv_to));

    std::signal(SIGINT,  handleSignal);
    std::signal(SIGTERM, handleSignal);

    logger.info("threat_sim listening on UDP port " + std::to_string(listen_port));

    using clock = std::chrono::steady_clock;
    sim::ThreatStatus prev_status = sim::ThreatStatus::SAFE;
    uint64_t recv_count = 0;

    while (g_running.load(std::memory_order_relaxed)) {
        sim::AircraftState state{};
        sockaddr_in src{};
        socklen_t   srclen = sizeof(src);

        const ssize_t n = ::recvfrom(
            sock.fd(), &state, sizeof(state), 0,
            reinterpret_cast<sockaddr*>(&src), &srclen);

        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) continue;
            logger.warn(std::string("recvfrom() failed: ") + std::strerror(errno));
            continue;
        }
        if (static_cast<std::size_t>(n) != sizeof(state)) {
            logger.warn("Unexpected packet size: " + std::to_string(n)
                        + " (expected " + std::to_string(sizeof(state)) + ")");
            continue;
        }
        if (state.magic != sim::kProtocolMagic) {
            logger.warn("Bad magic in packet (drop)");
            continue;
        }
        if (state.version != sim::kProtocolVersion) {
            logger.warn("Unsupported protocol version: " + std::to_string(state.version));
            continue;
        }

        const auto t_start = clock::now();
        ++recv_count;

        sim::ThreatStatus status = sim::ThreatStatus::SAFE;
        std::string trigger_name;

        for (const auto& t : threats) {
            const double dx = state.x - t.x;
            const double dy = state.y - t.y;
            const double dist = std::sqrt(dx * dx + dy * dy);

            if (dist <= t.lock_radius) {
                status = sim::ThreatStatus::THREATENED;
                trigger_name = t.name;
                break; // worst-case found, no need to continue
            }
            if (dist <= t.detect_radius && status == sim::ThreatStatus::SAFE) {
                status = sim::ThreatStatus::DETECTED;
                trigger_name = t.name;
            }
        }

        const auto t_end = clock::now();
        const double tick_us =
            std::chrono::duration<double, std::micro>(t_end - t_start).count();
        if (tick_us > tick_warn_us) {
            logger.warn("Tick processing time " + std::to_string(tick_us)
                        + " us exceeds threshold " + std::to_string(tick_warn_us) + " us");
        }

        if (status != prev_status) {
            std::string msg = std::string("Status change: ")
                            + sim::threatStatusToString(prev_status)
                            + " -> " + sim::threatStatusToString(status);
            if (!trigger_name.empty()) msg += " (trigger: " + trigger_name + ")";
            msg += " seq=" + std::to_string(state.sequence)
                 + " t="   + std::to_string(state.time)
                 + " pos=(" + std::to_string(state.x) + ", " + std::to_string(state.y) + ")";
            logger.info(msg);
            prev_status = status;
        } else {
            logger.debug("seq=" + std::to_string(state.sequence)
                         + " status=" + sim::threatStatusToString(status)
                         + " pos=(" + std::to_string(state.x) + ", " + std::to_string(state.y) + ")"
                         + " tick_us=" + std::to_string(tick_us));
        }
    }

    logger.info("threat_sim shutdown (received " + std::to_string(recv_count) + " packets)");
    return 0;
}