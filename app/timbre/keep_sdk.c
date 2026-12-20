/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * TIMBRE replaces the stock screen, so nothing calls these SDK functions any
 * more and the linker would drop them. The SDK's build checks require the
 * Bluetooth runtime and these instrument entry points to stay linked. Only
 * what the checks need is kept: flash space is tight. Never called. */
#ifndef FM1_HOST_TEST /* device only: the desktop and browser builds have no SDK */
#include "instrument.h"
#include "fm1.h"
#include "fm1_engine_control.h"

__attribute__((used)) const void *const timbre_keep_sdk[] = {
    (const void *)fm1_ble_set_role,
    (const void *)fm1_ble_scan,
    (const void *)fm1_ble_connect,
    (const void *)fm1_ble_disconnect,
    (const void *)fm1_ble_forget_bonds,
    (const void *)fm1_ble_get_status,
    (const void *)fm1_ble_get_device,
    (const void *)fm1_bluetooth_configure,
    (const void *)fm1_bluetooth_get_status,
    (const void *)fm1_engine_output_level,
    (const void *)fm1_engine_stats_read,
    (const void *)groove_tuning_capture,
    (const void *)groove_tuning_apply,
    (const void *)groove_project_apply_edit,
};
#endif
