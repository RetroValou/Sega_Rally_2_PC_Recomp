# platform/

One folder per target, implementing `src/hal/` and providing `main`
(`docs/design.md` §4):

| Folder | Target |
|---|---|
| `linux/` | Linux, SDL3 and OpenGL (M3–M5) |
| `vita/` | PS Vita, vitaGL (M6) |
| `switch/` | Nintendo Switch, libnx and Mesa through EGL (M6, D16) |
| `gl/` | the OpenGL renderer the three share (D11; `gl_host.h` is what it asks of a host) |
| `common/` | what every native host shares: the DLL lifts' loading, the harness, the Win32 shims, the build stamp |
