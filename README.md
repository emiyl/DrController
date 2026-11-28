# DrController

DrController combines the DSU controller server and the sdp-player RTP
receiver into a Wii U GamePad-style application.

The application listens for DSU subscriptions on UDP port `26760` and
publishes button, motion, and touch input. It receives H264 video on UDP port
`5004` and Opus audio on UDP port `5006`. The RTP bind address is `0.0.0.0`.

## Build

Desktop:

```sh
cmake --preset desktop
cmake --build --preset desktop
```

Nintendo Switch:

```sh
cmake --preset switch1
cmake --build --preset switch1
```

Nintendo Switch 2:

```sh
cmake --preset switch2
cmake --build --preset switch2
```

On Switch, the receiver SDP is written to
`sdmc:/switch/DrController/stream.sdp`. Before video is received, the screen
shows the console IP address or a disconnected-network message. Hold Plus and
Minus together for three seconds to exit.
