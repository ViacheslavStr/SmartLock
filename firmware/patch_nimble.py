Import("env")

import os


def _patch_file(path: str, old: str, new: str) -> bool:
    if not os.path.exists(path):
        return False
    with open(path, "r", encoding="utf-8", errors="ignore") as f:
        data = f.read()
    if old not in data:
        return False
    data2 = data.replace(old, new)
    with open(path, "w", encoding="utf-8") as f:
        f.write(data2)
    return True


def _find_nimbledevice_cpp(libdeps_dir: str) -> str | None:
    # Typical path:
    # .pio/libdeps/<env>/NimBLE-Arduino/src/NimBLEDevice.cpp
    if not os.path.isdir(libdeps_dir):
        return None
    for envname in os.listdir(libdeps_dir):
        base = os.path.join(libdeps_dir, envname, "NimBLE-Arduino", "src", "NimBLEDevice.cpp")
        if os.path.exists(base):
            return base
    return None


def patch_nimble_invalid_state(source, target, env):  # noqa: ARG001
    project_dir = env["PROJECT_DIR"]
    libdeps_dir = os.path.join(project_dir, ".pio", "libdeps")
    nimble_cpp = _find_nimbledevice_cpp(libdeps_dir)
    if not nimble_cpp:
        print("patch_nimble: NimBLEDevice.cpp not found yet (will try next run)")
        return

    replacements = [
        (
            "ESP_ERROR_CHECK( esp_bt_controller_init(&bt_cfg) );",
            "esp_err_t __bt_init_rc = esp_bt_controller_init(&bt_cfg);\n"
            "    if(__bt_init_rc != ESP_OK && __bt_init_rc != ESP_ERR_INVALID_STATE) {\n"
            "        ESP_ERROR_CHECK(__bt_init_rc);\n"
            "    }\n",
        ),
        (
            "ESP_ERROR_CHECK(esp_bt_controller_init(&bt_cfg));",
            "esp_err_t __bt_init_rc = esp_bt_controller_init(&bt_cfg);\n"
            "    if(__bt_init_rc != ESP_OK && __bt_init_rc != ESP_ERR_INVALID_STATE) {\n"
            "        ESP_ERROR_CHECK(__bt_init_rc);\n"
            "    }\n",
        ),
    ]

    for old, new in replacements:
        if _patch_file(nimble_cpp, old, new):
            print(f"patch_nimble: patched INVALID_STATE abort in {nimble_cpp}")
            break

    # Also patch controller_enable which can also return INVALID_STATE on some core 3.x builds
    enable_old = "ESP_ERROR_CHECK(esp_bt_controller_enable(ESP_BT_MODE_BLE));"
    enable_new = (
        "{\n"
        "            esp_err_t __bt_enable_rc = esp_bt_controller_enable(ESP_BT_MODE_BLE);\n"
        "            if(__bt_enable_rc != ESP_OK && __bt_enable_rc != ESP_ERR_INVALID_STATE) {\n"
        "                ESP_ERROR_CHECK(__bt_enable_rc);\n"
        "            }\n"
        "        }\n"
    )
    if _patch_file(nimble_cpp, enable_old, enable_new):
        print(f"patch_nimble: patched INVALID_STATE abort (enable) in {nimble_cpp}")
        return

    # If we reach here, nothing matched (or it was already patched)
    print("patch_nimble: patterns not found (already patched or different version)")


env.AddPreAction("buildlibs", patch_nimble_invalid_state)
env.AddPreAction("buildprog", patch_nimble_invalid_state)

