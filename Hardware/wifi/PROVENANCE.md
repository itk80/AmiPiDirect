# Direct wireless experiment

The compatibility headers, wifipi.h, control.c, status.h, firmware_container
and the loader in wifi.c are derived from AmigaPPC fork/emu68 src/wifi
aef28b154b3d3895d6d4e1353ce94b768888ada0 (MPL-2.0). See upstream/README
for the WiFiPi.device origin and original notices in the files. Omitted
unused d11.c. The BCM2712 pin settings follow src/aarch64/start.c of
the same revision. The Direct host is little-endian. Local changes include
endian conversion, register width, bounded waits, timekeeping, standalone
firmware input, memory callbacks and removal of the fork-specific startup,
logging and configuration. No radio binaries or network settings included.
