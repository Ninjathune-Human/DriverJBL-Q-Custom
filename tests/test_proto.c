/* Tests du protocole HIDV1 (proto.h) - aucune dependance Windows. */
#include <stdio.h>
#include <string.h>
#include "proto.h"

static int echecs = 0;
#define CHECK(cond) do { if (!(cond)) { \
    printf("ECHEC ligne %d : %s\n", __LINE__, #cond); echecs++; } } while (0)

static void test_level_valid(void)
{
    CHECK(rt_level_valid(0) == 1);
    CHECK(rt_level_valid(1) == 1);
    CHECK(rt_level_valid(2) == 1);
    CHECK(rt_level_valid(3) == 1);
    CHECK(rt_level_valid(-1) == 0);
    CHECK(rt_level_valid(4) == 0);
}

static void test_build_set(void)
{
    unsigned char buf[65];
    size_t i;
    memset(buf, 0xAA, sizeof buf);
    CHECK(rt_build_sidetone_set(buf, sizeof buf, 2) == 0);
    CHECK(buf[0] == 0x5D);
    CHECK(buf[1] == 2);
    for (i = 2; i < sizeof buf; i++) CHECK(buf[i] == 0);
}

static void test_build_set_rejects(void)
{
    unsigned char buf[65];
    memset(buf, 0xAA, sizeof buf);
    CHECK(rt_build_sidetone_set(buf, sizeof buf, 4) == -1);
    CHECK(buf[0] == 0xAA);
    CHECK(rt_build_sidetone_set(buf, sizeof buf, -1) == -1);
    CHECK(buf[0] == 0xAA);
    CHECK(rt_build_sidetone_set(buf, 1, 2) == -1);
    CHECK(buf[0] == 0xAA);
}

static void test_build_get(void)
{
    unsigned char buf[65];
    size_t i;
    memset(buf, 0xAA, sizeof buf);
    CHECK(rt_build_get(buf, sizeof buf, 0x5C) == 0);
    CHECK(buf[0] == 0x5C);
    for (i = 1; i < sizeof buf; i++) CHECK(buf[i] == 0);
    CHECK(rt_build_get(buf, 1, 0x5C) == -1);
}

static void test_read_value(void)
{
    const unsigned char r[2] = { 0x5C, 3 };
    unsigned char out = 0;
    CHECK(rt_read_value(r, 2, 0x5C, &out) == 0);
    CHECK(out == 3);
    CHECK(rt_read_value(r, 2, 0x68, &out) == -1);
    CHECK(rt_read_value(r, 1, 0x5C, &out) == -1);
}

static void test_connected_event_on_off(void)
{
    const unsigned char on[2] = { 0x09, 1 };
    const unsigned char off[2] = { 0x09, 0 };
    CHECK(rt_connected_event(on, 2) == 1);
    CHECK(rt_connected_event(off, 2) == 0);
}

static void test_connected_event_other(void)
{
    const unsigned char autre[2] = { 0x5C, 1 };
    const unsigned char court[1] = { 0x09 };
    CHECK(rt_connected_event(autre, 2) == -1);
    CHECK(rt_connected_event(court, 1) == -1);
}

static void test_path_is_dongle(void)
{
    CHECK(rt_path_is_dongle(L"\\\\?\\HID#VID_0ECB&PID_203C&MI_05#...") == 1);
    CHECK(rt_path_is_dongle(L"...vid_0ecb&pid_1f46...") == 1);
    CHECK(rt_path_is_dongle(L"...VID_0ECB&PID_2069...") == 0);
    CHECK(rt_path_is_dongle(L"...VID_045E&PID_203C...") == 0);
}

static void test_run_command(void)
{
    wchar_t out[128];
    const wchar_t *exe = L"C:\\Program Files\\DriverJBL-Q Custom\\DriverJBL-Q-Custom.exe";
    CHECK(rt_run_command(out, 128, exe) == 0);
    CHECK(wcscmp(out, L"\"C:\\Program Files\\DriverJBL-Q Custom\\DriverJBL-Q-Custom.exe\"") == 0);
    CHECK(rt_run_command(out, 5, exe) == -1);
}

static void test_battery_event(void)
{
    const unsigned char notif[2] = { 0x08, 0x50 };
    const unsigned char court[1] = { 0x08 };
    const unsigned char autre[2] = { 0x09, 1 };
    CHECK(rt_battery_event(notif, 2) == 1);
    CHECK(rt_battery_event(court, 1) == 1);
    CHECK(rt_battery_event(autre, 2) == 0);
    CHECK(rt_battery_event(notif, 0) == 0);
}

static void test_battery_valid(void)
{
    CHECK(rt_battery_valid(0) == 1);
    CHECK(rt_battery_valid(50) == 1);
    CHECK(rt_battery_valid(100) == 1);
    CHECK(rt_battery_valid(-1) == 0);
    CHECK(rt_battery_valid(101) == 0);
    CHECK(rt_battery_valid(255) == 0);
}

static void test_battery_alert(void)
{
    int armed = 1;
    CHECK(rt_battery_alert(30, &armed) == 0);
    CHECK(rt_battery_alert(15, &armed) == 1);
    CHECK(armed == 0);
    CHECK(rt_battery_alert(14, &armed) == 0);
    CHECK(rt_battery_alert(18, &armed) == 0);
    CHECK(rt_battery_alert(21, &armed) == 0);
    CHECK(armed == 1);
    CHECK(rt_battery_alert(10, &armed) == 1);
}

static void test_battery_alert_bounds(void)
{
    int armed = 1;
    CHECK(rt_battery_alert(16, &armed) == 0);
    CHECK(armed == 1);
    CHECK(rt_battery_alert(15, &armed) == 1);
    CHECK(rt_battery_alert(20, &armed) == 0);
    CHECK(armed == 0);
    CHECK(rt_battery_alert(21, &armed) == 0);
    CHECK(armed == 1);
}

static void test_battery_alert_invalid(void)
{
    int armed = 1;
    CHECK(rt_battery_alert(255, &armed) == 0);
    CHECK(armed == 1);
    CHECK(rt_battery_alert(-1, &armed) == 0);
    CHECK(armed == 1);
}

static void test_gauge_fill(void)
{
    CHECK(rt_gauge_fill(0, 80) == 0);
    CHECK(rt_gauge_fill(1, 80) == 1);
    CHECK(rt_gauge_fill(15, 80) == 12);
    CHECK(rt_gauge_fill(50, 80) == 40);
    CHECK(rt_gauge_fill(100, 80) == 80);
    CHECK(rt_gauge_fill(101, 80) == 0);
    CHECK(rt_gauge_fill(-1, 80) == 0);
    CHECK(rt_gauge_fill(50, 0) == 0);
}

static void test_gauge_tone(void)
{
    CHECK(rt_gauge_tone(-1) == RT_TONE_NONE);
    CHECK(rt_gauge_tone(101) == RT_TONE_NONE);
    CHECK(rt_gauge_tone(0) == RT_TONE_LOW);
    CHECK(rt_gauge_tone(15) == RT_TONE_LOW);
    CHECK(rt_gauge_tone(16) == RT_TONE_WARN);
    CHECK(rt_gauge_tone(30) == RT_TONE_WARN);
    CHECK(rt_gauge_tone(31) == RT_TONE_OK);
    CHECK(rt_gauge_tone(100) == RT_TONE_OK);
}

static void test_slider_pick(void)
{
    CHECK(rt_slider_pick(100, 100, 60, 4) == 0);
    CHECK(rt_slider_pick(129, 100, 60, 4) == 0);
    CHECK(rt_slider_pick(131, 100, 60, 4) == 1);
    CHECK(rt_slider_pick(160, 100, 60, 4) == 1);
    CHECK(rt_slider_pick(280, 100, 60, 4) == 3);
    CHECK(rt_slider_pick(400, 100, 60, 4) == 3);
    CHECK(rt_slider_pick(10, 100, 60, 4) == 0);
    CHECK(rt_slider_pick(200, 100, 0, 4) == 0);
}

static void test_slider_step(void)
{
    CHECK(rt_slider_step(2, 1, 4) == 3);
    CHECK(rt_slider_step(3, 1, 4) == 3);
    CHECK(rt_slider_step(0, -1, 4) == 0);
    CHECK(rt_slider_step(1, -1, 4) == 0);
    CHECK(rt_slider_step(1, 1, 4) == 2);
}

static void test_version_cmp(void)
{
    CHECK(rt_version_cmp("v1.1.10", "v1.1.9") == 1);
    CHECK(rt_version_cmp("v1.0.3", "v1.1.1") == -1);
    CHECK(rt_version_cmp("1.1.4", "v1.1.4") == 0);
    CHECK(rt_version_cmp("v1.1", "v1.1.0") == 0);
    CHECK(rt_version_cmp("v0.0.0", "v1.0.3") == -1);
    CHECK(rt_version_cmp("abc", "v0.0.0") == 0);
    CHECK(rt_version_cmp("v1.1.4", "v1.0.3") == 1);
}

static void test_json_string(void)
{
    const char *json = "{\"tag_name\": \"v1.1.7\",\"x\":\"y\"}";
    const char *cache = "{\"body\":\"voir \\\"tag_name\\\": \\\"v9\\\"\",\"name\":\"tag_name\","
                        "\"tag_name\":\"v1.1.2\"}";
    char out[32];
    CHECK(rt_json_string(json, "tag_name", out, sizeof out) == 0);
    CHECK(strcmp(out, "v1.1.7") == 0);
    CHECK(rt_json_string(json, "absent", out, sizeof out) == -1);
    CHECK(out[0] == '\0');
    memset(out, 'z', sizeof out);
    CHECK(rt_json_string(json, "tag_name", out, 4) == -1);
    CHECK(out[0] == '\0');
    CHECK(rt_json_string(json, "tag_name", out, 6) == -1);
    CHECK(rt_json_string(json, "tag_name", out, 7) == 0);
    CHECK(strcmp(out, "v1.1.7") == 0);
    CHECK(rt_json_string(cache, "tag_name", out, sizeof out) == 0);
    CHECK(strcmp(out, "v1.1.2") == 0);
}

static void test_json_asset_url(void)
{
    const char *json =
        "{\"assets\":[{\"browser_download_url\":"
        "\"https://github.com/o/r/releases/download/v1.1.7/notes.txt\"},"
        "{\"browser_download_url\": "
        "\"https://github.com/o/r/releases/download/v1.1.7/DriverJBL-Q-Custom.exe\"}]}";
    char out[128];
    CHECK(rt_json_asset_url(json, "DriverJBL-Q-Custom.exe", out, sizeof out) == 0);
    CHECK(strcmp(out, "https://github.com/o/r/releases/download/v1.1.7/DriverJBL-Q-Custom.exe") == 0);
    CHECK(rt_json_asset_url(json, "autre.exe", out, sizeof out) == -1);
    CHECK(out[0] == '\0');
    memset(out, 'z', sizeof out);
    CHECK(rt_json_asset_url(json, "DriverJBL-Q-Custom.exe", out, 8) == -1);
    CHECK(out[0] == '\0');
}

static void test_looks_like_exe(void)
{
    unsigned char buf[64];
    memset(buf, 0, sizeof buf);
    buf[0] = 'M';
    buf[1] = 'Z';
    CHECK(rt_looks_like_exe(buf, 64) == 1);
    CHECK(rt_looks_like_exe(buf, 63) == 0);
    buf[0] = '<';
    buf[1] = '!';
    CHECK(rt_looks_like_exe(buf, 64) == 0);
}

int main(void)
{
    test_level_valid();
    test_build_set();
    test_build_set_rejects();
    test_build_get();
    test_read_value();
    test_connected_event_on_off();
    test_connected_event_other();
    test_path_is_dongle();
    test_run_command();
    test_battery_event();
    test_battery_valid();
    test_battery_alert();
    test_battery_alert_bounds();
    test_battery_alert_invalid();
    test_gauge_fill();
    test_gauge_tone();
    test_slider_pick();
    test_slider_step();
    test_version_cmp();
    test_json_string();
    test_json_asset_url();
    test_looks_like_exe();
    printf("%d echec(s)\n", echecs);
    return echecs ? 1 : 0;
}
