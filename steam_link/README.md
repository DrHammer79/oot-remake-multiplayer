# squadala-steam-link

A small separate program (MIT, see LICENSE) that carries a co-op session through Valve's Steam Datagram Relay
(App ID 480, "Spacewar"), so no player learns another player's internet address. The design is
reports/design-steam-relay-0144 (coordination folder); this folder is phases 0 and 1.

- It is not linked with the GPL co-op code. The game's module starts it as its own process and talks to it only over
  127.0.0.1 UDP: opaque game datagrams plus a few text control lines ("SQSL 1 ..."). It shares no code with the GPL tree.
- It loads Steam's own library (steam_api64.dll / libsteam_api.so) at run time through Steam's flat C API. No Steamworks
  SDK headers are in this repository and the build does not need the SDK: steam_flat.hpp declares the few functions used.
- It looks for that library next to itself, then in an installed Spacewar (steam://install/480), or where --dll says.

## Control lines (127.0.0.1 UDP; every line starts "SQSL 1 ")
- game to helper: `HOST <server port> <friends|public|invisible|private> <protocol> [host name]`, `JOIN <steam code>`,
  `ALIVE` (every 2 s; 15 s without one and the helper quits), `QUIT`.
- helper to game: `STEAM on`, `RELAY <state>`, `READY <steam code>`, `OPEN <local port>`, `PING <who> <ms>`,
  `PEER <n> in|out`, `FAIL <why>`, `BYE`.

## Between helpers (ISteamNetworkingMessages)
- channel 0: the game's datagrams, unreliable, no Nagle (ENet keeps its own resends).
- channel 1: `HELLO squadala 1` / `WELCOME squadala 1` / `FULL` / `PING t` / `PONG t` / `BYE`. A peer that is not
  in the host's lobby, or never says HELLO, gets nothing through.
- ICE (direct UDP between the PCs) is turned off: only Valve's relays carry the traffic.

## Self test (phase 0 owner check)
On PC 1 with Steam open: `squadala-steam-link --selftest` prints a code. On PC 2: `squadala-steam-link --selftest <code>`.
Both print a line every 5 s: round trip in ms and, per probe size (1100, 1200, 1400 bytes), sent and echoed counts.
