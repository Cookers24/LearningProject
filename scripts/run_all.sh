#!/usr/bin/env bash
# Launch threat_sim, sim_validator, and cockpit_sim together.
# Each process gets its stdout/stderr redirected to logs/<name>.stdout.log.
# Ctrl+C cleanly terminates all three.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/build"
LOG_DIR="${ROOT_DIR}/logs"

mkdir -p "${LOG_DIR}"

if [[ ! -x "${BUILD_DIR}/threat_sim/threat_sim" ]]; then
    echo "Build artifacts not found in ${BUILD_DIR}." >&2
    echo "Run: cmake -S \"${ROOT_DIR}\" -B \"${BUILD_DIR}\" && cmake --build \"${BUILD_DIR}\" -j" >&2
    exit 1
fi

cd "${ROOT_DIR}"

PIDS=()

cleanup() {
    echo
    echo "Stopping all processes..."
    for pid in "${PIDS[@]:-}"; do
        if kill -0 "${pid}" 2>/dev/null; then
            kill "${pid}" 2>/dev/null || true
        fi
    done
    wait 2>/dev/null || true
}
trap cleanup INT TERM EXIT

echo "Starting threat_sim..."
"${BUILD_DIR}/threat_sim/threat_sim" "${ROOT_DIR}/configs/threat_config.ini" \
    > "${LOG_DIR}/threat_sim.stdout.log" 2>&1 &
PIDS+=("$!")

echo "Starting sim_validator..."
"${BUILD_DIR}/sim_validator/sim_validator" "${ROOT_DIR}/configs/validator_config.ini" \
    > "${LOG_DIR}/sim_validator.stdout.log" 2>&1 &
PIDS+=("$!")

# Give the listeners a moment to bind their UDP sockets
sleep 0.3

echo "Starting cockpit_sim..."
"${BUILD_DIR}/cockpit_sim/cockpit_sim" "${ROOT_DIR}/configs/cockpit_config.ini" \
    > "${LOG_DIR}/cockpit_sim.stdout.log" 2>&1 &
PIDS+=("$!")

echo "All processes running. PIDs: ${PIDS[*]}"
echo "Logs: ${LOG_DIR}/  (and *.log next to the configs)"
echo "Press Ctrl+C to stop."

wait