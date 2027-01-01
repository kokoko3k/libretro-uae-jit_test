Run-ahead test with a real RetroArch

retroarch-runahead-toggle.patch is a test-only change to RetroArch (runloop.c, taken from
libretro/RetroArch master at the time). With the environment variable RA_RUNAHEAD_AT=N
RetroArch switches run-ahead on at its N-th loop iteration, so the core can be tested
with run-ahead starting at any frame. It is not meant for RetroArch itself.

Build RetroArch headless, for example:
  ./configure --disable-x11 --disable-wayland --disable-egl --disable-opengl --disable-vulkan \
     --disable-alsa --disable-pulse --disable-oss --disable-udev --disable-ffmpeg --disable-qt \
     --disable-networking --disable-cdrom --disable-systemd --disable-dbus
  make -j8
Run with video_driver/audio_driver/input_driver = "null", run_ahead_enabled = "false" and
run_ahead_frames = "1" in the config, and RA_RUNAHEAD_AT=700 in the environment.
