# CONCEPT_CARDS.md

A growing reference of concise C++ / interop concepts. Each card is
copy-paste-ready. New cards appended at the end as the curriculum
proceeds.

---

## Concept Card -- UDP vs TCP (transport choice)

What it is:
  UDP is connectionless, unreliable, datagram-oriented transport over
  IP. TCP is connection-oriented, reliable, ordered, byte-stream
  transport over IP.

When to use UDP:
  - State broadcasts where freshness > completeness (sim state,
    telemetry, video).
  - One-to-many fan-out (multicast).
  - Soft-real-time loops where TCP head-of-line blocking would hurt
    more than a dropped packet.

When to use TCP:
  - Control channels (start/stop, config changes -- must arrive
    exactly once, in order).
  - File transfer, RPC, anything where partial delivery is useless.
  - When reordering is intolerable and you don't want to build your
    own sequence layer.

When NOT to use UDP:
  - Anything that must arrive (if you add reliability on top, you've
    reinvented a worse TCP).
  - Bulk transfer where you actually want congestion control.

Single most common gotcha:
  UDP datagrams larger than the path MTU (~1472 bytes Ethernet payload)
  get IP-fragmented; lose any fragment and the whole datagram is
  dropped. Loopback has no MTU limit, so a protocol that works in dev
  can fail on real wire. Keep payloads small or do application-layer
  fragmentation.

Tiny canonical example (UDP send):
    int s = ::socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in dst{};
    dst.sin_family = AF_INET;
    dst.sin_port   = htons(9100);
    ::inet_pton(AF_INET, "127.0.0.1", &dst.sin_addr);
    ::sendto(s, payload, payload_len, 0,
             reinterpret_cast<sockaddr*>(&dst), sizeof(dst));
    ::close(s);

What to read next:
  - Stevens, "UNIX Network Programming, Vol 1", chs. 4 and 8.
  - man 7 udp, man 7 tcp, man 7 ip.
  - Phase 6 of the curriculum: multicast, epoll, TCP framing.

Interview gold:
  "Why UDP over TCP for X?" and "What does UDP not give you that you'd
  have to add yourself?" -- both come up at every networking-adjacent
  interview.

---

(Future cards appended below as we complete topics.)