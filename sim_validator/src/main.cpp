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

struct Range {
    double min = 0.0;
    double max = 0.0;
    bool   in_range(double v) const { return v >= min && v <= max; }
};

} // namespace

int main(int argc, char** argv) {
    std::string config_path = "configs/validator_config.ini";
    if (argc > 1) config_path = argv[1];

    sim::Config config;
    const bool config_loaded = config.load(config_path);

    const std::string log_file = config.getString("log_file", "sim_validator.log");
    const sim::LogLevel level  = sim::parseLogLevel(config.getString("log_level", "INFO"));
    sim::Logger logger(log_file, level);

    if (!config_loaded) {
        logger.warn("Could not load config '" + config_path + "' (using defaults)");
    } else {
        logger.info("Loaded config: " + config_path);
    }

    const int    listen_port   = config.getInt   ("listen_port",        9200);
    const double expected_hz   = config.getDouble("expected_rate_hz",   20.0);
    const double rate_tol_pct  = config.getDouble("rate_tolerance_pct", 10.0);

    const Range x_range{   config.getDouble("min_x",        -1.0e7),
                           config.getDouble("max_x",         1.0e7) };
    const Range y_range{   config.getDouble("min_y",        -1.0e7),
                           config.getDouble("max_y",         1.0e7) };
    const Range alt_range{ config.getDouble("min_altitude", -1000.0),
                           config.getDouble("max_altitude",  60000.0) };
    const Range spd_range{ config.getDouble("min_speed",     0.0),
                           config.getDouble("max_speed",     1000.0) };
    const Range hdg_range{ config.getDouble("min_heading",  -2.0 * M_PI),
                           config.getDouble("max_heading",   2.0 * M_PI) };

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

    logger.info("sim_validator listening on UDP port " + std::to_string(listen_port)
                + "; expected rate=" + std::to_string(expected_hz) + " Hz"
                + ", tolerance=" + std::to_string(rate_tol_pct) + "%");

    using clock = std::chrono::steady_clock;
    const double expected_period_s = (expected_hz > 0.0) ? (1.0 / expected_hz) : 0.0;
    const double max_period_s = expected_period_s * (1.0 + rate_tol_pct / 100.0);
    const double min_period_s = expected_period_s * (1.0 - rate_tol_pct / 100.0);

    bool have_prev = false;
    clock::time_point prev_arrival{};
    uint64_t prev_seq = 0;
    uint64_t recv_count = 0;
    uint64_t violation_count = 0;

    while (g_running.load(std::memory_order_relaxed)) {
        sim::AircraftState state{};
        sockaddr_in src{};
        socklen_t   srclen = sizeof(src);

        const ssize_t n = ::recvfrom(
            sock.fd(), &state, sizeof(state), 0,
            reinterpret_cast<sockaddr*>(&src), &srclen);
        const auto arrival = clock::now();

        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) continue;
            logger.warn(std::string("recvfrom() failed: ") + std::strerror(errno));
            continue;
        }
        ++recv_count;

        if (static_cast<std::size_t>(n) != sizeof(state)) {
            ++violation_count;
            logger.error("VIOLATION size: got " + std::to_string(n)
                         + " bytes, expected " + std::to_string(sizeof(state)));
            continue;
        }
        if (state.magic != sim::kProtocolMagic) {
            ++violation_count;
            logger.error("VIOLATION magic: bad protocol identifier");
            continue;
        }
        if (state.version != sim::kProtocolVersion) {
            ++violation_count;
            logger.error("VIOLATION version: got " + std::to_string(state.version)
                         + " expected " + std::to_string(sim::kProtocolVersion));
            continue;
        }

        const auto check = [&](const char* name, double v, const Range& r) {
            if (!r.in_range(v)) {
                ++violation_count;
                logger.error(std::string("VIOLATION range: ") + name
                             + "=" + std::to_string(v)
                             + " outside [" + std::to_string(r.min)
                             + ", " + std::to_string(r.max) + "]"
                             + " seq=" + std::to_string(state.sequence));
            }
        };
        check("x",        state.x,        x_range);
        check("y",        state.y,        y_range);
        check("altitude", state.altitude, alt_range);
        check("speed",    state.speed,    spd_range);
        check("heading",  state.heading,  hdg_range);

        if (have_prev) {
            const double dt = std::chrono::duration<double>(arrival - prev_arrival).count();
            if (expected_period_s > 0.0 && (dt < min_period_s || dt > max_period_s)) {
                ++violation_count;
                const double measured_hz = (dt > 0.0) ? (1.0 / dt) : 0.0;
                logger.error("VIOLATION rate: dt=" + std::to_string(dt)
                             + "s (" + std::to_string(measured_hz) + " Hz)"
                             + " outside [" + std::to_string(min_period_s)
                             + ", " + std::to_string(max_period_s) + "] s for expected "
                             + std::to_string(expected_hz) + " Hz; seq="
                             + std::to_string(state.sequence));
            }
            if (state.sequence != prev_seq + 1) {
                ++violation_count;
                logger.error("VIOLATION sequence: expected " + std::to_string(prev_seq + 1)
                             + " got " + std::to_string(state.sequence));
            }
        }
        prev_arrival = arrival;
        prev_seq     = state.sequence;
        have_prev    = true;

        logger.debug("seq=" + std::to_string(state.sequence) + " ok");
    }

    logger.info("sim_validator shutdown: received=" + std::to_string(recv_count)
                + " violations=" + std::to_string(violation_count));
    return 0;
}