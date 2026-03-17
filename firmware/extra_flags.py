Import("env")

# Workaround for ESP-TuyaBLE 1.0.3 missing <string> include in Buffer.h.
# Apply only to C++ compilation units (not C), otherwise NimBLE C sources fail.
env.Append(CXXFLAGS=["-include", "string"])

