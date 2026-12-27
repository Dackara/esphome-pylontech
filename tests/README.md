# Pylontech regression tests

Run the C++ console replay with Python 3 and a C++17 compiler on PATH:

```sh
python tests/run_console_replay.py
```

The runner compiles the component with lightweight ESPHome I/O stubs. It checks
entity publication, the fast command sequence, missing modules, timeouts,
recovery, both index sources and alarm handling. An optional argument points
to the `captures` directory from
[pylontech-console](https://github.com/Hrabovszki1023/pylontech-console/tree/c6dd5aee767702c95e4f41038561a760b35c0041/captures)
to replay the US2000C and US5000 examples as well.

Compile the ESP-IDF integration example with the local component and both
forms of the threshold YAML:

```sh
esphome compile tests/esp32-idf.yaml
```
